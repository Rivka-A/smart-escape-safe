#ifndef CONFIG_H
#define CONFIG_H

#include <Arduino.h>

// ---------- Pin map (Arduino Uno compatible) ----------
// 4x4 keypad: one row at a time is driven LOW (the others float),
// columns are read with pull-ups.
static const uint8_t ROW_PINS[4] = {3, 4, 5, 6};
static const uint8_t COL_PINS[4] = {7, 8, 9, 10};

// Four colored game buttons, wired in parallel with keypad column 4:
// each button connects one row pin to pin 10, so it reads as key A..D.
//   red = row 1 (pin 3) -> 'A'     green  = row 2 (pin 4) -> 'B'
//   blue = row 3 (pin 5) -> 'C'    yellow = row 4 (pin 6) -> 'D'
#define GAME_KEY_FIRST  'A'

// Four game LEDs. Index 0..3 matches game buttons red, green, blue, yellow.
static const uint8_t LED_PINS[4] = {A1, A2, A3, 13};

#define PIN_SERVO      11
#define PIN_BUZZER     12   // = PB4, driven with direct register writes (see hal.cpp)
#define PIN_TAMPER     2    // INT0, vibration switch
#define PIN_LIGHT      A0   // photoresistor in a voltage divider
// LCD I2C uses A4 (SDA) and A5 (SCL)

// ---------- Lock mechanism ----------
#define SERVO_LOCKED_DEG    0
#define SERVO_UNLOCKED_DEG  90

// ---------- Stage 1: code ----------
#define CODE_LENGTH   4
#define SECRET_CODE   "5678"      // digits 1, 2, 3, 4 are avoided
#define MAX_FAILS     3           // wrong attempts in any stage before lockout

// ---------- Stage 2: PC authentication (challenge / response over UART) ----------
// Response = challenge * 34. Enter the result in Serial Monitor.
#define AUTH_TIMEOUT_MS  65000UL
#define FAULT_MS         5000UL

// ---------- Stage 3: memory game ----------
#define GAME_ROUNDS      4        // rounds to win
#define SEQ_LEN          5        // LEDs shown per round (GAME_ROUNDS + 1)
#define SHOW_ON_MS       500UL
#define SHOW_GAP_MS      300UL
#define INPUT_TIMEOUT_MS 6000UL   // max time between key presses
#define LED_FEEDBACK_MS  150UL
#define NOTICE_MS        2000UL

// ---------- Lid sensor (photoresistor) ----------
// Print raw values with the LIGHT command and pick a threshold for your room.
#define LID_OPEN_THRESHOLD  600
#define LID_HYSTERESIS      50

// ---------- Timing ----------
#define SAMPLE_PERIOD_MS   50UL
#define LCD_PERIOD_MS      250UL
#define KEY_DEBOUNCE_MS    30UL
#define LOCKOUT_MS         10000UL
#define OPEN_MS            5000UL

// ---------- LCD / UART ----------
#define LCD_I2C_ADDR   0x27       // try 0x3F if the screen stays blank
#define UART_BAUD      9600
#define UART_BUF_LEN   16

#endif
