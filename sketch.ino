// BLYNK INTEGRATION - added for the ESP32 / Wokwi prototype
#define BLYNK_TEMPLATE_ID "TMPL6tMnA1Aa0"
#define BLYNK_TEMPLATE_NAME "Smart Medical Refrigerator"
#if __has_include("secrets.h")
#include "secrets.h"
#endif
#ifndef BLYNK_AUTH_TOKEN
#define BLYNK_AUTH_TOKEN "YOUR_AUTH_TOKEN"
#endif

#define BLYNK_PRINT Serial
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <WiFi.h>
#include <BlynkSimpleEsp32_SSL.h>
#include <DHT.h>
#include <OneWire.h>
#include <DallasTemperature.h>

// ==========================================
// 1. PIN CONFIGURATION
// ==========================================

#define DHT_PIN 15
#define DHT_TYPE DHT22

const int ONE_WIRE_BUS = 4;

const int DOOR_PIN = 18;
const int POWER_PIN = 19;

const int BUZZER_PIN = 22;
const int LED_PIN = 23;


// ==========================================
// 2. SENSOR OBJECTS
// ==========================================

DHT dht(DHT_PIN, DHT_TYPE);

OneWire oneWire(ONE_WIRE_BUS);
DallasTemperature dsSensors(&oneWire);


// ==========================================
// 3. TEMPERATURE CONFIGURATION
// ==========================================

const float MIN_TEMP = 2.0;
const float MAX_TEMP = 8.0;

const int DOOR_OPEN_LEVEL = LOW;
const int POWER_FAILURE_LEVEL = LOW;


// ==========================================
// 4. ALARM CONFIGURATION
// ==========================================

const int BUZZER_FREQUENCY = 1000;

// Sensor reading interval

const unsigned long READ_INTERVAL = 2000;

// Switch monitoring interval

const unsigned long SWITCH_INTERVAL = 50;

// Door grace period (30 seconds)

const unsigned long DOOR_GRACE_PERIOD = 30000;

unsigned long previousMillis = 0;
unsigned long previousSwitchMillis = 0;

unsigned long doorOpenStartTime = 0;

bool doorTimerStarted = false;
bool doorAlarm = false;


// ==========================================
// 5. SHARED STATUS VARIABLES
// ==========================================

int doorState = HIGH;
int powerState = HIGH;

bool doorOpen = false;
bool powerFailure = false;


// Additional shared sensor readings and alarm states for Blynk.
// Local monitoring remains independent from the cloud connection.
float temperature = NAN;
float humidity = NAN;
float dsTemp = NAN;

bool dhtTempValid = false;
bool humidityValid = false;
bool dsTempValid = false;
bool sensorFault = false;
bool temperatureAlarm = false;
bool systemAlarm = false;
bool sensorReady = false;

// DS18B20 conversion will run without blocking door/power monitoring.
const unsigned long DS_CONVERSION_TIME = 750;
unsigned long conversionStartTime = 0;
bool conversionPending = false;
bool alarmOutput = false;

// ==========================================
// BLYNK CONNECTION CONFIGURATION (ADDED)
// ==========================================

const char WIFI_SSID[] = "Wokwi-GUEST";
const char WIFI_PASS[] = "";
const char BLYNK_SERVER[] = "sgp1.blynk.cloud";
const uint16_t BLYNK_PORT = 443;
const unsigned long RECONNECT_INTERVAL = 10000;
const unsigned long TELEMETRY_INTERVAL = 10000; // demo; use 180000 for long sessions
const unsigned long SEND_INTERVAL = 200;       // at most 5 outgoing updates/sec

// A shared snapshot safely transfers readings from the local loop
// to the network task without blocking the alarm system.
struct MonitorState {
  float temperature = NAN;
  float humidity = NAN;
  float dsTemp = NAN;
  bool dhtTempValid = false;
  bool humidityValid = false;
  bool dsTempValid = false;
  bool ready = false;
  bool doorOpen = false;
  bool powerFailure = false;
  bool doorAlarm = false;
  bool temperatureAlarm = false;
  bool sensorFault = false;
  bool alarm = false;
};

MonitorState sharedState;
portMUX_TYPE stateMux = portMUX_INITIALIZER_UNLOCKED;
bool snapshotReady = false;

