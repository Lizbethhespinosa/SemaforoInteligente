#include <LedControl.h>

// ==========================================
// PINES DE CONTROL
// ==========================================
const int PIN_CAR_GREEN  = 2;
const int PIN_CAR_YELLOW = 3;
const int PIN_CAR_RED    = 4;

const int PIN_PED_RED    = 7;
const int PIN_PED_GREEN  = 8;

const int PIN_TRIG = 5;
const int PIN_ECHO = 6;
const int PIN_BUZZER = 9;

const int PIN_MAX_CS  = 10;
const int PIN_MAX_DIN = 11;
const int PIN_MAX_CLK = 13;

LedControl lc = LedControl(PIN_MAX_DIN, PIN_MAX_CLK, PIN_MAX_CS, 1);

// ==========================================
// DISPLAY 7 SEGMENTOS DIRECTO (5621AS)
// ==========================================
const int SEG_PINS[7] = {A0, A1, A2, A3, A4, A5, 12}; // A, B, C, D, E, F, G
const int PIN_DIG_LEFT  = 0; // D0 -> Decenas
const int PIN_DIG_RIGHT = 1; // D1 -> Unidades

const byte DIGIT_PATTERNS[10][7] = {
  {1, 1, 1, 1, 1, 1, 0}, // 0
  {0, 1, 1, 0, 0, 0, 0}, // 1
  {1, 1, 0, 1, 1, 0, 1}, // 2
  {1, 1, 1, 1, 0, 0, 1}, // 3
  {0, 1, 1, 0, 0, 1, 1}, // 4
  {1, 0, 1, 1, 0, 1, 1}, // 5
  {1, 0, 1, 1, 1, 1, 1}, // 6
  {1, 1, 1, 0, 0, 0, 0}, // 7
  {1, 1, 1, 1, 1, 1, 1}, // 8
  {1, 1, 1, 1, 0, 1, 1}  // 9
};

// Variables volátiles para la interrupción del display
volatile int displayValue = 30;
volatile bool showLeftDigit = true;

// ==========================================
// PARÁMETROS DEL SISTEMA
// ==========================================
const int TIME_GREEN_SEC       = 30;
const int TIME_YELLOW_SEC      = 4;
const int TIME_RED_SEC         = 30;

const float MIN_VALID_DIST_CM  = 4.0;
const float VIOLATION_DIST_CM  = 35.0;
const unsigned long TIMEOUT_US = 15000; // ~2.5 metros máx

enum TrafficState {
  STATE_VEHICLE_GREEN,
  STATE_VEHICLE_YELLOW,
  STATE_VEHICLE_RED
};

TrafficState currentState = STATE_VEHICLE_GREEN;

unsigned long lastSecondTick = 0;
unsigned long lastSonarCheck = 0;
unsigned long lastToneTick   = 0;
unsigned long lastBlinkTick  = 0;
unsigned long alarmEndTime   = 0;

int secondsRemaining = TIME_GREEN_SEC;
int violationCounter = 0;
bool alarmActive     = false;
bool toneToggle      = false;
bool blinkToggle     = false;
bool buzzerSilenced  = true;
float lastDistance   = -1.0;

const byte ICON_THICK_X[8] = {
  0b11000011, 0b11100111, 0b01111110, 0b00111100,
  0b00111100, 0b01111110, 0b11100111, 0b11000011
};

const byte ICON_WALK[8] = {
  0b00011000, 0b00011000, 0b00000000, 0b00111100,
  0b01011010, 0b00011000, 0b00100100, 0b01000010
};

const byte ICON_BLANK[8] = {0, 0, 0, 0, 0, 0, 0, 0};

