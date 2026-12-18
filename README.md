# Smart Medical Refrigerator Monitoring System

An IoT prototype for monitoring a medical refrigerator using an ESP32, temperature and humidity sensors, simulated door and power inputs, and the Blynk IoT platform. The system provides local audible and visual alarms and remote monitoring through a web dashboard.

## Features

- DHT22 temperature and humidity monitoring and a second temperature measurement using DS18B20.
- Temperature alarm if either valid temperature reading is outside the prototype's configured range of 2–8 °C.
- Door status monitoring with a 30-second grace period before the door alarm activates.
- Simulated power failure detection and sensor fault detection.
- Local LED, buzzer and Serial Monitor status reporting.
- Blynk live telemetry, alarm indicators, historical charts and event logging.
- Independent local monitoring when the cloud connection is unavailable, with automatic connection retry and status synchronization on reconnection.

## Hardware and simulation

| Component | ESP32 pin | Purpose |
| --- | --- | --- |
| DHT22 | GPIO 15 | Temperature and relative humidity |
| DS18B20 | GPIO 4 | Second temperature measurement |
| Door switch | GPIO 18 | Simulated door status |
| Power switch | GPIO 19 | Simulated power availability |
| Buzzer | GPIO 22 | Audible alarm |
| Red LED | GPIO 23 | Visual alarm |

The switches represent the refrigerator door and power supply status in Wokwi; they do not actually interrupt the ESP32's power. The switch inputs use internal pull-ups and active-low detection. The DS18B20 uses a OneWire bus with a pull-up resistor.

![Wokwi circuit](screenshots/01_Wokwi_Circuit.png)

## System operation

The ESP32 reads and validates sensor data, monitors door and power inputs, and evaluates alarm conditions. A separate FreeRTOS network task handles Wi-Fi and Blynk communication, keeping local monitoring independent of network connection delays.

The overall local alarm activates for a temperature excursion, a power failure, a sensor fault, or a door that has remained open for at least 30 seconds. Opening the door for less than 30 seconds produces a warning, not a door alarm. Once all relevant conditions return to normal, the system clears its alarm. Sensor readings are checked for validity before transmission; invalid readings are not sent as normal measurements.

## Blynk configuration

Create a device from a Blynk template and configure the virtual pin datastreams to match `sketch.ino`.

| Virtual pin | Datastream | Type / unit |
| --- | --- | --- |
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
| --- | --- |
| Temperature Alarm | `temperature_alarm` |
| Power Failure | `power_failure` |
| Sensor Fault | `sensor_fault` |
| Door Alarm | `door_alarm` |
| System Recovered | `system_recovered` |

The dashboard uses gauges, status indicators, historical charts, an RSSI display and the event log. Enable notifications for desired events in Blynk if notification delivery is required.

## How to run

1. Open the Wokwi simulation, using `wokwi-project.txt` as the project reference, or recreate the project with `sketch.ino`, `diagram.json` and `libraries.txt`.
2. Make sure the simulation has the required Blynk, DHT, OneWire and DallasTemperature libraries and their dependencies.
3. For cloud monitoring, configure the template ID, template name and Blynk server in the sketch to match your own device/template and region. The simulation uses `Wokwi-GUEST` for Wi-Fi.
4. Keep `BLYNK_AUTH_TOKEN` in a private `secrets.h` file in the sketch directory, or configure it only in a private simulation. For example:

   ```cpp
   #define BLYNK_AUTH_TOKEN "YOUR_PRIVATE_DEVICE_TOKEN"
   ```

   The committed sketch should use the placeholder `YOUR_AUTH_TOKEN` as its fallback. Do not commit `secrets.h` or any real credentials. Local monitoring can be used without cloud credentials.
5. Start the simulation and inspect the Serial Monitor. For a normal test, set both temperature sensors to 5 °C, close the door and set power to available.
6. For an online test, wait for `[Cloud] Blynk ONLINE`, then open the corresponding device dashboard in Blynk.
7. Adjust the simulated sensors and switches to reproduce the test scenarios below. Return the settings to normal when finished.

## Dashboard screenshots

- [Live measurements and gauges](screenshots/02_Blynk_Dashboard1.png)
- [Alarm indicators and temperature chart](screenshots/02_Blynk_Dashboard2.png)
- [Humidity and second-temperature charts](screenshots/02_Blynk_Dashboard3.png)
- [Events section](screenshots/02_Blynk_Dashboard4.png)

Some dashboard captures were taken after the simulation disconnected and show the last received data rather than current live readings.

## Testing and results

| Test | Observed result | Evidence |
| --- | --- | --- |
| Temperature outside the configured range | Temperature warning and active system alarm; temperature event recorded in Blynk | [Wokwi](screenshots/03_Temperature_Alarm.png), [Blynk event](screenshots/03_Temperature_Alarm_Blynk.png) |
| Simulated power failure | Power failure warning and active system alarm; power failure indicator activated | [Wokwi](screenshots/04_Power_Failure.png), [Blynk](screenshots/04_Power_Failure_Blynk.png) |
| Door open for less than 30 seconds | Countdown and warning; door alarm not yet active | [Wokwi](screenshots/05_Door_Grace_Period.png), [Blynk](screenshots/05_Door_Grace_Period_Blynk.png) |
| Door open for at least 30 seconds | Door alarm, buzzer and LED activate; system alarm active | [Wokwi](screenshots/06_Door_Alarm.png), [Blynk](screenshots/06_Door_Alarm_Blynk.png) |
| Simulated DS18B20 reading failure | Sensor error and active system alarm; sensor fault indicator and event recorded | [Wokwi](screenshots/07_Sensor_Fault.png), [Blynk](screenshots/07_Sensor_Fault_Blynk.png), [Sensor fault event](screenshots/09_Notifications_Events_Sensor_Fault.png) |
| Historical data | Temperature and humidity changes recorded and displayed | [DHT22 temperature](screenshots/08_Historical_Charts_DHT22.png), [Humidity and DS18B20](screenshots/08_Historical_Charts.png) |
| Cloud event history | Temperature excursion, power failure and system recovery events recorded | [Blynk events](screenshots/09_Notifications_Events.png) |
| Normal conditions restored | Both temperature readings 5 °C, humidity 44.5%, door closed, power available and system NORMAL | [Wokwi](screenshots/10_System_Recovery.png) |

The door alarm is demonstrated by the serial output and dashboard indicators; the screenshots do not separately confirm a `door_alarm` entry in the Blynk event history. Local readings and alarm detection were also observed continuing while Blynk was offline.

## Repository structure

```text
IoT_Project/
├── sketch.ino          # ESP32 firmware and Blynk integration
├── diagram.json        # Wokwi circuit configuration
├── libraries.txt       # Wokwi library dependencies
├── wokwi-project.txt   # Wokwi project reference
├── screenshots/        # Simulation and dashboard testing evidence
└── README.md           # Project documentation
```

## Limitations

This is an educational simulation prototype, not a validated medical storage or safety system. The simulated power failure uses a switch, so actual hardware would need suitable power sensing and backup power to continue operating during a real outage. The prototype's temperature thresholds are configurable; real storage requirements depend on the stored products. Sensor accuracy, real-world reliability, sustained offline event delivery and notification delivery require additional testing before deployment.
