# iLocker: IoT Smart Locker

An RFID smart locker built on the **Arduino UNO R4 WiFi**. Students unlock it with their student card or from a **Blynk** dashboard, and every accepted card scan is logged to **Google Sheets**.

ล็อกเกอร์อัจฉริยะด้วยระบบไอโอที (โปรเจกต์กลุ่ม ปี 1 เทอม 1 สาขาวิศวกรรมระบบไอโอทีและสารสนเทศ สจล.)

![iLocker, closed and open](docs/locker.png)

---

## Demo & Poster

**Demo video:** [Watch iLocker in use (Google Drive)](https://drive.google.com/file/d/1QYJn-FLBc9EM-VJpKv4vsB7PbiBFPL2O/view?usp=sharing)

<a href="docs/poster.png"><img src="docs/poster.png" width="480" alt="iLocker project poster"></a>

---

## Overview

Students in our program had nowhere to store project equipment. They carried it back and forth or left it in the co-working space, where it could be lost or damaged. iLocker replaces the key with a student card, and the dashboard can still open the locker when a card is lost.

### Key Features

* **RFID Unlock:** Opens for registered cards and shows an "Unknown Card!" message for others.
* **Remote Control:** Locks, unlocks and shows the servo status in Blynk.
* **Tilt-based Auto-lock:** Uses the MPU6050 to measure the door angle and locks again past a set threshold.
* **Scan Logging:** Sends the card holder to Google Sheets through a Google Form.
* **OLED Display:** Shows the date and time, then the card holder after a scan.

---

## System Architecture

![System diagram](docs/diagram.png)

1. **Scan:** The RC522 reads the card UID and the Arduino compares it with the registered cards.
2. **Unlock:** A match turns the servo to 90° and shows the card holder on the OLED.
3. **Report:** The card holder, timestamp and lock status go to Blynk. The card holder also goes to Google Sheets.
4. **Auto-lock:** When the door angle drops below -13° from its startup position, the servo returns to 0° after 2 seconds. Unlocking from Blynk pauses auto-lock until the switch is turned off.

<details>
<summary>Flowchart</summary>

![Flowchart](docs/flowchart.png)

</details>

---

## Hardware

| Component | Function | Connection |
| --- | --- | --- |
| **Arduino UNO R4 WiFi** | Main controller and WiFi | - |
| **RFID RC522** | Reads student cards | SPI, SS = D4, RST = D7 |
| **Servo SG90** | Moves the lock | D9 |
| **MPU6050** | Measures the door angle | I2C |
| **OLED SSD1306 (128x64)** | Displays time and card details | I2C, `0x3C` |

---

## Repository Structure

```text
iLocker/
├── iLocker.ino                  # Main firmware
├── arduino_secrets.example.h    # Template for WiFi, Blynk, form and card values
├── docs/                        # Poster, photos and diagrams
└── README.md
```

---

## Getting Started

1. Clone this repository and open `iLocker.ino` in the [Arduino IDE](https://www.arduino.cc/en/software).
2. Install the **Arduino UNO R4 Boards** package and these libraries: Blynk, MFRC522, Adafruit MPU6050, Adafruit Unified Sensor, Adafruit SSD1306, Adafruit GFX and Servo.
3. Copy `arduino_secrets.example.h` to `arduino_secrets.h` and fill in your own values. Git ignores this file.
4. Create the Blynk datastreams below, then upload the sketch.
5. Keep the door still for about 7 seconds at startup while the MPU6050 calibrates.

| Virtual Pin | Data |
| --- | --- |
| `V0` | Card holder or unknown UID |
| `V1` | Servo status |
| `V2` | Lock/unlock switch (0/1) |
| `V3` | Scan timestamp |

---

## Known Limitations

* The locker needs WiFi at startup before it can read cards.
* The clock is set from the compile time, so Blynk and OLED times are wrong after a reset.
* Auto-lock depends on the door position at startup and does not check the angle again before locking.
* Cards are checked by UID only, which can be cloned. This is a prototype, not a secure lock.

## Future Improvements

* Replace the servo with a push-pull solenoid.
* Connect to a real student card database.
* Sync the clock over NTP and allow card access without WiFi.
* Detect a closed door with a reed switch.

---

## Author

* **GitHub:** [@arcdoesntexist](https://github.com/arcdoesntexist)
* **Team:** Group project by three students, credited on the [poster](docs/poster.png)
* **Program:** IoT System and Information Engineering, KMITL
