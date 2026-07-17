/**
 * touch_gt911.cpp — GT911-Treiber (portiert aus Waveshare-BSP bsp_gt911.c)
 *
 * Aenderungen gegenueber dem Original:
 *  - attachInterrupt() statt gpio_set_irq_enabled_with_callback()
 *    (vertraegt sich mit dem arduino-pico-Core)
 *  - begrenzte Anzahl Erkennungsversuche statt Endlosschleife
 */
#include <Arduino.h>
#include "touch_gt911.h"
#include "board_pins.h"
#include "bsp_i2c.h"

#define GT911_REG_PRODUCT_ID 0x8140
#define GT911_REG_READ_XY    0x814E

static touch_data_t s_raw;                 // Rohdaten (Panel-Koordinaten)
static uint16_t s_width = LCD_WIDTH;
static uint16_t s_height = LCD_HEIGHT;
static uint16_t s_rotation = 0;
static volatile bool s_irq_flag = false;

static void touch_isr(void)
{
    s_irq_flag = true;
}

static void gt911_read_reg(uint16_t reg, uint8_t *data, size_t len)
{
    bsp_i2c_read_reg16(TOUCH_I2C_ADDR, reg, data, len);
}

static void gt911_write_reg(uint16_t reg, uint8_t *data, size_t len)
{
    bsp_i2c_write_reg16(TOUCH_I2C_ADDR, reg, data, len);
}

static void gt911_reset(void)
{
    // INT waehrend des Resets low halten -> Adresse 0x5D
    digitalWrite(TOUCH_RST_PIN, HIGH);
    delay(50);
    digitalWrite(TOUCH_RST_PIN, LOW);
    delay(50);
    digitalWrite(TOUCH_RST_PIN, HIGH);
    delay(250);
}

bool touch_init(void)
{
    bsp_i2c_init();

    pinMode(TOUCH_RST_PIN, OUTPUT);
    pinMode(TOUCH_INT_PIN, OUTPUT);
    digitalWrite(TOUCH_INT_PIN, LOW);
    gt911_reset();

    // Controller erkennen (Produkt-ID "911")
    bool found = false;
    for (int attempt = 0; attempt < 10; attempt++)
    {
        uint8_t id[5] = {0};
        gt911_read_reg(GT911_REG_PRODUCT_ID, id, 4);
        if (strstr((char *)id, "911"))
        {
            found = true;
            break;
        }
        delay(100);
    }
    if (!found)
        return false;

    pinMode(TOUCH_INT_PIN, INPUT_PULLUP);
    attachInterrupt(digitalPinToInterrupt(TOUCH_INT_PIN), touch_isr, FALLING);
    return true;
}

void touch_set_rotation(uint16_t rotation)
{
    uint16_t swap;
    if (rotation == 1 || rotation == 3)
    {
        if (s_width < s_height) { swap = s_width; s_width = s_height; s_height = swap; }
    }
    else
    {
        if (s_width > s_height) { swap = s_width; s_width = s_height; s_height = swap; }
    }
    s_rotation = rotation;
}

void touch_read(void)
{
    uint8_t buffer[41];

    if (!s_irq_flag)
    {
        s_raw.points = 0;
        return;
    }
    s_irq_flag = false;

    gt911_read_reg(GT911_REG_READ_XY, buffer, 1);
    uint8_t clear_val = 0x00;
    gt911_write_reg(GT911_REG_READ_XY, &clear_val, 1);

    if ((buffer[0] & 0x80) == 0)
    {
        s_raw.points = 0;
        return;
    }

    s_raw.points = buffer[0] & 0x0F;
    if (s_raw.points > TOUCH_MAX_POINTS)
        s_raw.points = TOUCH_MAX_POINTS;

    gt911_read_reg(GT911_REG_READ_XY + 1, &buffer[1], 8 * s_raw.points);

    for (int i = 0; i < s_raw.points; i++)
    {
        s_raw.coords[i].x = ((uint16_t)buffer[(i * 8) + 3] << 8) + buffer[(i * 8) + 2];
        s_raw.coords[i].y = ((uint16_t)buffer[(i * 8) + 5] << 8) + buffer[(i * 8) + 4];
        s_raw.coords[i].pressure = ((uint16_t)buffer[(i * 8) + 7] << 8) + buffer[(i * 8) + 6];
    }
}

bool touch_get(touch_data_t *data)
{
    if (s_raw.points == 0 || data == NULL)
        return false;

    data->points = s_raw.points;
    for (int i = 0; i < data->points; i++)
    {
        switch (s_rotation)
        {
        case 1:
            data->coords[i].x = s_raw.coords[i].y;
            data->coords[i].y = s_height - 1 - s_raw.coords[i].x;
            break;
        case 2:
            data->coords[i].x = s_width - 1 - s_raw.coords[i].x;
            data->coords[i].y = s_height - 1 - s_raw.coords[i].y;
            break;
        case 3:
            data->coords[i].x = s_width - s_raw.coords[i].y;
            data->coords[i].y = s_raw.coords[i].x;
            break;
        default:
            data->coords[i].x = s_raw.coords[i].x;
            data->coords[i].y = s_raw.coords[i].y;
            break;
        }
        data->coords[i].pressure = s_raw.coords[i].pressure;
    }
    return true;
}
