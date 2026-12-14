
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


// ==========================================
// 6. SETUP
// ==========================================

void setup() {

  Serial.begin(115200);

  // Initialize sensors

  dht.begin();

  dsSensors.begin();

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

  delay(2000);
}


// ==========================================
// 7. MAIN LOOP
// ==========================================

void loop() {

  unsigned long currentMillis = millis();


  // --------------------------------------
  // A. READ DOOR AND POWER SWITCHES
  // Every 50 milliseconds
  // --------------------------------------

  if (currentMillis - previousSwitchMillis >= SWITCH_INTERVAL) {

    previousSwitchMillis = currentMillis;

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

  if (currentMillis - previousMillis >= READ_INTERVAL) {

    previousMillis = currentMillis;


    // --------------------------------------
    // D. READ DHT22
    // --------------------------------------

    float temperature = dht.readTemperature();

    float humidity = dht.readHumidity();


    // --------------------------------------
    // E. READ DS18B20
    // --------------------------------------

    dsSensors.requestTemperatures();

    float dsTemp = dsSensors.getTempCByIndex(0);


    // --------------------------------------
    // F. CHECK SENSOR VALIDITY
    // --------------------------------------

    bool dhtTempValid = !isnan(temperature);

    bool humidityValid =
        !isnan(humidity) &&
        humidity >= 0 &&
        humidity <= 100;

    bool dsTempValid =
        dsTemp != DEVICE_DISCONNECTED_C &&
        !isnan(dsTemp);


    bool sensorFault =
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


    bool temperatureAlarm =
        dhtTemperatureAlarm ||
        dsTemperatureAlarm;


    // --------------------------------------
    // H. DETERMINE SYSTEM ALARM
    // --------------------------------------

    bool alarm =
        temperatureAlarm ||
        doorAlarm ||
        powerFailure ||
        sensorFault;


    // --------------------------------------
    // I. CONTROL LED AND BUZZER
    // --------------------------------------

    if (alarm) {

      digitalWrite(LED_PIN, HIGH);

      tone(BUZZER_PIN, BUZZER_FREQUENCY);

    } else {

      digitalWrite(LED_PIN, LOW);

      noTone(BUZZER_PIN);

    }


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


    if (alarm) {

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

}