// ==========================================
// INTERRUPCIÓN POR HARDWARE (TIMER 1 - CADA 2ms)
// ==========================================
ISR(TIMER1_COMPA_vect) {
  int val = displayValue;
  if (val < 0) val = 0;
  if (val > 99) val = 99;

  int tens = val / 10;
  int ones = val % 10;

  // Apagar ambos dígitos antes de cambiar segmentos (evita efecto fantasma)
  digitalWrite(PIN_DIG_LEFT, HIGH);
  digitalWrite(PIN_DIG_RIGHT, HIGH);

  if (showLeftDigit) {
    for (int i = 0; i < 7; i++) digitalWrite(SEG_PINS[i], DIGIT_PATTERNS[tens][i]);
    digitalWrite(PIN_DIG_LEFT, LOW);
  } else {
    for (int i = 0; i < 7; i++) digitalWrite(SEG_PINS[i], DIGIT_PATTERNS[ones][i]);
    digitalWrite(PIN_DIG_RIGHT, LOW);
  }
  showLeftDigit = !showLeftDigit;
}

void setupTimer1Display() {
  noInterrupts();
  TCCR1A = 0;
  TCCR1B = 0;
  TCNT1  = 0;
  // 16MHz / 64 prescaler = 250kHz -> 500 ticks = 2 ms exactos
  OCR1A = 499;
  TCCR1B |= (1 << WGM12);              // Modo CTC
  TCCR1B |= (1 << CS11) | (1 << CS10); // Prescaler 64
  TIMSK1 |= (1 << OCIE1A);             // Habilitar interrupción por comparación
  interrupts();
}

// ==========================================
// SETUP
// ==========================================
void setup() {
  delay(300);

  pinMode(PIN_CAR_GREEN, OUTPUT);
  pinMode(PIN_CAR_YELLOW, OUTPUT);
  pinMode(PIN_CAR_RED, OUTPUT);
  pinMode(PIN_PED_RED, OUTPUT);
  pinMode(PIN_PED_GREEN, OUTPUT);
  pinMode(PIN_BUZZER, OUTPUT);

  pinMode(PIN_TRIG, OUTPUT);
  pinMode(PIN_ECHO, INPUT);
  digitalWrite(PIN_TRIG, LOW);

  for (int i = 0; i < 7; i++) {
    pinMode(SEG_PINS[i], OUTPUT);
    digitalWrite(SEG_PINS[i], LOW);
  }
  pinMode(PIN_DIG_LEFT, OUTPUT);
  pinMode(PIN_DIG_RIGHT, OUTPUT);
  digitalWrite(PIN_DIG_LEFT, HIGH);
  digitalWrite(PIN_DIG_RIGHT, HIGH);

  lc.shutdown(0, false);
  lc.setIntensity(0, 4);
  lc.clearDisplay(0);

  // Arrancar el refresco automático en segundo plano
  setupTimer1Display();

  tone(PIN_BUZZER, 1200, 150);
  buzzerSilenced = false;

  updateTrafficSignals(currentState);
  displayValue = secondsRemaining;
}

// ==========================================
// LOOP PRINCIPAL
// ==========================================
void loop() {
  unsigned long now = millis();

  // 1. Reloj de 1 segundo
  if (now - lastSecondTick >= 1000) {
    lastSecondTick = now;
    handleCountdownStep();
  }

  // 2. Lectura ultrasónica cada 250 ms (ya no afecta al display)
  if (now - lastSonarCheck >= 250) {
    lastSonarCheck = now;
    lastDistance = readSensor();

    bool rawDetect = (lastDistance >= MIN_VALID_DIST_CM && lastDistance <= VIOLATION_DIST_CM);
    if (rawDetect) {
      violationCounter++;
    } else {
      violationCounter = 0;
    }

    if (currentState == STATE_VEHICLE_RED && violationCounter >= 3) {
      triggerAlarm();
    }
  }

  // 3. Gestión de matriz y audio
  handleVisualsAndAudio(now);
}

// ==========================================
// CONTROL DE FASES Y SEMÁFOROS
// ==========================================
void handleCountdownStep() {
  if (secondsRemaining > 0) {
    secondsRemaining--;
  }
  displayValue = secondsRemaining;

  if (secondsRemaining == 0) {
    switch (currentState) {
      case STATE_VEHICLE_GREEN:
        currentState = STATE_VEHICLE_YELLOW;
        secondsRemaining = TIME_YELLOW_SEC;
        break;

      case STATE_VEHICLE_YELLOW:
        currentState = STATE_VEHICLE_RED;
        secondsRemaining = TIME_RED_SEC;
        violationCounter = 0;
        break;

      case STATE_VEHICLE_RED:
        currentState = STATE_VEHICLE_GREEN;
        secondsRemaining = TIME_GREEN_SEC;
        break;
    }
    updateTrafficSignals(currentState);
    displayValue = secondsRemaining;
  }
}

