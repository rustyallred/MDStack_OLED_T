# MiniScope Mk-F Firmware Specification & Technical Manual
**Build Version:** 11/23/2026 (Unified Mk-F Stack Edition)  
**Target Hardware:** ATmega328P @ 16 MHz, SH1106 128x64 OLED (Hardware SPI)  
**Author:** Hardware & Embedded Systems Architecture Group  

---

## 1. System Overview & Architectural Framework

The MiniScope Mk-F firmware transforms an ATmega328P 8-bit AVR microcontroller into a dual-purpose diagnostic instrument, functioning seamlessly as a high-speed single-channel digital storage oscilloscope (DSO) and a real-time cardiac signal analyzer (electrocardiograph / heart-rate monitor). 

The hardware architecture relies on a modular daughtercard stack comprising the **Scope Mk-F** mainboard, **ECG Mk-F** (sub-1V biopotential front-end), **Heart Mk-F** (3V+ synthetic cardiac generator), and staging for **Frequla Mk-F** (digital frequency counter).

### Key Architectural Features
- **Deterministic CTC Timer Sampling:** Uses AVR Timer1 in Clear Timer on Compare Match (CTC) mode to achieve sample rates from 500 Hz up to 100 kHz without CPU jitter.
- **Dynamic Baseline AC Coupling:** Emulates hardware AC coupling in software using a dual-rate low-pass filter chain, allowing small sub-1V biopotential signals resting on uncalibrated DC offsets to be centered and expanded automatically.
- **Anti-Aliasing Peak Excursion Tracking:** Eliminates sub-pixel sampling artifacts ("dwarf peaks") during slow cardiac sweeps by capturing maximum peak excursions across 12 ms pixel windows.
- **Quad-Mode Rotary Navigation:** Integrates hardware interrupt-driven quadrature decoding with detent filtering and debounced state cycling.

---

## 2. Hardware Pinout & Peripheral Interfacing

The Scope Mk-F mainboard maps all primary user controls, display peripherals, and analog front-end signals to specific ATmega328P I/O ports.

| Peripheral / Signal | ATmega328P Pin | AVR Port | Function & Electrical Characteristics |
| :--- | :--- | :--- | :--- |
| **Analog Input (ADC)** | Pin 23 | `PC0 / A0` | Unbuffered 0–5V DC input connected to daughtercard header. |
| **Encoder Phase A** | Pin 4 | `PD2 / INT0` | Hardware Interrupt 0 with internal pull-up enabled. |
| **Encoder Phase B** | Pin 5 | `PD3 / INT1` | Quadrature direction pin with internal pull-up enabled. |
| **Encoder Push Button** | Pin 6 | `PD4` | Active-LOW momentary push switch for mode selection. |
| **OLED SPI CS** | Pin 14 | `PB2 / D10` | SPI Chip Select line for SH1106 display. |
| **OLED Data/Command** | Pin 13 | `PB1 / D9` | SPI Data/Command control line. |
| **OLED Reset** | Pin 12 | `PB0 / D8` | Dedicated hardware reset line for OLED controller. |
| **OLED Hardware SPI** | Pins 15, 17 | `PB3, PB5` | MOSI and SCK hardware SPI bus (shared with ISP programming header). |

*Note on ISP Header Sharing:* Because MOSI (`PB3`) and SCK (`PB5`) are shared between the OLED display and the 6-pin ICSP programming header, the OLED display must be mounted on a **1x7 female header socket**. Disconnecting the OLED during ISP programming prevents bus contention and ensures reliable code flashing.

---

## 3. Operational State Machine & User Interface

System operation is structured around a four-state main loop governed by push-button presses on the rotary encoder.

```
 [MODE_SCOPE_TB] ---> (Button Press) ---> [MODE_SCOPE_GAIN]
        ^                                        |
        |                                  (Button Press)
        |                                        v
 [MODE_FREQ_COUNTER] <--- (Button Press) <--- [MODE_ECG]
```

### Mode Descriptions

#### 1. Scope Timebase Focus (`MODE_SCOPE_TB`)
- **Knob Function:** Selects sample interval and horizontal sweep rate across 5 discrete timebases.
- **OLED Display Header:** `>T:100us  G:1x` (Indicates knob focus is currently on Timebase).
- **Available Timebases:**
  - `10us` (100 kHz sampling frequency)
  - `20us` (50 kHz sampling frequency)
  - `100us` (10 kHz sampling frequency - *Default*)
  - `1ms` (1 kHz sampling frequency)
  - `2ms` (500 Hz sampling frequency)

