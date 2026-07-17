/**
 * lcd_st7701.c — ST7701S-Init + RGB-Scanout (portiert aus Waveshare-BSP bsp_st7701.c)
 *
 * Die Init-Sequenz, das Bitbang-SPI und die PWM-Ansteuerung sind unveraendert
 * aus dem offiziellen Demo uebernommen (verifiziert auf dieser Hardware).
 */
#include "lcd_st7701.h"
#include "board_pins.h"
#include "pio_rgb.h"

#include "pico/stdlib.h"
#include "hardware/clocks.h"
#include "hardware/pwm.h"
#include "hardware/structs/iobank0.h"
#include "hardware/structs/pads_bank0.h"
#include <string.h>

// Pad-Register-Bits (RP2350, PADS_BANK0)
#define PAD_IE_BIT  (1u << 6)
#define PAD_OD_BIT  (1u << 7)
#define PAD_ISO_BIT (1u << 8)

// RP2350-Pad explizit freischalten (Isolation/Output-Disable loeschen,
// Input-Enable setzen). Noetig, weil sich gezeigt hat, dass die
// SDK-GPIO-Funktionen unter arduino-pico die Pad-Isolation nicht
// zuverlaessig aufheben (gleiche Massnahme wie bei den RGB-Datenpins).
static void pad_unisolate(uint pin)
{
    pads_bank0_hw->io[pin] = (pads_bank0_hw->io[pin] | PAD_IE_BIT) & ~(PAD_ISO_BIT | PAD_OD_BIT);
}

// Selbsttest-Ergebnis der SPI-Pins (Bit0=CS, Bit1=SCK, Bit2=SDA, Bit3=RST)
static uint8_t s_spi_selftest = 0;

#define PWM_FREQ 5000
#define PWM_WRAP 1000

// Statischer Framebuffer: 480*480*2 = 450 KB im SRAM.
static uint16_t s_framebuffer[LCD_WIDTH * LCD_HEIGHT] __attribute__((aligned(4)));

static uint slice_num;
static uint pwm_channel;
static uint8_t s_brightness = 50;

typedef struct
{
    uint8_t reg;
    const uint8_t *data;
    size_t data_bytes;
    unsigned int delay_ms;
} st7701_cmd_t;

