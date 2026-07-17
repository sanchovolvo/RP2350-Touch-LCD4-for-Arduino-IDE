/**
 * RP2350_Touch_LCD4.h — Sammel-Include der Bibliothek
 *
 * Arduino-Bibliothek fuer das Waveshare RP2350-Touch-LCD-4
 * (480x480, ST7701S + GT911). Enthaelt Display-/Touch-Treiber,
 * das Mehrseiten-App-Geruest (Ui::...) sowie IMU- und RTC-Treiber.
 *
 * Board-Einstellungen: Generic RP2350, Chip Variant RP2350B(!),
 * Flash 16 MB, CPU 240 MHz. Siehe README.
 */
#ifndef __RP2350_TOUCH_LCD4_H__
#define __RP2350_TOUCH_LCD4_H__

#include "board_pins.h"
#include "ui.h"           // App-Geruest + Display + Touch
#include "bsp_pcf85063.h" // RTC
#include "bsp_qmi8658.h"  // IMU

#endif
