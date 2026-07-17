/**
 * lcd_st7701.h — Display-Treiber Waveshare RP2350-Touch-LCD-4
 *
 * ST7701S-Initialisierung ueber 3-Draht-SPI + kontinuierlicher RGB-Scanout
 * per PIO1/PIO2 + DMA (portiert aus dem offiziellen Waveshare-BSP).
 *
 * Verwendung:
 *   lcd_init(50);                          // Init mit 50 % Helligkeit
 *   uint16_t *fb = lcd_framebuffer();      // RGB565-Framebuffer 480x480
 *   ... in den Framebuffer zeichnen (z. B. mit GUI_Paint) ...
 */
#ifndef __LCD_ST7701_H__
#define __LCD_ST7701_H__

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// Initialisiert Panel, Backlight-PWM und startet den PIO/DMA-Scanout.
void lcd_init(uint8_t brightness_percent);

// Helligkeit 0..100 %
void lcd_set_brightness(uint8_t percent);
uint8_t lcd_get_brightness(void);

// Zeiger auf den 480x480-RGB565-Framebuffer (statisch, im SRAM)
uint16_t *lcd_framebuffer(void);

// Selbsttest der SPI-Steuerleitungen zum Panel:
// Bit0=CS(18) Bit1=SCK(2) Bit2=SDA(3) Bit3=RST(19); 0x0F = alle ok
uint8_t lcd_get_spi_selftest(void);

#ifdef __cplusplus
}
#endif

#endif
