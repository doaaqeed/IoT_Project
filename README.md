# Smart Medical Refrigerator Monitoring System

An IoT prototype for monitoring a medical refrigerator using an ESP32, temperature and humidity sensors, simulated door and power inputs, the **Blynk** IoT platform and **Node-RED**. The system provides local audible and visual alarms and remote monitoring through two dashboards: a Blynk dashboard (HTTPS) and a Node-RED dashboard (MQTT) with alert management, data logging and reports.

## Features

- DHT22 temperature and humidity monitoring and a second temperature measurement using DS18B20.
- Temperature alarm if either valid temperature reading is outside the prototype's configured range of 2–8 °C.
- Door status monitoring with a 30-second grace period before the door alarm activates.
- Simulated power failure detection and sensor fault detection.
- Local LED, buzzer and Serial Monitor status reporting.
- Blynk live telemetry, alarm indicators, historical charts and event logging.
- MQTT publishing to Node-RED: processing, normal / warning / critical classification, alert engine (start, end, duration), live dashboard, CSV logging and summary report.
- Independent local monitoring when the cloud connection is unavailable, with automatic connection retry and status synchronization on reconnection.

## System architecture

```
Sensors (DHT22, DS18B20, door, power)
        |
     ESP32  -- local alarm (LED + buzzer), works without network
        |  Wi-Fi
        +--> HTTPS --> Blynk Cloud --> Blynk dashboard, events, notifications
        +--> MQTT  --> Node-RED --> processing, alerts, dashboard, CSV log, report
```

## Hardware and simulation

| Component | ESP32 pin | Purpose |
|---|---|---|
| DHT22 | GPIO 15 | Temperature and relative humidity |
| DS18B20 | GPIO 4 | Second temperature measurement |
| Door switch | GPIO 18 | Simulated door status |
| Power switch | GPIO 19 | Simulated power availability |
| Buzzer | GPIO 22 | Audible alarm |
| Red LED | GPIO 23 | Visual alarm |

The switches represent the refrigerator door and power supply status in Wokwi; they do not actually interrupt the ESP32's power. The switch inputs use internal pull-ups and active-low detection. The DS18B20 uses a OneWire bus with a pull-up resistor.

[Wokwi circuit](screenshots/01_Wokwi_Circuit.png)

## System operation

The ESP32 reads and validates sensor data, monitors door and power inputs, and evaluates alarm conditions. A separate FreeRTOS network task handles Wi-Fi, MQTT and Blynk communication, keeping local monitoring independent of network connection delays.

The overall local alarm activates for a temperature excursion, a power failure, a sensor fault, or a door that has remained open for at least 30 seconds. Opening the door for less than 30 seconds produces a warning, not a door alarm. Once all relevant conditions return to normal, the system clears its alarm. Sensor readings are checked for validity before transmission; invalid readings are not sent as normal measurements (over MQTT an invalid value is sent as `null` with its `*_valid` flag set to `false`).

## Blynk configuration

Create a device from a Blynk template and configure the virtual pin datastreams to match `sketch.ino`.

| Virtual pin | Datastream | Type / unit |
|---|---|---|
| V0 | DHT22 temperature | Double, °C |
| V1 | Humidity | Double, % |
| V2 | DS18B20 temperature | Double, °C |
| V3 | Door status | Integer, 0/1 |
| V4 | Power failure | Integer, 0/1 |
| V5 | Temperature alarm | Integer, 0/1 |
| V6 | Sensor fault | Integer, 0/1 |
| V7 | System alarm | Integer, 0/1 |
| V8 | Door alarm | Integer, 0/1 |
| V9 | Wi-Fi signal strength | Integer, dBm |

Configure template events with these codes if event logging is required:

| Event name | Event code |
|---|---|
| Temperature Alarm | `temperature_alarm` |
| Power Failure | `power_failure` |
| Sensor Fault | `sensor_fault` |
| Door Alarm | `door_alarm` |
| System Recovered | `system_recovered` |

The dashboard uses gauges, status indicators, historical charts, an RSSI display and the event log. Enable notifications for desired events in Blynk if notification delivery is required.

## MQTT and Node-RED integration

The ESP32 publishes one JSON message every 2 seconds. Node-RED subscribes to it. **Blynk is optional:** without a Blynk token only Blynk is disabled and MQTT keeps running.

### MQTT settings (in `sketch.ino`)