enum EventBit : uint8_t {
  TEMP_EVENT = 1 << 0,
  POWER_EVENT = 1 << 1,
  SENSOR_EVENT = 1 << 2,
  DOOR_EVENT = 1 << 3,
  RECOVERY_EVENT = 1 << 4
};

uint8_t pendingEvents = 0;
bool hadAlarm = false;
// Explicit declarations for Arduino's sketch preprocessor.
void networkTask(void* parameter);
void applyLocalAlarm();
void publishMonitorSnapshot();
MonitorState readSnapshot(bool& available);
uint8_t takeNextEvent();
void sendEvent(uint8_t event);


// ==========================================
// 6. SETUP
// ==========================================

void setup() {

  Serial.begin(115200);

  // Initialize sensors

  dht.begin();

  dsSensors.begin();

  // Let conversion run asynchronously while switches are monitored.
  dsSensors.setWaitForConversion(false);

  // Initialize switches

  pinMode(DOOR_PIN, INPUT_PULLUP);
  pinMode(POWER_PIN, INPUT_PULLUP);

  // Initialize outputs

  pinMode(LED_PIN, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);

  digitalWrite(LED_PIN, LOW);
  noTone(BUZZER_PIN);

  Serial.println();
  Serial.println("================================");
  Serial.println(" SMART MEDICAL REFRIGERATOR");
  Serial.println(" Monitoring System Started");
  Serial.println("================================");

  Serial.println("DHT22 initialized");
  Serial.println("DS18B20 initialized");
  Serial.println("Door monitoring enabled");
  Serial.println("Power monitoring enabled");

  // Start the first sensor conversion and switch check immediately.
  previousMillis = millis() - READ_INTERVAL;
  previousSwitchMillis = millis() - SWITCH_INTERVAL;

  // Keep WiFi / Blynk on a separate ESP32 task so connection delays do not
  // stop the local alarm or the door timer.
  if (strcmp(BLYNK_AUTH_TOKEN, "YOUR_AUTH_TOKEN") == 0) {
    Serial.println("[Cloud] Add your private Auth Token to enable Blynk.");
  } else if (xTaskCreate(networkTask, "BlynkNetwork", 12288, NULL, 1, NULL) != pdPASS) {
    Serial.println("[Cloud] Could not start network task; local monitoring continues.");
  }
}


// ==========================================
// 7. MAIN LOOP
// ==========================================

