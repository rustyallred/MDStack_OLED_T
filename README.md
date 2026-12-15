# MiniScope & Have-a-Heart System Repository

The MiniScope system is a modular bench instrument and signal processing platform designed to bridge discrete analog circuit design and real-time embedded visualization. The architecture consists of a high-performance microcontroller baseboard coupled with interchangeable daughtercards for analog signal generation, bio-medical monitoring, and frequency counting.

This repository contains the hardware schematics, printed circuit board layouts, and PlatformIO firmware for the **MiniScope** baseboard and the **Have-a-Heart (Mk-F)** synthetic ECG daughtercard.

---

## 1\. System Overview

The core design philosophy of the MiniScope ecosystem is hardware modularity. Rather than building dedicated, single-purpose testing tools, the MiniScope baseboard provides a centralized visualization and processing hub. Specialized analog front-ends attach directly via a standardized daughtercard interface socket.

When paired with the **Have-a-Heart** daughtercard, the combined system operates as a self-contained cardiac waveform simulator and mini-oscilloscope. The Have-a-Heart card generates realistic synthetic cardiac electrical impulses, while the MiniScope samples the incoming waveform, renders the dynamic trace onto a high-contrast OLED screen, and executes real-time peak detection to display the heart rate in beats per minute.

---

## 2\. Hardware Architecture

The system splits functionality cleanly across two physical printed circuit boards: the baseboard processor unit and the analog daughtercard simulator.

### MiniScope Baseboard

The baseboard is constructed on a dark-blue double-sided PCB hosting the digital processing engine and display unit. Key hardware specifications include:

* **Microcontroller Core**: Microchip ATmega328P-PU (DIP-28 socketed) operating at 16.000 MHz via an external crystal oscillator.  
* **Display Interface**: Monochrome 128x64 pixel OLED display module (SH1106 driver controller over I2C/SPI), providing real-time oscilloscope trace rendering and text telemetry (`BPM`, operating mode).  
* **Power Management**: Microchip MCP1700 5.0V low-dropout (LDO) linear regulator delivering stable, low-noise power to the digital MCU core and analog input stage.  
* **Daughtercard Bus**: Direct pin-header interface routing analog ground reference, and analog input ADC0 from plugged daughtercards.

### Have-a-Heart Mk-F Daughtercard

The Have-a-Heart daughtercard is a red double-sided PCB designed as an active analog cardiac signal generator. Key hardware features include:

* **Signal Generation Topology**: Multi-stage operational amplifier circuit built around an LM324 quad op-amp, synthesizing discrete P, QRS, and T wave components to simulate realistic human heart electrical activity.  
* **Visual Diagnostics**: High-efficiency LED indicators (bright blue pulse LED and red status LED) providing immediate visual feedback synchronized with the generated cardiac impulses.  
* **Power Supply**: Independent 9V battery clip with integrated power toggle switch, maintaining complete electrical isolation for clean signal generation.

### System Specifications Summary

The table below outlines the core hardware parameters across the baseboard and daughtercard modules:

| Parameter | MiniScope Baseboard | Have-a-Heart Mk-F Daughtercard |
| :---- | :---- | :---- |
| **Primary ICs** | ATmega328P-PU, MCP1700-5002E | LM324N Quad Op-Amp |
| **Operating Voltage** | 5.0 V DC (Regulated) | 9.0 V DC (Battery) |
| **Clock Frequency** | 16.000 MHz Crystal | Internal RC/Op-Amp Relaxation |
| **User Interface** | 128x64 OLED Display | Dual LED Pulse Indicators |
| **Board Dimensions** | Baseboard Carrier Standard | Stackable Daughtercard Footprint |
| **Signal Output** | Digital Telemetry & Scope Trace | Synthetic ECG Waveform (0.5–2.0 Vpp) |

---

## 3\. Repository Directory Structure

The repository is organized according to standard PlatformIO embedded project guidelines, with hardware CAD files cleanly separated from firmware source code:

```
MiniScope-HaveAHeart/
├── platformio.ini       <-- PlatformIO build configuration & board environment
├── README.md            <-- System documentation and usage instructions
├── LICENSE-HARDWARE     <-- CERN Open Hardware Licence Version 2 (CERN-OHL-P v2)
├── LICENSE-SOFTWARE     <-- MIT Open Source Software License
├── src/
│   └── main.cpp         <-- Embedded C++ firmware (ADC sampling, OLED driver, BPM calc)
├── include/
│   └── config.h         <-- Pin definitions, sampling rates, and display macros
└── hardware/
    ├── miniscope-base/  <-- KiCad schematic, layout, and Gerber files for MiniScope Mk-F
    └── have-a-heart/    <-- KiCad schematic, layout, and Gerber files for Have-a-Heart Mk-F
```

---

## 4\. PlatformIO Configuration

The firmware is configured for building and flashing via VS Code with the PlatformIO IDE extension or the PlatformIO Command Line Interface. Below is the complete `platformio.ini` configuration file:

```ini
[platformio]
default_envs = miniscope_atmega328

[env:miniscope_atmega328]
platform = atmelavr
board = uno
framework = arduino

; Clock frequency configuration
board_build.f_cpu = 16000000L

; Monitor and upload settings
monitor_speed = 115200
upload_speed = 115200

; Library dependencies for OLED display driving and graphics rendering
lib_deps =
    adafruit/Adafruit GFX Library @ ^1.11.9
    adafruit/Adafruit SSD1306 @ ^2.5.9
    wire

; Build flags for optimized performance
build_flags =
    -O2
    -D CARD_MODE_HEART=1
```

&nbsp;

---

## 5\. Firmware Architecture

The firmware running on the ATmega328P baseboard coordinates three primary tasks within a tight execution loop: high-speed analog signal sampling, real-time waveform buffer rendering, and QRS complex peak detection for heart rate calculation.

### Analog Sampling & Buffer Management

An internal circular ring buffer stores incoming 10-bit analog-to-digital converter (ADC) readings sampled from the Have-a-Heart input pin. Sampling occurs at a fixed frequency to prevent timing jitter, ensuring that the visual sweep rate on the OLED display accurately represents real-time cardiac cycles.

### OLED Waveform Rendering

The display renderer maps raw 10-bit ADC values (0–1023) onto the vertical coordinate space (0–63 pixels) of the OLED panel. As new samples arrive, older trace points are shifted across the horizontal axis (0–127 pixels), creating a smooth, sweeping oscilloscope waveform display.

### Peak Detection & BPM Calculation

A digital threshold-crossing algorithm evaluates incoming signal amplitudes to detect the sharp R-wave peaks characteristic of cardiac QRS complexes:

1. **Threshold Filtering**: High-amplitude voltage spikes exceeding a dynamic baseline trigger a peak event detector.  
2. **Refractory Period Timing**: A refractory lockout period prevents false double-counting caused by elevated T-waves or high-frequency noise harmonics.  
3. **Interval Averaging**: The time difference between successive R-wave detections (R-R interval) is converted into beats per minute (`BPM = 60000 / ms_interval`) and smoothed using a moving average filter.  
4. **Telemetry Display**: The calculated BPM is updated in real time on the bottom status line of the OLED display alongside system status indicators.

---

## 6\. Open Hardware & Software Licensing

To encourage open hardware development while preserving clear intellectual property attribution, this project uses a dual-licensing structure:

* **Hardware License (CERN-OHL-P v2)**: All physical schematics, PCB layout files, Gerber manufacturing packages, and mechanical bill of materials located in `hardware/` are released under the **CERN Open Hardware Licence Version 2 \- Permissive**. You are free to study, modify, manufacture, and distribute the physical hardware provided proper attribution is maintained.  
* **Software License (MIT License)**: All firmware source code, libraries, and build scripts located in `src/`, `include/`, and `platformio.ini` are released under the **MIT License**. You may use, modify, merge, publish, and distribute the code for both personal and commercial applications.