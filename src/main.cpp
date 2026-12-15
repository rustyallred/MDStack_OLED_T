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
// 1. Enums Must Be Defined BEFORE Declaring Variables
// -----------------------------------------------------------------------------
enum DisplayMode {
  MODE_SCOPE_TB,   
  MODE_SCOPE_GAIN, 
  MODE_ECG,        
  MODE_FREQ_COUNTER
};

enum EcgSubMode {
  ECG_MODE_REAL,  // Real ECG Card: Dynamic DC Baseline tracking + 4x AC Gain
  ECG_MODE_HEART  // Have-a-Heart Card: Direct 0-5V mapping
};

// -----------------------------------------------------------------------------
// 2. Global State Variables (Default to ECG Mode)
// -----------------------------------------------------------------------------
DisplayMode currentMode = MODE_ECG;
EcgSubMode ecgSubMode   = ECG_MODE_HEART; // Change to ECG_MODE_REAL for ECG

// -----------------------------------------------------------------------------
// Scope & ECG Parameters
// -----------------------------------------------------------------------------
const int SCREEN_WIDTH = 128;
volatile byte waveBuffer[SCREEN_WIDTH];
volatile int writeIdx = 0;

volatile int filteredADC   = 512;
volatile int runningDC     = 512; 
volatile int windowMax     = 0;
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
  if (currentMode == MODE_ECG) {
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

    // R-Wave Peak Detection
    int acExcursion = filteredADC - runningDC;
    int rThreshold  = (ecgSubMode == ECG_MODE_REAL) ? 75 : 60; 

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
        int ac = windowMax - runningDC;
        int scaled = 512 + (ac * 4);
        scaled = constrain(scaled, 0, 1023);
        yVal = (uint8_t)map(scaled, 0, 1023, 50, 0);
      } else {
        yVal = (uint8_t)map(windowMax, 0, 1023, 50, 0);
      }

      waveBuffer[writeIdx] = yVal;
      writeIdx = (writeIdx + 1) % SCREEN_WIDTH;
      windowMax = 0; 
    }
  }
}

// -----------------------------------------------------------------------------
// Timer Setup
// -----------------------------------------------------------------------------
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
// Button Control
// -----------------------------------------------------------------------------
void checkButton() {
  if (digitalRead(ENC_SW_PIN) == LOW) {
    if (millis() - lastBtnPress > DEBOUNCE_MS) {
      lastBtnPress = millis();
      ecgSubMode = (ecgSubMode == ECG_MODE_REAL) ? ECG_MODE_HEART : ECG_MODE_REAL;
      Serial.print(F("ECG Submode: "));
      Serial.println((ecgSubMode == ECG_MODE_REAL) ? F("REAL ECG") : F("HEART"));
    }
  }
}

// -----------------------------------------------------------------------------
// Setup & Loop
// -----------------------------------------------------------------------------
void setup() {
  Serial.begin(115200);
  Serial.println(F("\n--- MINISCOPE ECG/HEART BUILD BOOT ---"));

  pinMode(ENC_A_PIN, INPUT_PULLUP);
  pinMode(ENC_B_PIN, INPUT_PULLUP);
  pinMode(ENC_SW_PIN, INPUT_PULLUP);
  lastA = digitalRead(ENC_A_PIN);

  analogReference(DEFAULT);
  ADCSRA |= (1 << ADPS2) | (1 << ADPS1) | (1 << ADPS0); // Prescaler /128

  u8g2.begin();
  setupTimer1_1kHz(); // Start 1 kHz sampling immediately

  Serial.println(F("Boot Complete!"));
}

void loop() {
  checkButton();

  // 1. Encoder Processing
  static int lastDetent = 0;
  int currentDetent = encoderPos / 2;
  int dir = 0;
  if (currentDetent != lastDetent) {
    dir = (currentDetent > lastDetent) ? 1 : -1;
    lastDetent = currentDetent;
  }

  // 2. Continuous ECG/Heart Display Rendering
  if (currentMode == MODE_ECG) {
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
}