void loop() {

  unsigned long currentMillis = millis();
  bool switchUpdated = false;


  // --------------------------------------
  // A. READ DOOR AND POWER SWITCHES
  // Every 50 milliseconds
  // --------------------------------------

  if (currentMillis - previousSwitchMillis >= SWITCH_INTERVAL) {

    previousSwitchMillis = currentMillis;
    switchUpdated = true;

    doorState = digitalRead(DOOR_PIN);
    powerState = digitalRead(POWER_PIN);

    doorOpen = (doorState == DOOR_OPEN_LEVEL);

    powerFailure = (powerState == POWER_FAILURE_LEVEL);


    // --------------------------------------
    // B. DOOR 30-SECOND GRACE PERIOD
    // --------------------------------------

    if (doorOpen) {

      if (!doorTimerStarted) {

        doorOpenStartTime = currentMillis;

        doorTimerStarted = true;

      }

      if (currentMillis - doorOpenStartTime >= DOOR_GRACE_PERIOD) {

        doorAlarm = true;

      }

    } else {

      doorTimerStarted = false;

      doorAlarm = false;

    }

  }


  // --------------------------------------
  // C. READ SENSORS EVERY 2 SECONDS
  // --------------------------------------

  // Start a conversion every 2 seconds, then read it after 750 ms.
  // This avoids waiting inside requestTemperatures().
  if (!conversionPending && currentMillis - previousMillis >= READ_INTERVAL) {

    previousMillis = currentMillis;
    dsSensors.requestTemperatures();
    conversionStartTime = millis();
    conversionPending = true;

  }

  if (conversionPending && millis() - conversionStartTime >= DS_CONVERSION_TIME) {

    conversionPending = false;

    // --------------------------------------
    // D. READ DHT22
    // --------------------------------------

    temperature = dht.readTemperature();

    humidity = dht.readHumidity();


    // --------------------------------------
    // E. READ DS18B20
    // --------------------------------------

    dsTemp = dsSensors.getTempCByIndex(0);


    // --------------------------------------
    // F. CHECK SENSOR VALIDITY
    // --------------------------------------

    dhtTempValid =
        isfinite(temperature) &&
        temperature >= -40 &&
        temperature <= 80;

    humidityValid =
        isfinite(humidity) &&
        humidity >= 0 &&
        humidity <= 100;

    dsTempValid =
        dsTemp != DEVICE_DISCONNECTED_C &&
        isfinite(dsTemp) &&
        dsTemp >= -55 &&
        dsTemp <= 125;


    sensorReady = true;

    sensorFault =
        !dhtTempValid ||
        !humidityValid ||
        !dsTempValid;


    // --------------------------------------
    // G. TEMPERATURE ALARM
    // --------------------------------------

    bool dhtTemperatureAlarm =
        dhtTempValid &&
        (temperature < MIN_TEMP ||
         temperature > MAX_TEMP);


    bool dsTemperatureAlarm =
        dsTempValid &&
        (dsTemp < MIN_TEMP ||
         dsTemp > MAX_TEMP);


    temperatureAlarm =
        dhtTemperatureAlarm ||
        dsTemperatureAlarm;


    // --------------------------------------
    // H. DETERMINE SYSTEM ALARM
    // --------------------------------------

    systemAlarm =
        temperatureAlarm ||
        doorAlarm ||
        powerFailure ||
        sensorFault;


    // --------------------------------------
    // I. CONTROL LED AND BUZZER
    // --------------------------------------

    applyLocalAlarm();

    // Update the Blynk snapshot and detect new fault / recovery events.
    publishMonitorSnapshot();


    // ======================================
    // 8. SERIAL MONITOR OUTPUT
    // ======================================

    Serial.println();
    Serial.println("---------- SENSOR READINGS ----------");


    // DHT22

    Serial.print("DHT22 Temperature: ");

    if (dhtTempValid) {
      Serial.print(temperature);
      Serial.println(" C");
    } else {
      Serial.println("SENSOR ERROR");
    }


    Serial.print("Humidity: ");

    if (humidityValid) {
      Serial.print(humidity);
      Serial.println(" %");
    } else {
      Serial.println("SENSOR ERROR");
    }


    // DS18B20

    Serial.print("DS18B20 Temperature: ");

    if (dsTempValid) {
      Serial.print(dsTemp);
      Serial.println(" C");
    } else {
      Serial.println("SENSOR ERROR");
    }


    // Door status

    Serial.print("Door Status: ");

    if (doorOpen) {

      Serial.println("OPEN");

      if (!doorAlarm && doorTimerStarted) {

        unsigned long elapsed =
            millis() - doorOpenStartTime;

        unsigned long remaining =
            elapsed >= DOOR_GRACE_PERIOD ? 0 :
            (DOOR_GRACE_PERIOD - elapsed) / 1000;

        Serial.print("Door Alarm In: ");
        Serial.print(remaining);
        Serial.println(" seconds");

      }

    } else {

      Serial.println("CLOSED");

    }


    // Power status

    Serial.print("Power Status: ");

    if (powerFailure) {
      Serial.println("POWER FAILURE");
    } else {
      Serial.println("POWER AVAILABLE");
    }


    // ======================================
    // 9. ALARM REASONS
    // ======================================

    Serial.println("---------- SYSTEM STATUS ----------");


    if (temperatureAlarm) {
      Serial.println("WARNING: TEMPERATURE OUT OF RANGE");
    }

    if (doorOpen && !doorAlarm) {
      Serial.println("WARNING: DOOR OPEN - GRACE PERIOD");
    }

    if (doorAlarm) {
      Serial.println("ALARM: REFRIGERATOR DOOR OPEN FOR 30 SECONDS");
    }

    if (powerFailure) {
      Serial.println("WARNING: POWER FAILURE DETECTED");
    }

    if (sensorFault) {
      Serial.println("ERROR: SENSOR READING FAILURE");
    }


    if (systemAlarm) {

      Serial.println("SYSTEM STATUS: ALARM ACTIVE");

    } else if (doorOpen) {

      Serial.println("SYSTEM STATUS: WARNING");

    } else {

      Serial.println("SYSTEM STATUS: NORMAL");

    }


    Serial.println("-----------------------------------");

  }


  // --------------------------------------
  // J. UPDATE ALARM OUTPUTS
  // Check current switch states continuously
  // --------------------------------------

  // Temperature and sensor alarms are updated
  // every 2 seconds, while door and power states
  // are monitored every 50 milliseconds.

  // The complete alarm output is updated below
  // using the latest available sensor values.

  if (switchUpdated) {

    systemAlarm =
        temperatureAlarm ||
        doorAlarm ||
        powerFailure ||
        sensorFault;

    applyLocalAlarm();
    publishMonitorSnapshot();

  }

  delay(1); // Yield to other ESP32 tasks without stopping local monitoring.

}