| Setting | Value |
|---|---|
| Broker / port | `broker.hivemq.com` / `1883` (public broker, demonstration only) |
| Topic (`MQTT_TOPIC`) | `your-unique-name/FRIDGE_001/sensors` — **change it to your own unique name** |
| Client ID (`MQTT_CLIENT_ID`) | must also be unique |
| Interval | 2 seconds |

Example message:

```json
{"fridge_id":"FRIDGE_001","dht_temperature":5.0,"ds18b20_temperature":5.0,
 "humidity":44.5,"door":"closed","power":"on",
 "dht_valid":true,"ds18b20_valid":true,"humidity_valid":true,"esp_alarm":false}
```

The public broker has no authentication, so anyone who knows the topic can read the data. For a real system use a private broker with credentials and TLS.

### Node-RED setup

1. Install Node.js and Node-RED, run `node-red` and open `http://127.0.0.1:1880`.
2. Menu → Manage palette → Install → `@flowfuse/node-red-dashboard`.
3. Menu → Import → select `flows.json`.
4. In tab **01 - Sensor Input**, open the `mqtt in` node and set the same topic as in the sketch. Set the test Inject node's repeat to *none*.
5. In tabs **05 - Database** and **07 - Reports**, change the file paths to a folder on your computer.
6. Press **Deploy**. The `mqtt in` node must show *connected*.
7. Open the dashboard: `http://127.0.0.1:1880/dashboard`.

### Node-RED flows

| Flow | Function |
|---|---|
| 01 - Sensor Input | MQTT input and timestamp |
| 02 - Data Processing | Validation, sensor comparison, normal / warning / critical |
| 03 - Alert Engine | Active alerts, 30 s door delay, alert duration, no repeated alerts |
| 04 - Dashboard | Gauges, status, door, power, alert list, temperature chart |
| 05 - Database | Appends every reading to `fridge_history.csv` |
| 06 - Notifications | Notification when an alert starts and when it ends (with duration) |
| 07 - Reports | Creates `fridge_summary.txt` from the CSV |

Classification: **critical** = temperature outside 2–8 °C, power failure or sensor error; **warning** = door open, or the two temperature sensors differ by more than 1.5 °C. The ESP32 enforces the safety alarm locally; Node-RED adds the sensor-comparison check and the alert history.

To count only a specific test session in the report, set `REPORT_FROM` at the top of the *Summarize* function (tab 07) to a start time in UTC, for example `"2026-12-19T16:30:00Z"`.

## How to run

1. Open the Wokwi simulation, using `wokwi-project.txt` as the project reference, or recreate the project with `sketch.ino`, `diagram.json` and `libraries.txt`.
2. Make sure the simulation has the required Blynk, PubSubClient, DHT, OneWire and DallasTemperature libraries and their dependencies.
3. In `sketch.ino`, change `MQTT_TOPIC` and `MQTT_CLIENT_ID` to your own unique names.
4. For Blynk monitoring, configure the template ID, template name and Blynk server in the sketch to match your own device/template and region. The simulation uses `Wokwi-GUEST` for Wi-Fi.
5. Keep `BLYNK_AUTH_TOKEN` in a private `secrets.h` file in the sketch directory, or configure it only in a private simulation. For example:
   ```cpp
   #define BLYNK_AUTH_TOKEN "YOUR_PRIVATE_DEVICE_TOKEN"
   ```
   The committed sketch uses the placeholder `YOUR_AUTH_TOKEN` as its fallback. Do not commit `secrets.h` or any real credentials. Local monitoring and MQTT work without a Blynk token.
6. Start the simulation and inspect the Serial Monitor. Look for `[MQTT] Connected` (Node-RED) and `[Cloud] Blynk ONLINE` (Blynk, if a token is configured).
7. Start Node-RED (see above) and open its dashboard, and/or the Blynk dashboard.
8. For a normal test, set both temperature sensors to 5 °C, close the door and set power to available. Adjust the simulated sensors and switches to reproduce the test scenarios below, and return the settings to normal when finished.

## Dashboard screenshots

- [Live measurements and gauges](screenshots/02_Blynk_Dashboard1.png)
- [Alarm indicators and temperature chart](screenshots/02_Blynk_Dashboard2.png)
- [Humidity and second-temperature charts](screenshots/02_Blynk_Dashboard3.png)
- [Events section](screenshots/02_Blynk_Dashboard4.png)

Some dashboard captures were taken after the simulation disconnected and show the last received data rather than current live readings.

## Testing and results

### ESP32 and Blynk tests

