#ifndef HAL_H
#define HAL_H

#include <Arduino.h>

void hal_init();

// Keypad: returns a key on a debounced press, 0 when nothing new.
char hal_keypad_read();

// Potentiometer as 0..100 percent (ADC).
uint8_t hal_pot_percent();

// Ultrasonic distance in cm, or -1 if the reading is invalid.
int hal_distance_cm();

// Servo lock
void hal_lock(bool locked);

// Active buzzer
void hal_buzzer(bool on);

// LCD, two lines of up to 16 characters
void hal_lcd_show(const char *line0, const char *line1);

// Tamper (vibration) event set by the ISR. Returns true once per event.
bool hal_tamper_take();

#endif
