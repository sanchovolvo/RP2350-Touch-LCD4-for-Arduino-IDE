/**
 * pio_rgb.c — Kontinuierlicher RGB565-Scanout fuer das ST7701-Panel
 *
 * PIO-Aufbau wie im Waveshare-Original (pio1: vsync+hsync, pio2: rgb_de+rgb).
 *
 * WICHTIGE AENDERUNG gegenueber dem Waveshare-Original:
 * Das Original laedt den Framebuffer in 80-Zeilen-Bloecken nach und haengt
 * dafuer an DMA_IRQ_1. Unter dem arduino-pico-Core hat sich dieses
 * IRQ-Nachladen als unzuverlaessig erwiesen (nur der erste Block wurde
 * uebertragen -> schwarzer/weisser Schirm).
 * Diese Version nutzt stattdessen zwei verkettete DMA-Kanaele:
 *   - Datenkanal:    Framebuffer -> PIO-FIFO (kompletter Frame, 230400 Pixel)
 *   - Steuerkanal:   schreibt nach jedem Frame die Startadresse zurueck
 *                    in den Datenkanal und triggert ihn neu
 * Der Scanout laeuft damit vollstaendig ohne CPU und ohne Interrupts.
 */
#include "pio_rgb.h"
#include "pio_rgb.pio.h"
#include <string.h>

#include "hardware/pio.h"
#include "hardware/pio_instructions.h"
#include "hardware/clocks.h"
#include "hardware/dma.h"
#include "hardware/structs/iobank0.h"
#include "hardware/structs/pads_bank0.h"

// Pad-Register-Bits (RP2350, PADS_BANK0)
#define PAD_IE_BIT  (1u << 6)
#define PAD_OD_BIT  (1u << 7)
#define PAD_ISO_BIT (1u << 8)

#define RGB_SYNC_PIO pio1
#define RGB_COLOR_DATA_PIO pio2
#define RGB_PIO_BASE_PIN 16

static uint vsync_sm;
static uint hsync_sm;
static uint rgb_de_sm;
static uint rgb_sm;

static int s_data_chan = -1;
static int s_ctrl_chan = -1;

// Muss statisch bleiben: der Steuerkanal liest diese Variable per DMA.
static uintptr_t s_fb_addr;

static pio_rgb_info_t *g_pio_rgb_info;

/**
 * @brief Framebuffer-Zeiger (Einzelpuffer-Betrieb)
 */
uint16_t *pio_rgb_get_free_framebuffer(void)
{
    return g_pio_rgb_info->_framebuffer;
}

/**
 * @brief Kompatibilitaets-API: im Einzelpuffer-Betrieb ohne Funktion
 */
void pio_rgb_change_framebuffer(void)
{
}

/**
 * @brief Rechteckbereich in den Framebuffer kopieren
 */
void pio_rgb_update_framebuffer(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2, uint16_t *color_p)
{
    size_t color_width = (x2 - x1 + 1);
    size_t color_height = (y2 - y1 + 1);
    for (size_t i = 0; i < color_height; i++)
    {
        for (size_t j = 0; j < color_width; j++)
        {
            g_pio_rgb_info->_framebuffer[(i + y1) * g_pio_rgb_info->width + (j + x1)] = color_p[i * color_width + j];
        }
    }
}

/**
 * @brief Diagnose: Programmzaehler der vier Statemachines auslesen.
 * Aendern sich die Werte zwischen zwei Aufrufen, laeuft der Scanout.
 * Reihenfolge: vsync, hsync, rgb_de, rgb
 */
void pio_rgb_get_pcs(uint8_t pcs[4])
{
    pcs[0] = pio_sm_get_pc(RGB_SYNC_PIO, vsync_sm);
    pcs[1] = pio_sm_get_pc(RGB_SYNC_PIO, hsync_sm);
    pcs[2] = pio_sm_get_pc(RGB_COLOR_DATA_PIO, rgb_de_sm);
    pcs[3] = pio_sm_get_pc(RGB_COLOR_DATA_PIO, rgb_sm);
}

