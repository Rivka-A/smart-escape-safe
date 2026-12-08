#include <Arduino.h>
#include <Servo.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>   // install "LiquidCrystal I2C" in the Library Manager
#include "config.h"
#include "hal.h"

static Servo lockServo;
static LiquidCrystal_I2C lcd(LCD_I2C_ADDR, 16, 2);

static const char KEYMAP[4][4] = {
  {'1', '2', '3', 'A'},
  {'4', '5', '6', 'B'},
  {'7', '8', '9', 'C'},
  {'*', '0', '#', 'D'}
};

// Shared with the ISR: must be volatile, and read with interrupts off.
static volatile bool tamperFlag = false;

static void tamperISR() {
  tamperFlag = true;          // keep the ISR as short as possible
}

void hal_init() {
  for (uint8_t r = 0; r < 4; r++) {
    pinMode(ROW_PINS[r], OUTPUT);
    digitalWrite(ROW_PINS[r], HIGH);
    pinMode(COL_PINS[r], INPUT_PULLUP);
  }

  pinMode(PIN_TRIG, OUTPUT);
  pinMode(PIN_ECHO, INPUT);

  // Buzzer on PB4: set the direction bit in DDRB directly
  DDRB |= _BV(PB4);
  PORTB &= ~_BV(PB4);

  pinMode(PIN_TAMPER, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(PIN_TAMPER), tamperISR, FALLING);

  lockServo.attach(PIN_SERVO);
  hal_lock(true);

  lcd.init();
  lcd.backlight();
}

static char scanRaw() {
  char found = 0;
  for (uint8_t r = 0; r < 4 && !found; r++) {
    digitalWrite(ROW_PINS[r], LOW);
    for (uint8_t c = 0; c < 4; c++) {
      if (digitalRead(COL_PINS[c]) == LOW) {
        found = KEYMAP[r][c];
        break;
      }
    }
    digitalWrite(ROW_PINS[r], HIGH);
  }
  return found;
}

char hal_keypad_read() {
  static char lastRaw = 0;
  static unsigned long lastChange = 0;
  char raw = scanRaw();
  if (raw != lastRaw && (millis() - lastChange) >= KEY_DEBOUNCE_MS) {
    lastRaw = raw;
    lastChange = millis();
    return raw;               // 0 on release, a key on press
  }
  return 0;
}

uint8_t hal_pot_percent() {
  int raw = analogRead(PIN_POT);           // 0..1023
  return (uint8_t)((raw * 100L) / 1023);
}

int hal_distance_cm() {
  digitalWrite(PIN_TRIG, LOW);
  delayMicroseconds(2);
  digitalWrite(PIN_TRIG, HIGH);
  delayMicroseconds(10);
  digitalWrite(PIN_TRIG, LOW);

  unsigned long us = pulseIn(PIN_ECHO, HIGH, ECHO_TIMEOUT_US);
  if (us == 0) return -1;                  // no echo
  int cm = (int)(us / 58);
  if (cm < 2 || cm > 400) return -1;       // outside the sensor range
  return cm;
}

void hal_lock(bool locked) {
  lockServo.write(locked ? SERVO_LOCKED_DEG : SERVO_UNLOCKED_DEG);
}

void hal_buzzer(bool on) {
  // Same as digitalWrite(12, ...), but written to the PORTB register bit
  if (on) PORTB |= _BV(PB4);
  else    PORTB &= ~_BV(PB4);
}

void hal_lcd_show(const char *line0, const char *line1) {
  char buf[17];
  snprintf(buf, sizeof(buf), "%-16s", line0);
  lcd.setCursor(0, 0);
  lcd.print(buf);
  snprintf(buf, sizeof(buf), "%-16s", line1);
  lcd.setCursor(0, 1);
  lcd.print(buf);
}

bool hal_tamper_take() {
  bool was;
  noInterrupts();               // read and clear atomically
  was = tamperFlag;
  tamperFlag = false;
  interrupts();
  return was;
}