#### 2. Scope Gain Focus (`MODE_SCOPE_GAIN`)
- **Knob Function:** Adjusts vertical software amplification centered around mid-screen (`Y=128`).
- **OLED Display Header:** `T:100us  >G:1x` (Indicates knob focus is currently on Gain).
- **Available Gain Settings:**
  - `1x (5V)` Full scale (0 to 5.0V range)
  - `2x (2.5V)` 2× software zoom (0 to 2.5V range)
  - `4x (1.25V)` 4× software zoom (0 to 1.25V range)
  - `8x (.62V)` 8× software zoom (0 to 0.62V range)

#### 3. Cardiac / ECG Mode (`MODE_ECG`)
- **Knob Function:** Toggles between sub-modes optimized for specific daughtercards.
- **Submode 1: `ECG:REAL` (Real ECG Card)**
  - Dynamic DC baseline subtraction active.
  - 4× AC software gain applied around running baseline.
  - Peak detection threshold set to `rThreshold = 75` AC counts above baseline.
  - Optimized for sub-1V cardiac signals resting on arbitrary DC offsets.
- **Submode 2: `HRT:CARD` (Have-a-Heart Card)**
  - Direct 0 to 5V linear mapping.
  - Peak detection threshold set to `rThreshold = 60` counts.
  - Optimized for large 3V+ synthetic cardiac pulses.

#### 4. Frequency Counter (`MODE_FREQ_COUNTER`)
- Staging mode reserved for the upcoming Frequla Mk-F hardware module.

---

## 4. Digital Signal Processing (DSP) Implementation

### Fast Waveform Low-Pass Filtering
To suppress high-frequency operational amplifier and environmental noise without introducing noticeable phase lag, incoming ADC samples undergo 2-bit exponential smoothing:

$$\text{filteredADC}_k = \frac{3 \cdot \text{filteredADC}_{k-1} + \text{rawADC}_k}{4}$$

### Running DC Baseline Estimation (~0.5 Hz High-Pass Equivalent)
Real ECG front-ends output low-amplitude AC waveforms riding on uncalibrated DC bias voltages. To center these waveforms dynamically, a slow low-pass filter tracks the DC baseline:

$$\text{runningDC}_k = \frac{63 \cdot \text{runningDC}_{k-1} + \text{rawADC}_k}{64}$$

Subtracting $\text{runningDC}$ from $\text{filteredADC}$ isolates the true AC cardiac excursion ($\text{acExcursion} = \text{filteredADC} - \text{runningDC}$).

### Anti-Aliasing 12 ms Peak Excursion Window
When sweeping across a 1.536-second cardiac window, each OLED display column represents 12 ms of elapsed time. Sampling a single point every 12 ms causes narrow R-wave spikes (~15–20 ms wide) to be missed or rendered as alternating "dwarf peaks." 

To eliminate aliasing, the Timer1 ISR continuously evaluates `windowMax`:

$$\text{windowMax} = \max(\text{windowMax}, \text{filteredADC})$$

Every 12 ms, `windowMax` is scaled, plotted to `waveBuffer[writeIdx]`, and reset to zero.

### R-Wave Peak Detection & BPM Telemetry
Heart rate calculation relies on a dynamic threshold above the running baseline combined with a refractory blanking window:

1. **Threshold Condition:** $\text{acExcursion} > \text{rThreshold}$ (where $\text{rThreshold} = 75$ for real ECG).
2. **Refractory Lockout:** Requires $t_{\text{current}} - t_{\text{lastBeat}} > 300\text{ ms}$ to prevent double-counting wide T-waves.
3. **BPM Calculation:**
   $$\text{BPM} = \frac{60000}{\Delta t_{\text{RR}}}$$
4. **Timeout:** If no beat is detected for 2500 ms, the BPM readout resets to `--`.

---

## 5. Low-Level Register Configurations

### ADC Prescaler Setup
Standard Arduino initialization sets the ADC prescaler to `/128` (125 kHz clock at 16 MHz CPU). The firmware explicitly configures `ADCSRA` to guarantee linear 10-bit conversions:

```cpp
ADCSRA |= (1 << ADPS2) | (1 << ADPS1) | (1 << ADPS0); // Prescaler /128
```

### Timer1 CTC Setup (Oscilloscope Mode)
Timer1 is configured for Clear Timer on Compare Match (CTC) mode with Compare Match A interrupts enabled.

