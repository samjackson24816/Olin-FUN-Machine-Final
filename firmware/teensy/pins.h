#pragma once
#include <Arduino.h>

// Pin numbers and firmware settings. This is the only text file with pin numbers.
// The index into each array is the device ID on the wire
// add new devices at the end, so existing IDs do not change.

// INPUTS

// BTN IDs 0..7. Each switch connects its pin to GND when pressed.
const uint8_t BTN_PINS[] = { 3, 2, 4, 5, 12, 17, 18, 19 };
const uint8_t NUM_BTNS   = sizeof(BTN_PINS) / sizeof(BTN_PINS[0]);

// HALL IDs 0..1: 0 = Lever 1 (big right lever, punch), 1 = Lever 2 (falls off, held by the magnet).
// LOW while the lever is in place.
const uint8_t HALL_PINS[] = { 20, 21 };
const uint8_t NUM_HALLS   = sizeof(HALL_PINS) / sizeof(HALL_PINS[0]);

// 4x4 keypad. Rows are read and columns are driven.
const uint8_t KEY_ROW_PINS[] = { 26, 27, 28, 29 };
const uint8_t KEY_COL_PINS[] = { 30, 31, 32, 35 };
const uint8_t NUM_KEY_ROWS   = sizeof(KEY_ROW_PINS) / sizeof(KEY_ROW_PINS[0]);
const uint8_t NUM_KEY_COLS   = sizeof(KEY_COL_PINS) / sizeof(KEY_COL_PINS[0]);
const char KEY_CHARS[NUM_KEY_ROWS][NUM_KEY_COLS + 1] = { "123a", "456b", "789c", "0fed" };

const uint8_t SLIDER_PINS[] = { A0, A1, A2 };
const uint8_t NUM_SLIDERS   = sizeof(SLIDER_PINS) / sizeof(SLIDER_PINS[0]);

const uint16_t DEBOUNCE_MS        = 20;
const int      SLIDER_DEADBAND    = 8;   // out of 0..1023
const uint16_t SLIDER_INTERVAL_MS = 20;

// OUTPUTS

const uint8_t DOLLAR_IN1 = 6;   // DRV8871
const uint8_t DOLLAR_IN2 = 7;
// Actuators: positive speed = forward, approx 6 secs full stroke, soft stops at both ends.
const uint8_t PUNCH_RPWM = 8;   // BTS7960 #1
const uint8_t PUNCH_LPWM = 9;
const uint8_t HAND_RPWM  = 10;  // BTS7960 #2
const uint8_t HAND_LPWM  = 11;

// LAMP IDs 0..1
const uint8_t LAMP_PINS[] = { 22, 23 };
const uint8_t NUM_LAMPS   = sizeof(LAMP_PINS) / sizeof(LAMP_PINS[0]);

const uint8_t MAGNET_PIN   = 24;  // MOSFET gate, Lever 2 magnet
const uint8_t SOLENOID_PIN = 25;  // MOSFET gate, marble release

// Magnet power. While on, it runs at full power ("grab"):
// Running magnet at max power gets it very hot over time, so we boost its power when grabbing
// Otherwise it holds at the MAGNET <level>, so the coil stays cool. Heat goes with level squared

const uint8_t  MAGNET_BOOT_LEVEL    = 102;    // hold level at boot (40%)
const uint16_t MAGNET_GRAB_MS       = 1000;
const uint16_t MAGNET_PULL_GRACE_MS = 3000;
const uint32_t MAGNET_ABSENT_MAX_MS = 60000;
const uint8_t  MAGNET_HALL_ID       = 1;

// 20 kHz is above hearing, so the coil does not whine (it wined loudly at 1 kHz)
const uint32_t MAGNET_PWM_HZ        = 20000;

// WS2812B strip. (The button NeoPixels are driven by the Pi, not the Teensy)
const uint8_t  STRIP_PIN        = 33;
const uint16_t STRIP_LEN        = 212;
const uint8_t  STRIP_BRIGHTNESS = 255;
const uint8_t  CHASE_GROUP      = 8;    // LEDs on, then the same number off
const uint16_t CHASE_STEP_MS    = 100;  // default

// SAFETY: the longest a timed run can last.
const uint32_t MAX_RUN_MS      = 10000;  // motor and actuators
const uint32_t MAX_SOLENOID_MS = 500;
