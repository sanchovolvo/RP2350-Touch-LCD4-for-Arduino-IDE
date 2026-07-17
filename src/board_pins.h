/**
 * board_pins.h — Zentrale Pinbelegung Waveshare RP2350-Touch-LCD-4
 *
 * Quelle: offizielles Waveshare-Demo (libraries/bsp) — verifizierte Belegung.
 * Alle hardwareabhängigen Definitionen des Gerüsts liegen in dieser Datei.
 */
#ifndef __BOARD_PINS_H__
#define __BOARD_PINS_H__

// Version der Bibliothek (muss zu library.properties passen)
#define RP2350_TL4_VERSION "1.0.1"
// Kompatibilitaets-Alias (alte Sketche)
#define SKETCH_VERSION RP2350_TL4_VERSION

// ---------------- Display (ST7701S, 16-Bit-RGB565-Parallelbus) ----------------
#define LCD_WIDTH        480
#define LCD_HEIGHT       480

#define LCD_DE_PIN       20   // Data Enable
#define LCD_VSYNC_PIN    21
#define LCD_HSYNC_PIN    22
#define LCD_PCLK_PIN     23   // Pixeltakt
#define LCD_DATA0_PIN    24   // 16 aufeinanderfolgende Pins GP24..GP39, Blau = LSB

// 3-Draht-SPI (9 Bit) nur fuer die Initialisierung des ST7701S
#define LCD_CS_PIN       18
#define LCD_SCK_PIN      2
#define LCD_SDA_PIN      3
#define LCD_RST_PIN      19

#define LCD_BL_PIN       40   // Hintergrundbeleuchtung (PWM, invertiert)

#define LCD_PCLK_FREQ    (16 * 1000 * 1000)  // 16 MHz Pixeltakt

// ---------------- Touch (GT911, I2C1) ----------------
// I2C-Bus (geteilt mit QMI8658-IMU und PCF85063-RTC): siehe bsp_i2c.h (i2c1, SDA=6, SCL=7)
#define TOUCH_RST_PIN    16
#define TOUCH_INT_PIN    17
#define TOUCH_I2C_ADDR   0x5D

// ---------------- Weitere Peripherie (fuer eigene Anwendungen) ----------------
#define IMU_I2C_ADDR     0x6B  // QMI8658 (alternativ 0x6A)
#define RTC_I2C_ADDR     0x51  // PCF85063
#define BUZZER_PIN       45
// SD-Karte: SDIO GP8..GP13 | CAN (XL2515): SPI | RS485: UART0 GP0/GP1

#endif
