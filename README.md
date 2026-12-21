# COPD Monitor: ESP32-S3 Firmware

> 🇻🇳 **Tóm tắt:** Firmware C/C++ (Arduino) cho thiết bị đeo của đồ án tốt nghiệp
> "Hệ thống cảnh báo sớm suy hô hấp cho bệnh nhân COPD". ESP32-S3 đọc nhịp thở
> (cảm biến flex), nhịp tim và SpO₂ (MAX30102), nhiệt độ (NTC 10K), hiển thị trên
> OLED, xếp mức cảnh báo 0–3 và gửi dữ liệu JSON qua WiFi/MQTT mỗi giây.
> Phần kỹ thuật bên dưới viết bằng tiếng Anh.

Firmware for the wearable device in my graduation project, a COPD patient
monitoring prototype. It runs on an ESP32-S3, reads four vital signs, decides an
alert level on the device and publishes the readings over MQTT to a backend.

```mermaid
flowchart LR
    S1[Flex sensor<br/>breathing] --> E[ESP32-S3]
    S2[MAX30102<br/>HR + SpO2] --> E
    S3[NTC 10K<br/>temperature] --> E
    E --> O[OLED + Serial]
    E -->|WiFi + MQTT, JSON every 1 s| B[Node.js backend]
```

The backend, Docker setup and CI are in
[copd-devops](https://github.com/kiwi12345-nn/copd-devops); the web dashboard is
in [copd-dashboard](https://github.com/kiwi12345-nn/copd-dashboard).

## What the firmware does

- **Respiration rate (RR):** reads a flex sensor every 20 ms, keeps a slowly
  adapting baseline and detects a breath as a rise, a peak and a drop (with a
  650 ms debounce). After at least two valid breaths in a row it computes
  RR = 60000 / T, where T is the average time between breaths in ms. The value
  is cleared if no new breath is found for about 20 seconds. Values outside
  1–60 breaths/min are rejected.
- **Heart rate and SpO₂:** reads a DFRobot Gravity MAX30102 over I2C every 0.5 s.
  If the sensor stops returning values, the firmware restarts it.
- **Temperature:** reads an NTC 10K thermistor on an ADC pin.
- **Alert level (0–3):** each vital sign gets a level from fixed thresholds
  (table below); the device alert is the highest level.
- **Early warning:** after a 3-minute stabilisation period, it keeps a sliding
  window of recent readings and extrapolates the trend 5 minutes ahead. It is
  rule-based and does not use a trained model.
- **Output:** SSD1306 128x64 OLED (via U8g2), Serial log, and a JSON message sent
  by MQTT every second. A buzzer is supported but disabled by default.
- **Connection handling:** WiFi and MQTT reconnect automatically every 10 seconds.

### Alert thresholds

| Level | RR (breaths/min) | SpO₂ (%) | HR (bpm) | Temperature (°C) |
|---|---|---|---|---|
| 0 normal | 12–20 | 88–92 | 51–90 | 36.0–38.0 |
| 1 mild | 21–24 | 93–94 | 91–110 | 38.1–39.0 |
| 2 high | 9–11 or 25–30 | 86–87 or ≥ 95 | 41–50 or 111–130 | 35.1–35.9 or ≥ 39.1 |
| 3 emergency | ≤ 8 or ≥ 31 | ≤ 85 | ≤ 40 or ≥ 131 | ≤ 35.0 |

These are prototype thresholds that I chose while building the project. They are
not clinically validated.

## Hardware

| Part | Connection |
|---|---|
| ESP32-S3 board | |
| Flex sensor (breathing) | ADC pin 1 |
| NTC 10K thermistor | ADC pin 5 |
| DFRobot Gravity MAX30102 (I2C, address 0x57) | SDA 10, SCL 9 |
| OLED display (U8g2) | SDA 6, SCL 7 |
| Buzzer (optional, `USE_BUZZER 0`) | pin 4 |

## Build and upload

1. Install the Arduino IDE with the ESP32 board package, and select your
   ESP32-S3 board.
2. Install these libraries: **PubSubClient**, **U8g2** and
   **DFRobot_BloodOxygen_S**. `WiFi`, `HTTPClient` and `Wire` come with the ESP32
   package.
3. Copy `copd_monitor/secrets.example.h` to `copd_monitor/secrets.h` and enter
   your WiFi name and password. `secrets.h` is listed in `.gitignore`.
4. Open `copd_monitor/copd_monitor.ino` (the other `.ino` files open as tabs), then
   build and upload.
5. Open the Serial Monitor to see the readings.

## Code layout

The sketch is split into tabs by job. The Arduino IDE joins all `.ino` files in
the folder into one program, so they share the settings and global state that
live in `copd_monitor.ino`.

| File | What it does |
|---|---|
| `copd_monitor.ino` | Settings, global state, `setup()` and `loop()` |
| `respiration.ino` | Flex sensor filtering, calibration, breath detection, respiration rate |
| `max30102.ino` | Heart rate and SpO₂: start, restart, keep-alive, reading |
| `temperature.ino` | NTC 10K temperature |
| `alerts.ino` | Current alert level 0-3 from the four vital signs |
| `early_warning.ino` | Sliding window and 5-minute trend forecast |
| `connectivity.ino` | WiFi, MQTT publishing, optional ThingSpeak upload |
| `display.ino` | OLED screen and Serial status output |
| `helpers.ino` | Readiness checks, status text, JSON escaping, buzzer |
| `secrets.example.h` | Placeholder for WiFi and ThingSpeak settings |

## MQTT message

The device publishes to the topic `copd/patient1/data` on `broker.emqx.io:1883`.
Main fields:

```json
{"device":"COPD_01","ready":1,"rr":16,"spo2":95,"hr":78,"temp":36.8,
 "alert_level":0,"predict_ready":1,"predict_level":0,
 "rr_pred_5min":16.2,"wifi":1,"mqtt":1}
```

`spo2`, `hr` and `temp` are `null` when the sensor has no valid reading.

## Security notes

- WiFi credentials and the ThingSpeak key are kept in `secrets.h`, which is not
  committed. Only `secrets.example.h` with placeholders is in this repository.
- Credentials that were hard-coded in the first version of this code were
  removed before publishing.
- The device uses the free public broker `broker.emqx.io` without a password or
  TLS, so anyone could read or send to the topic. The
  [copd-devops](https://github.com/kiwi12345-nn/copd-devops) repository runs a
  private Mosquitto broker with authentication; this firmware has not been
  updated to use it yet.

## Known limitations

- The code is split into tabs by job, but they still share global variables in
  `copd_monitor.ino`. With more time I would move each part into its own module
  (`.h`/`.cpp`) with a small interface and add unit tests for the alert logic.
- Uploading to ThingSpeak is optional and turned off (`ENABLE_THINGSPEAK 0`).
- This is a student prototype. It has not been clinically validated and is not a
  medical device.

---
Ngo Thi Bich Ngoc | [GitHub](https://github.com/kiwi12345-nn) | ngtbng12@gmail.com