// ---------------------------------------------------------------
// PIO-Programm-Initialisierung — unveraendert aus dem Waveshare-BSP
// ---------------------------------------------------------------
static inline void hsync_program_init(PIO pio, uint sm, uint offset, uint pin, float div)
{
    pio_sm_config c = hsync_program_get_default_config(offset);
    sm_config_set_fifo_join(&c, PIO_FIFO_JOIN_TX);
    sm_config_set_sideset_pins(&c, pin);
    sm_config_set_clkdiv(&c, div);
    pio_gpio_init(pio, pin);
    pio_gpio_init(pio, pin + 1);
    pio_sm_set_consecutive_pindirs(pio, sm, pin, 2, true);
    pio_sm_init(pio, sm, offset, &c);
}

static inline void vsync_program_init(PIO pio, uint sm, uint offset, uint pin, float div)
{
    pio_sm_config c = vsync_program_get_default_config(offset);
    sm_config_set_fifo_join(&c, PIO_FIFO_JOIN_TX);
    sm_config_set_sideset_pins(&c, pin);
    sm_config_set_clkdiv(&c, div);
    pio_gpio_init(pio, pin);
    pio_sm_set_consecutive_pindirs(pio, sm, pin, 1, true);
    pio_sm_init(pio, sm, offset, &c);
}

static inline void rgb_de_program_init(PIO pio, uint sm, uint offset, uint pin, float div)
{
    pio_sm_config c = rgb_de_program_get_default_config(offset);
    sm_config_set_fifo_join(&c, PIO_FIFO_JOIN_TX);
    sm_config_set_sideset_pins(&c, pin);
    sm_config_set_clkdiv(&c, div);
    pio_gpio_init(pio, pin);
    pio_sm_set_consecutive_pindirs(pio, sm, pin, 1, true);
    pio_sm_init(pio, sm, offset, &c);
}

static inline void rgb_program_init(PIO pio, uint sm, uint offset, uint pin, float div)
{
    pio_sm_config c = rgb_program_get_default_config(offset);
    sm_config_set_out_pins(&c, pin, 16);
    sm_config_set_clkdiv(&c, div);
    for (int i = 0; i < 16; i++)
    {
        pio_gpio_init(pio, pin + i);
        gpio_pull_up(pin + i);
    }
    pio_sm_set_consecutive_pindirs(pio, sm, pin, 16, true);
    pio_sm_init(pio, sm, offset, &c);
}

// ---------------------------------------------------------------
// Explizite Pin-Registerprogrammierung
//
// Hintergrund: Die RGB-Datenpins (GPIO 24..39) liegen ueber der
// 32er-Grenze; dafuer wird die PIO-GPIO-Basis auf 16 gelegt. Wie die
// sm_config-Funktionen absolute Pinnummern gegen diese Basis
// verrechnen, haengt von SDK-Compile-Optionen ab (PICO_PIO_USE_GPIO_BASE)
// und hat sich unter arduino-pico als Fehlerquelle erwiesen.
// Deshalb werden GPIOBASE und die PINCTRL-Felder hier direkt und
// eindeutig (basis-relativ) in die Register geschrieben.
// ---------------------------------------------------------------
static void sm_force_pinctrl(PIO pio, uint sm, uint32_t pinctrl)
{
    pio->sm[sm].pinctrl = pinctrl;
}

// Pindirs basis-relativ per SET-Instruktion setzen (max. 5 Pins je Schritt)
static void sm_set_pindirs_rel(PIO pio, uint sm, uint rel_base, uint count)
{
    uint32_t saved = pio->sm[sm].pinctrl;
    uint done = 0;
    while (done < count)
    {
        uint n = (count - done) > 5 ? 5 : (count - done);
        pio->sm[sm].pinctrl =
            (n << PIO_SM0_PINCTRL_SET_COUNT_LSB) |
            ((rel_base + done) << PIO_SM0_PINCTRL_SET_BASE_LSB);
        pio_sm_exec(pio, sm, pio_encode_set(pio_pindirs, 0x1F));
        done += n;
    }
    pio->sm[sm].pinctrl = saved;
}

