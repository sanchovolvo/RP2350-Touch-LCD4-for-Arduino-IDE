#ifndef __PIO_RGB_H__
#define __PIO_RGB_H__

#include "pico/stdlib.h"
#include <stdio.h>

typedef void (*channel_irq_callback_t)(void);

typedef struct  {

// public
    uint16_t width;
    uint16_t height;
    uint16_t *framebuffer1;
    uint16_t *framebuffer2;
    uint16_t *transfer_buffer1;
    uint16_t *transfer_buffer2;
    size_t transfer_size;
    size_t pclk_freq;
    channel_irq_callback_t dma_flush_done_cb;
    struct {
        bool double_buffer;
        bool enabled_transfer;
        bool enabled_psram;
    } mode;
// private
    uint16_t *_framebuffer;
    bool change_framebuffer_flag;
    uint16_t transfer_index;
    uint16_t transfer_index_max;

} pio_rgb_info_t;


typedef struct 
{
    uint hsync_pin;
    uint vsync_pin;
    uint plck_pin;
    uint de_pin;
    uint data0_pin;
} pio_rgb_pin_t;



#ifdef __cplusplus
extern "C" {
#endif 

void pio_rgb_init(pio_rgb_info_t *info, pio_rgb_pin_t *pin);

/**
 * @brief Kompatibilitaets-API (Einzelpuffer: ohne Funktion)
 */
void pio_rgb_change_framebuffer(void);

/**
 * @brief Aktiver Framebuffer
 */
uint16_t *pio_rgb_get_free_framebuffer(void);


/**
 * @brief Rechteckbereich in den Framebuffer kopieren
 */
void pio_rgb_update_framebuffer(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2, uint16_t *color_p);

/**
 * @brief Diagnose: Programmzaehler der 4 Statemachines
 * (vsync, hsync, rgb_de, rgb) — aendern sie sich, laeuft der Scanout.
 */
void pio_rgb_get_pcs(uint8_t pcs[4]);

typedef struct {
    uint32_t gpiobase_sync;  // GPIOBASE-Register pio1 (soll: 16)
    uint32_t gpiobase_data;  // GPIOBASE-Register pio2 (soll: 16)
    uint32_t rgb_pinctrl;    // PINCTRL der Daten-Statemachine
    uint16_t active_mask;    // Bit i = Datenleitung GPIO24+i toggelt
    uint16_t oe_mask;        // Bit i = Ausgangstreiber GPIO24+i aktiv
    uint16_t iso_mask;       // Bit i = Pad GPIO24+i noch isoliert (schlecht!)
} pio_rgb_debug_t;

/**
 * @brief Diagnose: GPIO-Basis, Pin-Mapping und tatsaechlich
 * toggelnde Datenleitungen erfassen (Messfenster ca. 2 ms).
 */
void pio_rgb_get_debug(pio_rgb_debug_t *d);

/**
 * @brief Diagnose: verbleibende DMA-Transfers des laufenden Frames
 */
uint32_t pio_rgb_get_remaining(void);


#ifdef __cplusplus
}
#endif

#endif