// ---- Original-Initialisierungssequenz (Waveshare) ----
// Per Binaeranalyse gegen die funktionierende Original-Firmware verifiziert
// (36 Befehle, byteidentisch).
static const st7701_cmd_t init_cmds[] = {
    {.reg = 0xFF, .data = (const uint8_t[]){0x77, 0x01, 0x00, 0x00, 0x10}, .data_bytes = 5, .delay_ms = 0},
    {.reg = 0xC0, .data = (const uint8_t[]){0x3B, 0x00}, .data_bytes = 2, .delay_ms = 0},
    {.reg = 0xC1, .data = (const uint8_t[]){0x0D, 0x02}, .data_bytes = 2, .delay_ms = 0},
    {.reg = 0xC2, .data = (const uint8_t[]){0x31, 0x05}, .data_bytes = 2, .delay_ms = 0},
    {.reg = 0xCD, .data = (const uint8_t[]){0x08}, .data_bytes = 1, .delay_ms = 0},

    {.reg = 0xB0, .data = (const uint8_t[]){0x00, 0x11, 0x18, 0x0E, 0x11, 0x06, 0x07, 0x08, 0x07, 0x22, 0x04, 0x12, 0x0F, 0xAA, 0x31, 0x18}, .data_bytes = 16, .delay_ms = 0},
    {.reg = 0xB1, .data = (const uint8_t[]){0x00, 0x11, 0x19, 0x0E, 0x12, 0x07, 0x08, 0x08, 0x08, 0x22, 0x04, 0x11, 0x11, 0xA9, 0x32, 0x18}, .data_bytes = 16, .delay_ms = 0},

    {.reg = 0xFF, .data = (const uint8_t[]){0x77, 0x01, 0x00, 0x00, 0x11}, .data_bytes = 5, .delay_ms = 0},
    {.reg = 0xB0, .data = (const uint8_t[]){0x60}, .data_bytes = 1, .delay_ms = 0},
    {.reg = 0xB1, .data = (const uint8_t[]){0x32}, .data_bytes = 1, .delay_ms = 0},
    {.reg = 0xB2, .data = (const uint8_t[]){0x07}, .data_bytes = 1, .delay_ms = 0},
    {.reg = 0xB3, .data = (const uint8_t[]){0x80}, .data_bytes = 1, .delay_ms = 0},
    {.reg = 0xB5, .data = (const uint8_t[]){0x49}, .data_bytes = 1, .delay_ms = 0},
    {.reg = 0xB7, .data = (const uint8_t[]){0x85}, .data_bytes = 1, .delay_ms = 0},
    {.reg = 0xB8, .data = (const uint8_t[]){0x21}, .data_bytes = 1, .delay_ms = 0},
    {.reg = 0xC1, .data = (const uint8_t[]){0x78}, .data_bytes = 1, .delay_ms = 0},
    {.reg = 0xC2, .data = (const uint8_t[]){0x78}, .data_bytes = 1, .delay_ms = 0},

    {.reg = 0xE0, .data = (const uint8_t[]){0x00, 0x1B, 0x02}, .data_bytes = 3, .delay_ms = 0},
    {.reg = 0xE1, .data = (const uint8_t[]){0x08, 0xA0, 0x00, 0x00, 0x07, 0xA0, 0x00, 0x00, 0x00, 0x44, 0x44}, .data_bytes = 11, .delay_ms = 0},
    {.reg = 0xE2, .data = (const uint8_t[]){0x11, 0x11, 0x44, 0x44, 0xED, 0xA0, 0x00, 0x00, 0xEC, 0xA0, 0x00, 0x00}, .data_bytes = 12, .delay_ms = 0},
    {.reg = 0xE3, .data = (const uint8_t[]){0x00, 0x00, 0x11, 0x11}, .data_bytes = 4, .delay_ms = 0},
    {.reg = 0xE4, .data = (const uint8_t[]){0x44, 0x44}, .data_bytes = 2, .delay_ms = 0},
    {.reg = 0xE5, .data = (const uint8_t[]){0x0A, 0xE9, 0xD8, 0xA0, 0x0C, 0xEB, 0xD8, 0xA0, 0x0E, 0xED, 0xD8, 0xA0, 0x10, 0xEF, 0xD8, 0xA0}, .data_bytes = 16, .delay_ms = 0},
    {.reg = 0xE6, .data = (const uint8_t[]){0x00, 0x00, 0x11, 0x11}, .data_bytes = 4, .delay_ms = 0},
    {.reg = 0xE7, .data = (const uint8_t[]){0x44, 0x44}, .data_bytes = 2, .delay_ms = 0},
    {.reg = 0xE8, .data = (const uint8_t[]){0x09, 0xE8, 0xD8, 0xA0, 0x0B, 0xEA, 0xD8, 0xA0, 0x0D, 0xEC, 0xD8, 0xA0, 0x0F, 0xEE, 0xD8, 0xA0}, .data_bytes = 16, .delay_ms = 0},
    {.reg = 0xEB, .data = (const uint8_t[]){0x02, 0x00, 0xE4, 0xE4, 0x88, 0x00, 0x40}, .data_bytes = 7, .delay_ms = 0},
    {.reg = 0xEC, .data = (const uint8_t[]){0x3C, 0x00}, .data_bytes = 2, .delay_ms = 0},
    {.reg = 0xED, .data = (const uint8_t[]){0xAB, 0x89, 0x76, 0x54, 0x02, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x20, 0x45, 0x67, 0x98, 0xBA}, .data_bytes = 16, .delay_ms = 0},

    {.reg = 0xFF, .data = (const uint8_t[]){0x77, 0x01, 0x00, 0x00, 0x13}, .data_bytes = 5, .delay_ms = 0},
    {.reg = 0xE5, .data = (const uint8_t[]){0xE4}, .data_bytes = 1, .delay_ms = 0},
    {.reg = 0xFF, .data = (const uint8_t[]){0x77, 0x01, 0x00, 0x00, 0x00}, .data_bytes = 5, .delay_ms = 0},

    {.reg = 0x21, .data = NULL, .data_bytes = 0, .delay_ms = 0},   // IPS-Modus
    {.reg = 0x3A, .data = (const uint8_t[]){0x60}, .data_bytes = 1, .delay_ms = 0}, // RGB666-Format
    {.reg = 0x11, .data = NULL, .data_bytes = 0, .delay_ms = 120}, // Sleep Out
    {.reg = 0x29, .data = NULL, .data_bytes = 0, .delay_ms = 120}, // Display On
};