// ---------------------------------------------------------------
// Diagnose
// ---------------------------------------------------------------
void pio_rgb_get_debug(pio_rgb_debug_t *d)
{
#if PICO_PIO_VERSION > 0
    d->gpiobase_sync = RGB_SYNC_PIO->gpiobase;
    d->gpiobase_data = RGB_COLOR_DATA_PIO->gpiobase;
#else
    d->gpiobase_sync = 0;
    d->gpiobase_data = 0;
#endif
    d->rgb_pinctrl = RGB_COLOR_DATA_PIO->sm[rgb_sm].pinctrl;

    // Output-Enable (OETOPAD) und Pad-Isolation der 16 Datenpins
    d->oe_mask = 0;
    d->iso_mask = 0;
    for (int i = 0; i < 16; i++)
    {
        if (iobank0_hw->io[24 + i].status & (1u << 13)) // OETOPAD
            d->oe_mask |= (1u << i);
        if (pads_bank0_hw->io[24 + i] & PAD_ISO_BIT)
            d->iso_mask |= (1u << i);
    }

    // Beobachten, welche der 16 Datenleitungen tatsaechlich toggeln
    // (OUTTOPAD-Bit im IO-Statusregister, ca. 2 ms Messfenster)
    d->active_mask = 0;
    uint32_t first[16];
    for (int i = 0; i < 16; i++)
        first[i] = iobank0_hw->io[24 + i].status & (1u << 9); // OUTTOPAD
    for (int loop = 0; loop < 2000; loop++)
    {
        for (int i = 0; i < 16; i++)
        {
            uint32_t now = iobank0_hw->io[24 + i].status & (1u << 9);
            if (now != first[i])
                d->active_mask |= (1u << i);
        }
    }
}

/**
 * @brief Diagnose: verbleibende Transfers des DMA-Datenkanals
 * (zaehlt pro Frame von width*height auf 0 herunter, springt dann zurueck)
 */
uint32_t pio_rgb_get_remaining(void)
{
    return dma_hw->ch[s_data_chan].transfer_count & 0x0FFFFFFF;
}

// ---------------------------------------------------------------
// DMA: freilaufende Endlos-Kette (Datenkanal + Steuerkanal)
// ---------------------------------------------------------------
static void pio_rgb_dma_init(pio_rgb_info_t *info)
{
    s_data_chan = dma_claim_unused_channel(true);
    s_ctrl_chan = dma_claim_unused_channel(true);

    s_fb_addr = (uintptr_t)info->framebuffer1;

    // Steuerkanal: schreibt 1x die Framebuffer-Startadresse in das
    // READ_ADDR_TRIG-Register des Datenkanals (=> Neustart des Frames).
    dma_channel_config cc = dma_channel_get_default_config(s_ctrl_chan);
    channel_config_set_transfer_data_size(&cc, DMA_SIZE_32);
    channel_config_set_read_increment(&cc, false);
    channel_config_set_write_increment(&cc, false);
    dma_channel_configure(
        s_ctrl_chan,
        &cc,
        &dma_hw->ch[s_data_chan].al3_read_addr_trig, // Ziel: Retrigger-Register
        &s_fb_addr,                                  // Quelle: gespeicherte Adresse
        1,
        false);

    // Datenkanal: kompletter Frame (width*height Pixel, 16 Bit) ins PIO-FIFO,
    // danach automatisch den Steuerkanal ausloesen (chain_to).
    dma_channel_config dc = dma_channel_get_default_config(s_data_chan);
    channel_config_set_transfer_data_size(&dc, DMA_SIZE_16);
    channel_config_set_read_increment(&dc, true);
    channel_config_set_write_increment(&dc, false);
    channel_config_set_dreq(&dc, pio_get_dreq(RGB_COLOR_DATA_PIO, rgb_sm, true));
    channel_config_set_chain_to(&dc, s_ctrl_chan);
    dma_channel_configure(
        s_data_chan,
        &dc,
        &RGB_COLOR_DATA_PIO->txf[rgb_sm],
        info->framebuffer1,
        (uint)info->width * info->height,
        false);
}