// ==========================================
// 10. LOCAL ALARM OUTPUT HELPER (ADDED)
// ==========================================

// The original LED / buzzer behavior is shared by both sections I and J.
// Only update the output when the alarm state changes.
void applyLocalAlarm() {

  if (systemAlarm == alarmOutput) return;

  if (systemAlarm) {

    digitalWrite(LED_PIN, HIGH);

    tone(BUZZER_PIN, BUZZER_FREQUENCY);

  } else {

    digitalWrite(LED_PIN, LOW);

    noTone(BUZZER_PIN);

  }

  alarmOutput = systemAlarm;

}


// ==========================================
// 11. BLYNK SNAPSHOT AND FAILURE EVENTS (ADDED)
// ==========================================

void publishMonitorSnapshot() {
  MonitorState state;
  state.temperature = temperature;
  state.humidity = humidity;
  state.dsTemp = dsTemp;
  state.dhtTempValid = dhtTempValid;
  state.humidityValid = humidityValid;
  state.dsTempValid = dsTempValid;
  state.ready = sensorReady;
  state.doorOpen = doorOpen;
  state.powerFailure = powerFailure;
  state.doorAlarm = doorAlarm;
  state.temperatureAlarm = temperatureAlarm;
  state.sensorFault = sensorFault;
  state.alarm = systemAlarm;

  // Queue events on rising edges only (not on every sensor reading).
  portENTER_CRITICAL(&stateMux);
  if (state.temperatureAlarm && !sharedState.temperatureAlarm)
    pendingEvents |= TEMP_EVENT;
  if (state.powerFailure && !sharedState.powerFailure)
    pendingEvents |= POWER_EVENT;
  if (state.sensorFault && !sharedState.sensorFault)
    pendingEvents |= SENSOR_EVENT;
  if (state.doorAlarm && !sharedState.doorAlarm)
    pendingEvents |= DOOR_EVENT;

  if (state.alarm) {
    hadAlarm = true;
    // A newer active fault supersedes a recovery not yet reported.
    pendingEvents &= ~RECOVERY_EVENT;
  } else if (hadAlarm && state.ready && !state.doorOpen) {
    pendingEvents |= RECOVERY_EVENT;
    hadAlarm = false;
  }

  sharedState = state;
  snapshotReady = true;
  portEXIT_CRITICAL(&stateMux);
}

// ==========================================
// 12. BLYNK CLOUD COMMUNICATION (ADDED)
// ==========================================

MonitorState readSnapshot(bool& available) {
  portENTER_CRITICAL(&stateMux);
  MonitorState copy = sharedState;
  available = snapshotReady;
  portEXIT_CRITICAL(&stateMux);
  return copy;
}

uint8_t takeNextEvent() {
  portENTER_CRITICAL(&stateMux);
  uint8_t event = 0;
  for (uint8_t bit = 1; bit <= RECOVERY_EVENT; bit <<= 1) {
    if (pendingEvents & bit) {
      event = bit;
      pendingEvents &= ~bit;
      break;
    }
  }
  portEXIT_CRITICAL(&stateMux);
  return event;
}

