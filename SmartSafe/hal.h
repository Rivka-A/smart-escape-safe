#ifndef HAL_H
#define HAL_H

#include <Arduino.h>

void hal_init();

// Keypad: returns a key on a debounced press, 0 when nothing new.
char hal_keypad_read();

// Photoresistor raw ADC value (0..1023).
int hal_light_raw();

// Servo lock
void hal_lock(bool locked);

// Active buzzer
void hal_buzzer(bool on);

// Game LEDs: index 0..3
void hal_led(uint8_t index, bool on);
void hal_leds_all(bool on);

// LCD, two lines of up to 16 characters
void hal_lcd_show(const char *line0, const char *line1);

// Tamper (vibration) event set by the ISR. Returns true once per event.
bool hal_tamper_take();

#endif