void pio_rgb_init(pio_rgb_info_t *info, pio_rgb_pin_t *pin)
{
    static pio_rgb_info_t pio_rgb_info;
    memcpy(&pio_rgb_info, info, sizeof(pio_rgb_info_t));
    g_pio_rgb_info = &pio_rgb_info;
    g_pio_rgb_info->_framebuffer = g_pio_rgb_info->framebuffer1;

    // PIO-Taktteiler: 2 PIO-Zyklen pro Pixeltakt
    float sys_clk = clock_get_hz(clk_sys);
    float pio_freq = sys_clk / ((float)(info->pclk_freq * 2));

    pio_set_gpio_base(RGB_SYNC_PIO, RGB_PIO_BASE_PIN);
    pio_set_gpio_base(RGB_COLOR_DATA_PIO, RGB_PIO_BASE_PIN);
#if PICO_PIO_VERSION > 0
    // GPIO-Basis direkt erzwingen, falls pio_set_gpio_base im
    // arduino-pico-Build wirkungslos kompiliert wurde.
    RGB_SYNC_PIO->gpiobase = RGB_PIO_BASE_PIN;
    RGB_COLOR_DATA_PIO->gpiobase = RGB_PIO_BASE_PIN;
#endif
    hsync_sm = pio_claim_unused_sm(RGB_SYNC_PIO, true);
    vsync_sm = pio_claim_unused_sm(RGB_SYNC_PIO, true);
    rgb_de_sm = pio_claim_unused_sm(RGB_COLOR_DATA_PIO, true);
    rgb_sm = pio_claim_unused_sm(RGB_COLOR_DATA_PIO, true);

    uint hsync_offset = pio_add_program(RGB_SYNC_PIO, &hsync_program);
    uint vsync_offset = pio_add_program(RGB_SYNC_PIO, &vsync_program);
    uint rgb_de_offset = pio_add_program(RGB_COLOR_DATA_PIO, &rgb_de_program);
    uint rgb_offset = pio_add_program(RGB_COLOR_DATA_PIO, &rgb_program);

    hsync_program_init(RGB_SYNC_PIO, hsync_sm, hsync_offset, pin->hsync_pin, pio_freq);
    vsync_program_init(RGB_SYNC_PIO, vsync_sm, vsync_offset, pin->vsync_pin, 1.0f);
    rgb_de_program_init(RGB_COLOR_DATA_PIO, rgb_de_sm, rgb_de_offset, pin->de_pin, 1.0f);
    rgb_program_init(RGB_COLOR_DATA_PIO, rgb_sm, rgb_offset, pin->data0_pin, 1.0f);

    // ---- Pin-Mapping explizit erzwingen (basis-relativ zu GPIO16) ----
    // PINCTRL-Felder: SIDESET_COUNT[31:29], OUT_COUNT[25:20],
    //                 IN_BASE[19:15], SIDESET_BASE[14:10], OUT_BASE[4:0]
    // vsync: 1 Side-Pin (+opt) auf GPIO21 -> rel 5
    sm_force_pinctrl(RGB_SYNC_PIO, vsync_sm,
        (2u << PIO_SM0_PINCTRL_SIDESET_COUNT_LSB) |
        ((uint32_t)(pin->vsync_pin - RGB_PIO_BASE_PIN) << PIO_SM0_PINCTRL_SIDESET_BASE_LSB));
    // hsync: 2 Side-Pins (+opt) auf GPIO22/23 -> rel 6
    sm_force_pinctrl(RGB_SYNC_PIO, hsync_sm,
        (3u << PIO_SM0_PINCTRL_SIDESET_COUNT_LSB) |
        ((uint32_t)(pin->hsync_pin - RGB_PIO_BASE_PIN) << PIO_SM0_PINCTRL_SIDESET_BASE_LSB));
    // rgb_de: 1 Side-Pin (+opt) auf GPIO20 -> rel 4; liest Pins rel 5..7
    sm_force_pinctrl(RGB_COLOR_DATA_PIO, rgb_de_sm,
        (2u << PIO_SM0_PINCTRL_SIDESET_COUNT_LSB) |
        ((uint32_t)(pin->de_pin - RGB_PIO_BASE_PIN) << PIO_SM0_PINCTRL_SIDESET_BASE_LSB));
    // rgb: 16 Datenpins ab GPIO24 -> rel 8; liest Pins rel 4..7 (IN_BASE 0)
    sm_force_pinctrl(RGB_COLOR_DATA_PIO, rgb_sm,
        (16u << PIO_SM0_PINCTRL_OUT_COUNT_LSB) |
        ((uint32_t)(pin->data0_pin - RGB_PIO_BASE_PIN) << PIO_SM0_PINCTRL_OUT_BASE_LSB));

    // Pindirs basis-relativ setzen (SMs sind noch deaktiviert)
    sm_set_pindirs_rel(RGB_SYNC_PIO, vsync_sm, pin->vsync_pin - RGB_PIO_BASE_PIN, 1);
    sm_set_pindirs_rel(RGB_SYNC_PIO, hsync_sm, pin->hsync_pin - RGB_PIO_BASE_PIN, 2);
    sm_set_pindirs_rel(RGB_COLOR_DATA_PIO, rgb_de_sm, pin->de_pin - RGB_PIO_BASE_PIN, 1);
    sm_set_pindirs_rel(RGB_COLOR_DATA_PIO, rgb_sm, pin->data0_pin - RGB_PIO_BASE_PIN, 16);

    // DE/VSYNC/HSYNC/PCLK werden von den SMs auch als Eingaenge gelesen:
    // Input-Enable der Pads sicherstellen
    gpio_set_input_enabled(pin->de_pin, true);
    gpio_set_input_enabled(pin->vsync_pin, true);
    gpio_set_input_enabled(pin->hsync_pin, true);
    gpio_set_input_enabled(pin->plck_pin, true);

    // RP2350-Pads explizit freischalten: Isolation (ISO) und
    // Output-Disable (OD) loeschen, Input-Enable setzen. Nach dem Reset
    // sind RP2350-Pads isoliert; normalerweise erledigt das
    // gpio_set_function(), hier zur Sicherheit erzwungen.
    for (uint p = pin->de_pin; p <= pin->plck_pin; p++)
        pads_bank0_hw->io[p] = (pads_bank0_hw->io[p] | PAD_IE_BIT) & ~(PAD_ISO_BIT | PAD_OD_BIT);
    for (uint p = pin->data0_pin; p < pin->data0_pin + 16; p++)
        pads_bank0_hw->io[p] = (pads_bank0_hw->io[p] | PAD_IE_BIT) & ~(PAD_ISO_BIT | PAD_OD_BIT);

    // DMA-Endloskette aufbauen und Datenkanal starten
    pio_rgb_dma_init(g_pio_rgb_info);

    // Breite/Hoehe an die Statemachines uebergeben (wie im Original)
    pio_sm_put_blocking(RGB_SYNC_PIO, hsync_sm, info->width - 1);
    pio_sm_put_blocking(RGB_SYNC_PIO, vsync_sm, info->height - 1);
    pio_sm_put_blocking(RGB_COLOR_DATA_PIO, rgb_de_sm, info->height - 1);
    pio_sm_put_blocking(RGB_COLOR_DATA_PIO, rgb_sm, info->width - 1);

    dma_channel_start(s_data_chan);

    pio_enable_sm_mask_in_sync(RGB_COLOR_DATA_PIO, ((1u << rgb_de_sm) | (1u << rgb_sm)));
    pio_enable_sm_mask_in_sync(RGB_SYNC_PIO, ((1u << hsync_sm) | (1u << vsync_sm)));
}