void sendEvent(uint8_t event) {
  switch (event) {
    case TEMP_EVENT:
      Blynk.logEvent("temperature_alarm", "A refrigerator temperature excursion was detected.");
      break;
    case POWER_EVENT:
      Blynk.logEvent("power_failure", "A refrigerator power failure was detected.");
      break;
    case SENSOR_EVENT:
      Blynk.logEvent("sensor_fault", "An invalid or disconnected sensor reading was detected.");
      break;
    case DOOR_EVENT:
      Blynk.logEvent("door_alarm", "The refrigerator door was open for at least 30 seconds.");
      break;
    case RECOVERY_EVENT:
      Blynk.logEvent("system_recovered", "All monitored refrigerator conditions returned to normal.");
      break;
  }
}

void networkTask(void* parameter) {
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASS, 6);
  Blynk.config(BLYNK_AUTH_TOKEN, BLYNK_SERVER, BLYNK_PORT);

  bool wasOnline = false;
  bool attemptedBlynk = false;
  unsigned long lastWifiAttempt = millis();
  unsigned long lastBlynkAttempt = 0;
  unsigned long lastSend = 0;
  unsigned long lastTelemetry = 0;
  int lastStatus[6] = {-1, -1, -1, -1, -1, -1};
  uint8_t telemetryPending = 0;

  for (;;) {
    unsigned long now = millis();
    if (WiFi.status() != WL_CONNECTED) {
      if (Blynk.connected()) Blynk.disconnect();
      attemptedBlynk = false;
      if (now - lastWifiAttempt >= RECONNECT_INTERVAL) {
        lastWifiAttempt = now;
        Serial.println("[Cloud] Waiting for WiFi; local monitoring continues.");
        WiFi.reconnect();
      }
    } else if (!Blynk.connected()) {
      if (!attemptedBlynk || now - lastBlynkAttempt >= RECONNECT_INTERVAL) {
        attemptedBlynk = true;
        lastBlynkAttempt = now;
        Serial.println("[Cloud] Connecting to Blynk...");
        Blynk.connect(30000); // Network delays never block the local monitoring loop.
      }
    } else {
      Blynk.run();
    }

    bool online = WiFi.status() == WL_CONNECTED && Blynk.connected();
    if (online != wasOnline) {
      Serial.println(online ? "[Cloud] Blynk ONLINE" :
                              "[Cloud] Blynk OFFLINE - local monitoring continues.");
      if (online) {
        for (int i = 0; i < 6; i++) lastStatus[i] = -1;
        telemetryPending = 0x0F;
        lastTelemetry = millis();
      }
      wasOnline = online;
    }

    now = millis();
    if (online && now - lastSend >= SEND_INTERVAL) {
      bool available;
      MonitorState s = readSnapshot(available);
      if (available) {
        // Record all current states after connecting, and then only changes.
        bool status[6] = {s.doorOpen, s.powerFailure, s.temperatureAlarm,
                          s.sensorFault, s.alarm, s.doorAlarm};
        bool sent = false;
        for (int i = 0; i < 6; i++) {
          // Do not publish an all-clear sensor status before the first reading.
          if (!s.ready && (i == 2 || i == 3 || i == 4)) continue;
          int value = status[i] ? 1 : 0;
          if (lastStatus[i] != value) {
            Blynk.virtualWrite(3 + i, value); // V3-V8
            lastStatus[i] = value;
            sent = true;
            break;
          }
        }

        if (!sent) {
          uint8_t event = takeNextEvent();
          if (event) {
            sendEvent(event);
            sent = true;
          }
        }

        if (now - lastTelemetry >= TELEMETRY_INTERVAL) {
          lastTelemetry = now;
          telemetryPending = 0x0F;
        }

        // Send one measurement at a time to avoid flooding Blynk.
        // Invalid readings are skipped; V6 and the sensor_fault event flag stale data.
        if (!sent && s.ready) {
          for (int i = 0; i < 4; i++) {
            uint8_t bit = 1 << i;
            if (!(telemetryPending & bit)) continue;
            telemetryPending &= ~bit;
            if (i == 0 && s.dhtTempValid) Blynk.virtualWrite(V0, s.temperature);
            else if (i == 1 && s.humidityValid) Blynk.virtualWrite(V1, s.humidity);
            else if (i == 2 && s.dsTempValid) Blynk.virtualWrite(V2, s.dsTemp);
            else if (i == 3) Blynk.virtualWrite(V9, WiFi.RSSI());
            break;
          }
        }
        lastSend = now;
      }
    }
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