// ---- Backlight (PWM, invertiert: 100 % = Pegel 0) ----
static void lcd_brightness_init(void)
{
    float sys_clk = clock_get_hz(clk_sys);
    gpio_set_function(LCD_BL_PIN, GPIO_FUNC_PWM);
    pad_unisolate(LCD_BL_PIN);
    slice_num = pwm_gpio_to_slice_num(LCD_BL_PIN);
    pwm_channel = pwm_gpio_to_channel(LCD_BL_PIN);
    pwm_set_clkdiv(slice_num, sys_clk / (PWM_FREQ * PWM_WRAP));
    pwm_set_wrap(slice_num, PWM_WRAP);
    pwm_set_chan_level(slice_num, pwm_channel, 0);
    pwm_set_enabled(slice_num, true);
}

void lcd_set_brightness(uint8_t percent)
{
    if (percent > 100)
        percent = 100;
    pwm_set_chan_level(slice_num, pwm_channel, PWM_WRAP / 100 * (100 - percent));
    s_brightness = percent;
}

uint8_t lcd_get_brightness(void)
{
    return s_brightness;
}

// ---- 9-Bit-Bitbang-SPI fuer die Registerinitialisierung ----
static void st7701_spi_write(uint16_t data)
{
    for (int i = 8; i >= 0; i--)
    {
        gpio_put(LCD_SDA_PIN, (data & (1 << i)) ? 1 : 0);
        gpio_put(LCD_SCK_PIN, 1);
        sleep_us(100);
        gpio_put(LCD_SCK_PIN, 0);
        sleep_us(100);
    }
}

static void st7701_spi_write_reg(uint8_t reg)  { st7701_spi_write((uint16_t)reg); }
static void st7701_spi_write_data(uint8_t d)   { st7701_spi_write((uint16_t)d | 0x0100); }

static void st7701_reset(void)
{
    gpio_put(LCD_RST_PIN, 1);
    sleep_ms(20);
    gpio_put(LCD_RST_PIN, 0);
    sleep_ms(20);
    gpio_put(LCD_RST_PIN, 1);
    sleep_ms(200);
}

static void st7701_tx_init_cmds(void)
{
    size_t cmd_len = sizeof(init_cmds) / sizeof(init_cmds[0]);
    for (size_t i = 0; i < cmd_len; i++)
    {
        gpio_put(LCD_CS_PIN, 0);
        st7701_spi_write_reg(init_cmds[i].reg);
        for (size_t j = 0; j < init_cmds[i].data_bytes; j++)
            st7701_spi_write_data(init_cmds[i].data[j]);
        if (init_cmds[i].delay_ms > 0)
            sleep_ms(init_cmds[i].delay_ms);
        gpio_put(LCD_CS_PIN, 1);
    }
}

uint8_t lcd_get_spi_selftest(void)
{
    return s_spi_selftest;
}

