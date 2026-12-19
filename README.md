<div align="center">

# ECG Monitoring System

### ESP32-Based Wireless Biomedical Monitoring

A browser-based, single-lead ECG monitoring prototype built with an ESP32 and AD8232.
No app, no internet: connect to its Wi-Fi and open the dashboard.

![Hardware](https://img.shields.io/badge/Hardware-ESP32-blue)
![Sensor](https://img.shields.io/badge/Sensor-AD8232-red)
![Technology](https://img.shields.io/badge/Technology-IoT-orange)
![Connectivity](https://img.shields.io/badge/Connectivity-Wi--Fi-green)
![Status](https://img.shields.io/badge/Status-Educational_Prototype-yellow)

![ECG Monitoring System cover](images/cover.jpeg)

</div>

> **Educational prototype. Not a medical device.** It has not been clinically validated and must not be used for diagnosis, emergency monitoring or treatment decisions. See the [Safety Disclaimer](#-medical-and-safety-disclaimer).

---

## Table of Contents

- [Overview](#-overview)
- [Key Features](#-key-features)
- [System Architecture](#-system-architecture)
- [How It Works](#-how-it-works)
- [Hardware](#-hardware)
- [Circuit Connections](#-circuit-connections)
- [Web Dashboard](#-web-dashboard)
- [Gallery](#-gallery)
- [Demo](#-demo)
- [Getting Started](#-getting-started)
- [Repository Structure](#-repository-structure)
- [Limitations](#-limitations)
- [Roadmap](#-roadmap)
- [Skills Demonstrated](#-skills-demonstrated)
- [Medical and Safety Disclaimer](#-medical-and-safety-disclaimer)
- [Author](#-author)

---

## 📌 Overview

The **ECG Monitoring System** is an engineering prototype that combines embedded systems, biomedical instrumentation, signal processing, wireless communication and web development.

The ESP32 creates its own Wi-Fi network. A smartphone or laptop joins that network, opens a web page served by the board, and sees the ECG waveform and related data live. Nothing needs to be installed, and no internet connection is needed for local monitoring.

The project explores how a compact, portable and accessible ECG monitoring concept could work, and it is a hands-on exercise in building hardware and software together.

## ✨ Key Features

| Area | What it does |
|---|---|
| **Live ECG** | Real-time waveform with ECG grid and R-peak markers; target sampling rate of 250 Hz |
| **Connectivity** | Wi-Fi access point served by the ESP32, plus optional USB connection |
| **Heart rate** | Estimated BPM from detected R-peaks |
| **Analysis** | R-peak count, R-R intervals, mean R-R, RMSSD (exploratory HRV) |
| **Sensing** | Temperature (NTC thermistor) and electrode lead-off detection |
| **Alerts** | Configurable heart-rate threshold with audible buzzer and alert history |
| **Sessions** | Record sessions; history with sample count, average BPM and temperature |
| **Records** | Patient and doctor profiles with notes and photos |
| **Reports** | Structured report with waveform, preview, print, PDF export and email option |

## 🏗 System Architecture

```mermaid
flowchart TD
    A[ECG Electrodes] --> B[AD8232 ECG Module]
    B --> C[ESP32 Microcontroller]
    D[NTC Thermistor] --> C
    C --> E[Active Buzzer]
    C --> F[Wi-Fi Access Point]
    F --> G[Smartphone or Laptop]
    G --> H[Web Dashboard]
    H --> I[ECG Analysis]
    H --> J[Session Management]
    H --> K[PDF Report]
    K --> L[Email Sharing]
```

## ⚙️ How It Works

1. **Power on.** The ESP32 starts a dedicated Wi-Fi network.
2. **Connect.** Join that network from a smartphone or laptop.
3. **Open the dashboard.** Go to `http://192.168.4.1` in any browser.
4. **Acquire.** The AD8232 amplifies and filters the signal from the electrodes. The ESP32 digitises it with its 12-bit ADC.
5. **Stream and analyse.** Data is sent over Wi-Fi to the dashboard for waveform display, heart-rate estimation and R-R analysis.
6. **Record and report.** Save sessions, trigger alerts, and generate a report that can be printed, saved as PDF or shared by email when internet access is available.

> **Note:** "Wireless" refers to the link between the prototype and the viewing device. The prototype itself still uses electrode leads and a USB-C power connection.

## 🔧 Hardware

| Component | Function |
|---|---|
| ESP32 | Data acquisition, processing, Wi-Fi and web serving |
| AD8232 | Single-lead ECG analog front end |
| ECG electrodes (RA, LA, RL) | Signal acquisition |
| NTC thermistor + 10 kΩ resistor | Temperature sensing (voltage divider) |
| Active buzzer | Audible alerts |
| Perfboard | Hand-soldered, point-to-point assembly |
| USB-C cable | Power and optional serial communication |

## 🔌 Circuit Connections

| ESP32 Pin | Connected To | Function |
|---|---|---|
| GPIO34 | AD8232 OUTPUT | ECG analog input |
| GPIO33 | AD8232 LO− | Lead-off detection |
| GPIO32 | AD8232 LO+ | Lead-off detection |
| GPIO35 | Thermistor divider node | Temperature sensing |
| GPIO25 | Active buzzer (+) | Alert control |
| 3V3 | AD8232 3.3 V, divider top | Power |
| GND | AD8232 GND, thermistor, buzzer (−) | Common ground |
| none | AD8232 SDN | Not connected |

Thermistor divider: `3.3 V → 10 kΩ → GPIO35 node → NTC thermistor → GND`

![Circuit diagram](images/circuit-diagram.jpeg)

> The pin mapping is taken from the project circuit diagram. Verify it against the firmware and your own hardware before building a copy. This is **not** a patient-safe circuit design.

## 🖥 Web Dashboard

| Tab | Purpose |
|---|---|
| **Live ECG** | Waveform, BPM, temperature, lead status, sample count, recording controls |
| **Analysis** | R-peaks, R-R intervals, mean R-R, RMSSD |
| **Patient Record** | Name, ID, age, sex, notes, photo |
| **Doctor** | Name, specialty, hospital or clinic, contact, notes |
| **ECG Sessions** | Saved session history |
| **Alerts** | BPM threshold, status, alert history |
| **Reports** | Report preview, print, PDF export, email option |

> HRV values (such as RMSSD) are exploratory and are not clinical measurements.

## 🖼 Gallery

| Hardware (front) | Perfboard wiring (rear) |
|---|---|
| ![Front](images/hardware-front.jpeg) | ![Rear](images/hardware-rear.jpeg) |

| Live dashboard | Analysis, sessions and alerts |
|---|---|
| ![Live dashboard](images/dashboard-live.jpeg) | ![Analysis](images/dashboard-analysis.jpeg) |

| Patient and doctor records | Reports and PDF export |
|---|---|
| ![Records](images/dashboard-records.jpeg) | ![Reports](images/dashboard-reports.jpeg) |

> **Image note:** Some dashboard photos use **edited, illustrative ECG waveforms**. They are not verified human ECG recordings and must not be read as real measurements.

## 🎥 Demo

A short demonstration video shows the hardware, dashboard navigation, signal visualisation and report export.

**Watch the demo:** [▶ Watch ECG Monitoring System Demo](demo/WhatsApp%20Video%202026-12-20%20at%202.21.28%20AM.mp4)

## 🚀 Getting Started

### Software Requirements

- Arduino IDE
- ESP32 board package
- WebSockets library by Links2004 (2.x)
- Google Chrome or Microsoft Edge

### Firmware Installation

1. Download [ECG_Monitor.ino](firmware/ECG_Monitor.ino).
2. Open the sketch in Arduino IDE.
3. Select ESP32 Dev Module.
4. Install the required libraries.
5. Select the correct COM port.
6. Upload the firmware to the ESP32.

### Wireless Monitoring

1. Power on the ESP32.
2. Connect to the ECG-MONITOR Wi-Fi network.
3. Open http://192.168.4.1 in your browser.
4. Access the ECG dashboard.

### USB Monitoring

1. Download [ecg_monitor.html](ecg_monitor.html).
2. Open the file in Chrome or Edge.
3. Connect the ESP32 through USB.
4. Connect using the dashboard's serial interface.

> For educational bench testing only. Use simulated ECG signals rather than human-connected electrodes. This prototype is not a certified medical device.




## 📁 Repository Structure

```text
ECG-Monitoring-System/
├── firmware/
│   └── ECG_Monitor.ino
├── images/
├── demo/
├── ecg_monitor.html
└── README.md
```

## ⚠️ Limitations

- Accuracy is limited; the actual achieved sampling rate has not been independently verified.
- No clinical validation or regulatory approval.
- No electrical isolation, so it is not safe for use on people while connected to mains-powered equipment.
- Heart rate, temperature and HRV values are estimates.
- Bluetooth is available on the ESP32 hardware but is not used by this project.

## 🛣 Roadmap

- [ ] Better ECG filtering and noise reduction
- [ ] Measurement calibration and accuracy testing
- [ ] Custom PCB
- [ ] Protective enclosure
- [ ] Battery-powered operation
- [ ] Electrical isolation and patient-safety design
- [ ] Secure data handling
- [ ] Cloud-based remote monitoring
- [ ] Advanced ECG analysis

## 🧠 Skills Demonstrated

**Embedded:** ESP32 programming, sensor interfacing, ADC sampling, IoT and Wi-Fi networking
**Electronics:** analog front ends, circuit design, soldering, perfboard prototyping
**Signal processing:** R-peak detection, heart-rate estimation, R-R and RMSSD analysis
**Software:** browser-based dashboard, report generation, hardware–software integration and debugging

## 🩺 Medical and Safety Disclaimer

This project is an **educational engineering prototype**. It has **not** been clinically validated and has limited measurement accuracy.

It must **not** be used for:

- Medical diagnosis
- Emergency or critical patient monitoring
- Treatment decisions
- Replacing certified medical equipment

Human-connected testing needs proper electrical isolation and a professional safety assessment. **Never connect an unvalidated electrode circuit to a person while it is connected to mains-powered equipment.**

Any future use for home monitoring or remote consultation would first require safety improvements, clinical validation and regulatory approval.

## 👤 Author

**Sidharth** — Mechatronics Engineering student
GitHub: [@Sid-pv](https://github.com/Sid-pv)

---

<div align="center">
Built out of interest in electronics, embedded systems, IoT and healthcare technology.
</div>