| Test | Observed result | Evidence |
|---|---|---|
| Temperature outside the configured range | Temperature warning and active system alarm; temperature event recorded in Blynk | [Wokwi](screenshots/03_Temperature_Alarm.png), [Blynk event](screenshots/03_Temperature_Alarm_Blynk.png) |
| Simulated power failure | Power failure warning and active system alarm; power failure indicator activated | [Wokwi](screenshots/04_Power_Failure.png), [Blynk](screenshots/04_Power_Failure_Blynk.png) |
| Door open for less than 30 seconds | Countdown and warning; door alarm not yet active | [Wokwi](screenshots/05_Door_Grace_Period.png), [Blynk](screenshots/05_Door_Grace_Period_Blynk.png) |
| Door open for at least 30 seconds | Door alarm, buzzer and LED activate; system alarm active | [Wokwi](screenshots/06_Door_Alarm.png), [Blynk](screenshots/06_Door_Alarm_Blynk.png) |
| Simulated DS18B20 reading failure | Sensor error and active system alarm; sensor fault indicator and event recorded | [Wokwi](screenshots/07_Sensor_Fault.png), [Blynk](screenshots/07_Sensor_Fault_Blynk.png), [Sensor fault event](screenshots/09_Notifications_Events_Sensor_Fault.png) |
| Historical data | Temperature and humidity changes recorded and displayed | [DHT22 temperature](screenshots/08_Historical_Charts_DHT22.png), [Humidity and DS18B20](screenshots/08_Historical_Charts.png) |
| Cloud event history | Temperature excursion, power failure and system recovery events recorded | [Blynk events](screenshots/09_Notifications_Events.png) |
| Normal conditions restored | Both temperature readings 5 °C, humidity 44.5%, door closed, power available and system NORMAL | [Wokwi](screenshots/10_System_Recovery.png) |

The door alarm is demonstrated by the serial output and dashboard indicators; the screenshots do not separately confirm a `door_alarm` entry in the Blynk event history. Local readings and alarm detection were also observed continuing while Blynk was offline.

### Node-RED integration tests

Executed with the ESP32 simulation connected to Node-RED over MQTT. Expected and actual results for each test are in the project report.

| ID | Scenario | Result |
|---|---|---|
| T1 | Normal operation | Passed |
| T2 | High temperature (about 12 °C) | Passed |
| T3 | Low temperature (about 0 °C) | Passed |
| T4 | Door open and power failure together | Passed |
| T5 | Return to normal after an alarm | Passed |
| T6 | Door open only (30 s grace period, then door alert) | Passed |
| T7 | Power failure only | Passed |
| T8 | Temperature sensors disagree (Node-RED warning) | Passed |
| T9 | Alert resolved with duration | Passed |
| T10 | Sensor fault | Passed |
| T11 | Node-RED stopped (local alarm still works) | Passed |
| T12 | Wi-Fi lost (local alarm still works, MQTT reconnects) | Passed |
| T13 | Blynk data and events | Passed |
| T14 | Low temperature with door open | Passed |
| T15 | Alert notification with duration | Passed |

## Repository structure

```
IoT_Project/
├── sketch.ino                  # ESP32 firmware (sensors, local alarm, Blynk, MQTT)
├── diagram.json                # Wokwi circuit configuration
├── libraries.txt               # Wokwi library dependencies
├── wokwi-project.txt           # Wokwi project reference
├── flows.json                  # Exported Node-RED flows (7 tabs)
├── fridge_history.csv          # Example reading log written by the Database flow
├── fridge_summary.txt          # Example summary produced by the Reports flow
├── notifications_log.csv       # Example log written by the Notifications flow
├── Architecture Diagram.pdf    # System architecture diagram
├── Smart_Medical_Report.pdf    # Full project report
├── screenshots/                # Simulation, dashboard and testing evidence
├── .gitignore                  # Keeps secrets.h out of the repository
└── README.md                   # Project documentation
```

`secrets.h` is intentionally not part of the repository.

## Documentation

- [Project report (PDF)](Smart_Medical_Report.pdf)
- [Architecture diagram (PDF)](Architecture%20Diagram.pdf)

## Limitations

This is an educational simulation prototype, not a validated medical storage or safety system. The simulated power failure uses a switch, so actual hardware would need suitable power sensing and backup power to continue operating during a real outage. The prototype's temperature thresholds are configurable; real storage requirements depend on the stored products. No humidity limit is implemented. The public MQTT broker has no authentication and is for demonstration only. Node-RED stores history in a CSV file rather than a database. Sensor accuracy, real-world reliability, sustained offline event delivery and notification delivery require additional testing before deployment.