static void st7701_spi_init(void)
{
    const uint pins[4] = {LCD_CS_PIN, LCD_SCK_PIN, LCD_SDA_PIN, LCD_RST_PIN};

    for (int i = 0; i < 4; i++)
    {
        gpio_init(pins[i]);
        gpio_set_dir(pins[i], GPIO_OUT);
        pad_unisolate(pins[i]); // WICHTIG: Pad-Isolation aufheben
    }
    gpio_put(LCD_CS_PIN, 1);

    // Selbsttest: jeden Pin toggeln und den physischen Pad-Pegel
    // zuruecklesen (INFROMPAD). Reagiert ein Pin nicht, kommt auch am
    // Panel nichts an.
    s_spi_selftest = 0;
    for (int i = 0; i < 4; i++)
    {
        gpio_put(pins[i], 0);
        sleep_us(10);
        bool low_ok = !(iobank0_hw->io[pins[i]].status & (1u << 17)); // INFROMPAD
        gpio_put(pins[i], 1);
        sleep_us(10);
        bool high_ok = (iobank0_hw->io[pins[i]].status & (1u << 17)) != 0;
        if (low_ok && high_ok)
            s_spi_selftest |= (1u << i);
        gpio_put(pins[i], (pins[i] == LCD_CS_PIN || pins[i] == LCD_RST_PIN) ? 1 : 0);
    }

    st7701_reset();
    st7701_tx_init_cmds();
}

uint16_t *lcd_framebuffer(void)
{
    return s_framebuffer;
}

void lcd_init(uint8_t brightness_percent)
{
    // 1. Panel per SPI initialisieren
    st7701_spi_init();

    // 2. Backlight
    lcd_brightness_init();
    lcd_set_brightness(brightness_percent);

    // 3. Framebuffer mit Testbild (8 senkrechte Farbbalken) vorbelegen.
    //    Diagnose: Sind die Balken nach dem Einschalten kurz zu sehen,
    //    funktioniert der komplette Scanout (PIO+DMA+Panel). Bleibt der
    //    Schirm weiss, kommt keine Bilddaten-Ausgabe zustande.
    {
        static const uint16_t bars[8] = {
            0xFFFF /*weiss*/, 0xFFE0 /*gelb*/, 0x07FF /*cyan*/, 0x07E0 /*gruen*/,
            0xF81F /*magenta*/, 0xF800 /*rot*/, 0x001F /*blau*/, 0x0000 /*schwarz*/
        };
        for (size_t y = 0; y < LCD_HEIGHT; y++)
            for (size_t x = 0; x < LCD_WIDTH; x++)
                s_framebuffer[y * LCD_WIDTH + x] = bars[x / (LCD_WIDTH / 8)];
    }

    // 4. PIO/DMA-Scanout starten (Konfiguration wie im Waveshare-Demo:
    //    Einzelpuffer, Transfer-Modus mit 80-Zeilen-Bloecken, kein PSRAM)
    static pio_rgb_info_t rgb_info;
    memset(&rgb_info, 0, sizeof(rgb_info));
    rgb_info.width = LCD_WIDTH;
    rgb_info.height = LCD_HEIGHT;
    rgb_info.framebuffer1 = s_framebuffer;
    rgb_info.framebuffer2 = NULL;
    rgb_info.transfer_buffer1 = NULL;
    rgb_info.transfer_buffer2 = NULL;
    rgb_info.transfer_size = LCD_WIDTH * 80;
    rgb_info.pclk_freq = LCD_PCLK_FREQ;
    rgb_info.dma_flush_done_cb = NULL;
    rgb_info.mode.double_buffer = false;
    rgb_info.mode.enabled_transfer = true;
    rgb_info.mode.enabled_psram = false;

    pio_rgb_pin_t pin;
    pin.data0_pin = LCD_DATA0_PIN;
    pin.de_pin = LCD_DE_PIN;
    pin.hsync_pin = LCD_HSYNC_PIN;
    pin.plck_pin = LCD_PCLK_PIN;
    pin.vsync_pin = LCD_VSYNC_PIN;

    pio_rgb_init(&rgb_info, &pin);
}