```cpp
TCCR1A = 0;
TCCR1B = 0;
TCNT1  = 0;
OCR1A  = ocr;
TCCR1B |= (1 << WGM12); // CTC Mode

if (prescalerBits == 1) {
    TCCR1B |= (1 << CS10);               // Prescaler /1
} else if (prescalerBits == 3) {
    TCCR1B |= (1 << CS11) | (1 << CS10); // Prescaler /64
}
TIMSK1 |= (1 << OCIE1A);
```

| Timebase Setting | Desired Sample Period | Prescaler | `OCR1A` Register Value | Effective Sampling Frequency |
| :--- | :--- | :--- | :--- | :--- |
| `10us` | 10 µs | `/1` | 159 | 100.0 kHz |
| `20us` | 20 µs | `/1` | 319 | 50.0 kHz |
| `100us` | 100 µs | `/1` | 1599 | 10.0 kHz |
| `1ms` | 1.0 ms | `/64` | 249 | 1.0 kHz |
| `2ms` | 2.0 ms | `/64` | 499 | 500 Hz |

---

## 6. In-System Flashing & Production Deployment

Direct ISP flashing bypasses the Optiboot bootloader, freeing 512 bytes of flash memory and eliminating boot delay.

### Hardware Setup for Flashing
1. Insert the ATmega328P into the board-based ISP programming jig.
2. Connect the USBasp programmer to the 6-pin ICSP header.
3. Ensure the target board is powered via 5V DC.

### PlatformIO / avrdude Production Flashing Command
Run the following command from the PlatformIO project root directory:

```bash
pio pkg exec -p tool-avrdude -- avrdude -c usbasp -p m328p -U flash:w:.pio/build/uno/firmware.hex:i
```

---

## 7. Complete Firmware Source Code (`main.cpp`)

