#ifndef CONFIG_H
#define CONFIG_H

// ---------- Pin map (Arduino Uno compatible) ----------
// 4x4 keypad: rows driven LOW one at a time, columns read with pull-ups
static const uint8_t ROW_PINS[4] = {3, 4, 5, 6};
static const uint8_t COL_PINS[4] = {7, 8, 9, 10};

#define PIN_SERVO      11
#define PIN_BUZZER     12   // = PB4, driven with direct register writes (see hal.cpp)
#define PIN_TAMPER     2    // INT0, vibration switch
#define PIN_POT        A1
#define PIN_TRIG       A2
#define PIN_ECHO       A3
// LCD I2C uses A4 (SDA) and A5 (SCL)

// ---------- Lock mechanism ----------
#define SERVO_LOCKED_DEG    0
#define SERVO_UNLOCKED_DEG  90

// ---------- Stage 1: code ----------
#define CODE_LENGTH   4
#define SECRET_CODE   "1234"      // change before the demo
#define MAX_FAILS     3

// ---------- Stage 2: dial ----------
#define POT_TARGET_PCT   70
#define POT_TOLERANCE    5
#define POT_HOLD_MS      3000UL

// ---------- Stage 3: hand distance ----------
#define DIST_MIN_CM      10
#define DIST_MAX_CM      15
#define DIST_HOLD_MS     2000UL
#define FAULT_BAD_MS     1000UL   // invalid readings for this long -> FAULT
#define FAULT_GOOD_COUNT 3        // consecutive valid readings to recover

// ---------- Timing ----------
#define SAMPLE_PERIOD_MS   50UL
#define LCD_PERIOD_MS      250UL
#define KEY_DEBOUNCE_MS    30UL
#define LOCKOUT_MS         10000UL
#define OPEN_MS            5000UL
#define ECHO_TIMEOUT_US    25000UL

// ---------- LCD / UART ----------
#define LCD_I2C_ADDR   0x27       // try 0x3F if the screen stays blank
#define UART_BAUD      9600
#define UART_BUF_LEN   16

#endif
