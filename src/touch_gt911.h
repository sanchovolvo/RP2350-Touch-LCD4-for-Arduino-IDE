/**
 * touch_gt911.h — Kapazitiver Touch GT911 (I2C1, bis zu 5 Punkte)
 * Portiert aus dem Waveshare-BSP (bsp_gt911.c).
 *
 * Verwendung:
 *   touch_init();            // nach bsp_i2c_init()
 *   touch_read();            // zyklisch aufrufen (z. B. alle 10 ms)
 *   touch_data_t d;
 *   if (touch_get(&d)) { d.points, d.coords[i].x/y ... }
 */
#ifndef __TOUCH_GT911_H__
#define __TOUCH_GT911_H__

#include <stdint.h>
#include <stdbool.h>

#define TOUCH_MAX_POINTS 5

typedef struct
{
    uint8_t points; // Anzahl der Beruehrpunkte (0 = keine Beruehrung)
    struct
    {
        uint16_t x;
        uint16_t y;
        uint16_t pressure;
    } coords[TOUCH_MAX_POINTS];
} touch_data_t;

#ifdef __cplusplus
extern "C" {
#endif

// true = GT911 gefunden und initialisiert
bool touch_init(void);

// Rotation 0/1/2/3 (x90 Grad), Standard 0
void touch_set_rotation(uint16_t rotation);

// Liest neue Daten vom Controller (nur wenn INT ausgeloest hat)
void touch_read(void);

// Liefert die zuletzt gelesenen Punkte; false wenn aktuell keine Beruehrung
bool touch_get(touch_data_t *data);

#ifdef __cplusplus
}
#endif

#endif