void updateTrafficSignals(TrafficState state) {
  switch (state) {
    case STATE_VEHICLE_GREEN:
      digitalWrite(PIN_CAR_GREEN, HIGH);
      digitalWrite(PIN_CAR_YELLOW, LOW);
      digitalWrite(PIN_CAR_RED, LOW);
      digitalWrite(PIN_PED_RED, HIGH);
      digitalWrite(PIN_PED_GREEN, LOW);
      drawMatrixIcon(ICON_THICK_X);
      break;

    case STATE_VEHICLE_YELLOW:
      digitalWrite(PIN_CAR_GREEN, LOW);
      digitalWrite(PIN_CAR_YELLOW, HIGH);
      digitalWrite(PIN_CAR_RED, LOW);
      digitalWrite(PIN_PED_RED, HIGH);
      digitalWrite(PIN_PED_GREEN, LOW);
      drawMatrixIcon(ICON_THICK_X);
      break;

    case STATE_VEHICLE_RED:
      digitalWrite(PIN_CAR_GREEN, LOW);
      digitalWrite(PIN_CAR_YELLOW, LOW);
      digitalWrite(PIN_CAR_RED, HIGH);
      digitalWrite(PIN_PED_RED, LOW);
      digitalWrite(PIN_PED_GREEN, HIGH);
      if (!alarmActive) {
        drawMatrixIcon(ICON_WALK);
      }
      break;
  }
}

void drawMatrixIcon(const byte icon[8]) {
  for (int row = 0; row < 8; row++) {
    lc.setRow(0, row, icon[row]);
  }
}

float readSensor() {
  if (!alarmActive && !buzzerSilenced) {
    noTone(PIN_BUZZER);
    buzzerSilenced = true;
  }

  digitalWrite(PIN_TRIG, LOW);
  delayMicroseconds(2);
  digitalWrite(PIN_TRIG, HIGH);
  delayMicroseconds(10);
  digitalWrite(PIN_TRIG, LOW);

  long duracion = pulseIn(PIN_ECHO, HIGH, TIMEOUT_US);
  if (duracion == 0) return -1.0;
  return duracion * 0.0343 / 2.0;
}

void triggerAlarm() {
  alarmActive = true;
  alarmEndTime = millis() + 4000;
}

void handleVisualsAndAudio(unsigned long now) {
  if (alarmActive) {
    buzzerSilenced = false;
    if (now < alarmEndTime) {
      if (now - lastToneTick >= 150) {
        lastToneTick = now;
        toneToggle = !toneToggle;
        tone(PIN_BUZZER, toneToggle ? 2200 : 850);
      }

      if (now - lastBlinkTick >= 180) {
        lastBlinkTick = now;
        blinkToggle = !blinkToggle;
        drawMatrixIcon(blinkToggle ? ICON_THICK_X : ICON_BLANK);
      }
    } else {
      alarmActive = false;
      noTone(PIN_BUZZER);
      buzzerSilenced = true;

      if (currentState == STATE_VEHICLE_RED) {
        drawMatrixIcon(ICON_WALK);
      } else {
        drawMatrixIcon(ICON_THICK_X);
      }
    }
  } else if (currentState == STATE_VEHICLE_RED) {
    if (now - lastToneTick >= 450) {
      lastToneTick = now;
      toneToggle = !toneToggle;
      if (toneToggle) {
        tone(PIN_BUZZER, 900, 70);
        buzzerSilenced = false;
      }
    }
  } else if (!buzzerSilenced) {
    noTone(PIN_BUZZER);
    digitalWrite(PIN_BUZZER, LOW);
    buzzerSilenced = true;
  }
}