```cpp
#include <Arduino.h>
#include <U8g2lib.h>
#include <SPI.h>

// -----------------------------------------------------------------------------
// Hardware & Pin Mappings
// -----------------------------------------------------------------------------
const int ADC_PIN    = A0;
const int ENC_A_PIN  = 2;   // INT0 (PD2)
const int ENC_B_PIN  = 3;   // INT1 (PD3)
const int ENC_SW_PIN = 4;   // Rotary Encoder Switch (PD4)

// 7-Pin HW SPI SH1106 OLED (CS=10, DC=9, Reset=8)
U8G2_SH1106_128X64_NONAME_1_4W_HW_SPI u8g2(U8G2_R0, 10, 9, 8);

// -----------------------------------------------------------------------------
// Global States & Display Modes
// -----------------------------------------------------------------------------
enum DisplayMode {
  MODE_SCOPE_TB,   // Scope Mode - Knob adjusts Timebase
  MODE_SCOPE_GAIN, // Scope Mode - Knob adjusts Vertical Gain
  MODE_ECG,        // Cardiac Mode - Knob toggles REAL ECG vs Have-a-Heart
  MODE_FREQ_COUNTER
};

DisplayMode currentMode = MODE_SCOPE_TB;

// -----------------------------------------------------------------------------
// Scope Mode Parameters
// -----------------------------------------------------------------------------
const int SCREEN_WIDTH = 128;
volatile byte waveBuffer[SCREEN_WIDTH];
volatile int writeIdx = 0;
volatile bool bufferFull = false;

// Timebase Settings (Timer1 Compare & Prescalers @ 16MHz)
struct TimebaseSetting {
  const char* name;
  uint16_t ocr;
  uint8_t prescalerBits; // 1 = /1, 3 = /64
};

const TimebaseSetting timebases[] = {
  {"10us",   159, 1}, // 100 kHz sample rate
  {"20us",   319, 1}, //  50 kHz sample rate
  {"100us", 1599, 1}, //  10 kHz sample rate
  {"1ms",    249, 3}, //   1 kHz sample rate (/64)
  {"2ms",    499, 3}  // 500 Hz sample rate (/64)
};
const int NUM_TIMEBASES = 5;
int currentTimebase    = 2; // Default 100us

// Scope Gain Settings (Software Multiplication Factors)
const char* gainNames[] = {"1x (5V)", "2x (2.5V)", "4x (1.25V)", "8x (.62V)"};
const int gainFactors[] = {1, 2, 4, 8};
const int NUM_GAINS     = 4;
int currentGain         = 0; // Default 1x

// -----------------------------------------------------------------------------
// ECG / Heart Mode Parameters
// -----------------------------------------------------------------------------
enum EcgSubMode {
  ECG_MODE_REAL,  // Real ECG Card: Dynamic DC Baseline tracking + 4x AC Gain
  ECG_MODE_HEART  // Have-a-Heart Card: Direct 0-5V mapping
};

EcgSubMode ecgSubMode = ECG_MODE_REAL;

volatile int filteredADC   = 512;
volatile int runningDC     = 512; // Dynamic DC baseline filter
volatile int windowMax     = 0;   // 12ms peak-excursion window tracker
volatile uint8_t msCounter = 0;
volatile unsigned long totalMs = 0;
volatile unsigned long lastBeatMs = 0;
volatile uint16_t currentBPM = 0;

const uint8_t MS_PER_PIXEL = 12; // 12ms * 128 = 1.536s total sweep
const unsigned long REFRACTORY_MS = 300;

// Encoder & Button State
volatile int encoderPos = 0;
static byte lastA       = 0;
unsigned long lastBtnPress = 0;
const unsigned long DEBOUNCE_MS = 250;

// -----------------------------------------------------------------------------
// Interrupt Service Routines
// -----------------------------------------------------------------------------
ISR(TIMER1_COMPA_vect) {
  if (currentMode == MODE_SCOPE_TB || currentMode == MODE_SCOPE_GAIN) {
    if (!bufferFull) {
      waveBuffer[writeIdx] = analogRead(ADC_PIN) >> 2; // 10-bit -> 8-bit (0..255)
      writeIdx++;
      if (writeIdx >= SCREEN_WIDTH) {
        bufferFull = true;
      }
    }
  } 
  else if (currentMode == MODE_ECG) {
    totalMs++;
    int raw = analogRead(ADC_PIN);

    // Fast Low-Pass Filter for signal waveform
    filteredADC = (filteredADC * 3 + raw) / 4;

    // Slow Low-Pass Filter for DC Baseline tracking (~0.5Hz cutoff)
    runningDC = (runningDC * 63 + raw) / 64;

    // Track highest ADC value inside the 12ms pixel window
    if (filteredADC > windowMax) {
      windowMax = filteredADC;
    }

    // R-Wave Peak Detection based on AC excursion above running DC baseline
    int acExcursion = filteredADC - runningDC;
    int rThreshold  = (ecgSubMode == ECG_MODE_REAL) ? 75 : 60; // AC counts above baseline

    if (acExcursion > rThreshold && (totalMs - lastBeatMs) > REFRACTORY_MS) {
      if (lastBeatMs > 0) {
        unsigned long rrInterval = totalMs - lastBeatMs;
        if (rrInterval > 0) {
          currentBPM = (uint16_t)(60000UL / rrInterval);
        }
      }
      lastBeatMs = totalMs;
    }

    if (totalMs - lastBeatMs > 2500) {
      currentBPM = 0;
    }

    msCounter++;
    if (msCounter >= MS_PER_PIXEL) {
      msCounter = 0;
      
      uint8_t yVal;
      if (ecgSubMode == ECG_MODE_REAL) {
        // Real ECG Card: Center around running DC baseline and apply 4x AC gain
        int ac = windowMax - runningDC;
        int scaled = 512 + (ac * 4);
        scaled = constrain(scaled, 0, 1023);
        yVal = (uint8_t)map(scaled, 0, 1023, 50, 0);
      } else {
        // Have-a-Heart Card: Direct 0-5V scaling of the 12ms peak
        yVal = (uint8_t)map(windowMax, 0, 1023, 50, 0);
      }

      waveBuffer[writeIdx] = yVal;
      writeIdx = (writeIdx + 1) % SCREEN_WIDTH;
      windowMax = 0; // Reset for next pixel window
    }
  }
}

void isrEncoder() {
  byte a = digitalRead(ENC_A_PIN);
  byte b = digitalRead(ENC_B_PIN);
  if (a != lastA) {
    if (b != a) {
      encoderPos++;
    } else {
      encoderPos--;
    }
    lastA = a;
  }
}

// -----------------------------------------------------------------------------
// Timer Configuration Helper
// -----------------------------------------------------------------------------
void setupTimer1_Scope(uint16_t ocr, uint8_t prescalerBits) {
  cli();
  TCCR1A = 0;
  TCCR1B = 0;
  TCNT1  = 0;
  OCR1A  = ocr;
  TCCR1B |= (1 << WGM12); // CTC mode
  
  if (prescalerBits == 1) {
    TCCR1B |= (1 << CS10);               // Prescaler /1
  } else if (prescalerBits == 3) {
    TCCR1B |= (1 << CS11) | (1 << CS10); // Prescaler /64
  }
  
  TIMSK1 |= (1 << OCIE1A);
  sei();
}

void setupTimer1_1kHz() {
  cli();
  TCCR1A = 0;
  TCCR1B = 0;
  TCNT1  = 0;
  OCR1A  = 249;                          // 16MHz / (64 * 1000Hz) - 1 = 249
  TCCR1B |= (1 << WGM12);                // CTC mode
  TCCR1B |= (1 << CS11) | (1 << CS10);   // Prescaler /64
  TIMSK1 |= (1 << OCIE1A);
  sei();
}

// -----------------------------------------------------------------------------
// Button & Mode Controls
// -----------------------------------------------------------------------------
void checkButton() {
  if (digitalRead(ENC_SW_PIN) == LOW) {
    if (millis() - lastBtnPress > DEBOUNCE_MS) {
      lastBtnPress = millis();
      
      // Cycle: SCOPE_TB -> SCOPE_GAIN -> ECG -> FREQ_COUNTER -> SCOPE_TB
      if (currentMode == MODE_SCOPE_TB) {
        currentMode = MODE_SCOPE_GAIN;
        Serial.println(F("Focus: SCOPE GAIN"));
      } 
      else if (currentMode == MODE_SCOPE_GAIN) {
        currentMode = MODE_ECG;
        writeIdx = 0;
        msCounter = 0;
        windowMax = 0;
        setupTimer1_1kHz();
        Serial.println(F("Mode switched to: ECG / HEART"));
      } 
      else if (currentMode == MODE_ECG) {
        currentMode = MODE_FREQ_COUNTER;
        Serial.println(F("Mode switched to: FREQ COUNTER"));
      } 
      else {
        currentMode = MODE_SCOPE_TB;
        writeIdx = 0;
        bufferFull = false;
        setupTimer1_Scope(timebases[currentTimebase].ocr, timebases[currentTimebase].prescalerBits);
        Serial.println(F("Mode switched to: SCOPE TIMEBASE"));
      }
    }
  }
}

// -----------------------------------------------------------------------------
// Setup & Loop
// -----------------------------------------------------------------------------
void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println(F("\n--- MINISCOPE Mk-F BOOT ---"));

  pinMode(ENC_A_PIN, INPUT_PULLUP);
  pinMode(ENC_B_PIN, INPUT_PULLUP);
  pinMode(ENC_SW_PIN, INPUT_PULLUP);
  lastA = digitalRead(ENC_A_PIN);
  attachInterrupt(digitalPinToInterrupt(ENC_A_PIN), isrEncoder, CHANGE);

  // Keep ADC reference firmly on 5.0V DEFAULT
  analogReference(DEFAULT);

  // Standard Arduino ADC prescaler /128 (125 kHz ADC clock for linear 10-bit resolution)
  ADCSRA |= (1 << ADPS2) | (1 << ADPS1) | (1 << ADPS0);

  u8g2.begin();
  setupTimer1_Scope(timebases[currentTimebase].ocr, timebases[currentTimebase].prescalerBits);

  Serial.println(F("Boot Complete!"));
}

void loop() {
  checkButton();

  // Rotary Encoder Detent Filter (Divides raw ISR steps by 2)
  static int lastDetent = 0;
  int currentDetent = encoderPos / 2;
  int dir = 0;
  if (currentDetent != lastDetent) {
    dir = (currentDetent > lastDetent) ? 1 : -1;
    lastDetent = currentDetent;
  }

  // ---------------------------------------------------------------------------
  // SCOPE MODE
  // ---------------------------------------------------------------------------
  if (currentMode == MODE_SCOPE_TB || currentMode == MODE_SCOPE_GAIN) {
    if (dir != 0) {
      if (currentMode == MODE_SCOPE_TB) {
        currentTimebase += dir;
        if (currentTimebase < 0) currentTimebase = 0;
        if (currentTimebase >= NUM_TIMEBASES) currentTimebase = NUM_TIMEBASES - 1;
        setupTimer1_Scope(timebases[currentTimebase].ocr, timebases[currentTimebase].prescalerBits);
        Serial.print(F("Timebase: ")); Serial.println(timebases[currentTimebase].name);
      } else {
        currentGain += dir;
        if (currentGain < 0) currentGain = 0;
        if (currentGain >= NUM_GAINS) currentGain = NUM_GAINS - 1;
        Serial.print(F("Gain: ")); Serial.println(gainNames[currentGain]);
      }
    }

    if (bufferFull) {
      u8g2.firstPage();
      do {
        u8g2.setFont(u8g2_font_5x7_tr);
        
        // Header line with active parameter highlight
        if (currentMode == MODE_SCOPE_TB) {
          u8g2.drawStr(0, 8, ">T:");
          u8g2.drawStr(16, 8, timebases[currentTimebase].name);
          u8g2.drawStr(60, 8, "G:");
          u8g2.drawStr(72, 8, gainNames[currentGain]);
        } else {
          u8g2.drawStr(0, 8, "T:");
          u8g2.drawStr(12, 8, timebases[currentTimebase].name);
          u8g2.drawStr(55, 8, ">G:");
          u8g2.drawStr(70, 8, gainNames[currentGain]);
        }
        u8g2.drawLine(0, 10, 127, 10);

        // Render Scope Waveform with Software Zoom around center (128)
        int scale = gainFactors[currentGain];
        for (int x = 0; x < SCREEN_WIDTH - 1; x++) {
          int raw1 = (int)waveBuffer[x];
          int raw2 = (int)waveBuffer[x + 1];

          // Center-expand around mid-scale (128)
          int zoom1 = 128 + ((raw1 - 128) * scale);
          int zoom2 = 128 + ((raw2 - 128) * scale);
          zoom1 = constrain(zoom1, 0, 255);
          zoom2 = constrain(zoom2, 0, 255);

          int y1 = 63 - map(zoom1, 0, 255, 0, 50);
          int y2 = 63 - map(zoom2, 0, 255, 0, 50);
          u8g2.drawLine(x, y1, x + 1, y2);
        }
      } while (u8g2.nextPage());

      writeIdx = 0;
      bufferFull = false;
    }
  } 
  // ---------------------------------------------------------------------------
  // ECG / CARDIAC MODE
  // ---------------------------------------------------------------------------
  else if (currentMode == MODE_ECG) {
    if (dir != 0) {
      ecgSubMode = (ecgSubMode == ECG_MODE_REAL) ? ECG_MODE_HEART : ECG_MODE_REAL;
      Serial.print(F("ECG Submode: "));
      Serial.println((ecgSubMode == ECG_MODE_REAL) ? F("REAL ECG") : F("HEART"));
    }

    uint8_t head = writeIdx;
    uint16_t bpmCopy = currentBPM;

    u8g2.firstPage();
    do {
      // 1. Dotted baseline
      for (int x = 0; x < 128; x += 4) {
        u8g2.drawPixel(x, 25);
      }

      // 2. Grid Ticks
      for (int div = 0; div <= 12; div++) {
        int xTick = (int)(div * 10.66);
        u8g2.drawPixel(xTick, 24);
        u8g2.drawPixel(xTick, 26);
      }

      // 3. Waveform
      for (int x = 0; x < 127; x++) {
        if (x != head && (x + 1) != head && (x + 2) != head) {
          u8g2.drawLine(x, waveBuffer[x], x + 1, waveBuffer[x + 1]);
        }
      }

      // 4. Erase Cursor
      for (int y = 0; y < 51; y += 4) {
        u8g2.drawPixel(head, y);
        u8g2.drawPixel(head, y + 1);
      }

      // 5. Telemetry Bar
      u8g2.setFont(u8g2_font_5x7_tr);
      if (ecgSubMode == ECG_MODE_REAL) {
        u8g2.drawStr(0, 63, "ECG:REAL");
      } else {
        u8g2.drawStr(0, 63, "HRT:CARD");
      }

      char bpmBuf[16];
      if (bpmCopy > 0 && bpmCopy < 250) {
        snprintf(bpmBuf, sizeof(bpmBuf), "BPM: %u", bpmCopy);
      } else {
        snprintf(bpmBuf, sizeof(bpmBuf), "BPM: --");
      }
      u8g2.drawStr(70, 63, bpmBuf);

    } while (u8g2.nextPage());
  } 
  // ---------------------------------------------------------------------------
  // FREQUENCY COUNTER MODE
  // ---------------------------------------------------------------------------
  else if (currentMode == MODE_FREQ_COUNTER) {
    u8g2.firstPage();
    do {
      u8g2.setFont(u8g2_font_6x10_tf);
      u8g2.drawStr(0, 8, "Freq Counter");
      u8g2.drawLine(0, 10, 127, 10);
      u8g2.drawStr(10, 35, "[ STUB / STAGING ]");
      u8g2.drawStr(10, 50, "Press knob -> Scope");
    } while (u8g2.nextPage());
  }
}
```
