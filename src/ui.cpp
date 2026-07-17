/**
 * ui.cpp — Implementierung des Mehrseiten-GUI-Gerüsts
 */
#include "ui.h"
#include "pio_rgb.h" // fuer Scanout-Diagnose (pio_rgb_get_pcs)

// ---------------- Button ----------------
void UiButton::draw(bool pressed) const
{
    uint16_t fill = pressed ? UI_COL_TILE_PR : bg;
    Ui::fillRect(x, y, w, h, fill);
    Paint_DrawRectangle(x, y, x + w - 1, y + h - 1, UI_COL_BAR, DOT_PIXEL_1X1, DRAW_FILL_EMPTY);
    Ui::drawTextCentered(x, y + (h - font->Height) / 2, w, label, font, fg, fill);
}

bool UiButton::contains(int16_t px, int16_t py) const
{
    return (px >= x && px < x + w && py >= y && py < y + h);
}

// ---------------- interner Zustand ----------------
namespace
{
    UiApp *s_apps[UI_MAX_APPS];
    int s_app_count = 0;
    UiApp *s_current = nullptr; // nullptr = Startseite

    // Touch-Zustandsautomat
    bool s_touching = false;
    int16_t s_tx = 0, s_ty = 0;
    uint32_t s_last_press_ms = 0;
    const uint32_t TOUCH_RELEASE_TIMEOUT_MS = 60;

    // Bildschirmschoner
    uint32_t s_screen_timeout_ms = 0;   // 0 = nie abschalten
    uint32_t s_last_activity_ms = 0;
    bool s_screen_off = false;
    bool s_wake_swallow = false;        // Weck-Beruehrung nicht weiterreichen
    uint8_t s_saved_brightness = 60;

    // Kachel-Layout der Startseite
    const int TILE_COLS = 2;
    const int TILE_MARGIN = 14;
    const int TILE_H = 88;

    void tileRect(int index, int16_t *x, int16_t *y, int16_t *w, int16_t *h)
    {
        int tile_w = (LCD_WIDTH - (TILE_COLS + 1) * TILE_MARGIN) / TILE_COLS;
        int col = index % TILE_COLS;
        int row = index / TILE_COLS;
        *x = TILE_MARGIN + col * (tile_w + TILE_MARGIN);
        *y = UI_CONTENT_Y + TILE_MARGIN + row * (TILE_H + TILE_MARGIN);
        *w = tile_w;
        *h = TILE_H;
    }

    void drawStatusBar(const char *title, bool show_menu_button)
    {
        Ui::fillRect(0, 0, LCD_WIDTH, UI_STATUSBAR_H, UI_COL_BAR);
        Paint_DrawString_EN(14, (UI_STATUSBAR_H - Font20.Height) / 2, title,
                            &Font20, UI_COL_BAR_TX, UI_COL_BAR);
        if (show_menu_button)
        {
            // "Menue"-Flaeche rechts (zurueck zur Startseite)
            Ui::fillRect(LCD_WIDTH - 96, 6, 88, UI_STATUSBAR_H - 12, UI_COL_TILE);
            Ui::drawTextCentered(LCD_WIDTH - 96, (UI_STATUSBAR_H - Font16.Height) / 2,
                                 88, "Menue", &Font16, UI_COL_BAR_TX, UI_COL_TILE);
        }
    }

    void drawHome(void)
    {
        drawStatusBar("Startseite", false);
        Ui::clearContent();
        if (s_app_count == 0)
        {
            Ui::drawTextCentered(0, 200, LCD_WIDTH, "Keine Apps registriert",
                                 &Font20, UI_COL_MUTED, UI_COL_BG);
            return;
        }
        for (int i = 0; i < s_app_count; i++)
        {
            int16_t x, y, w, h;
            tileRect(i, &x, &y, &w, &h);
            Ui::fillRect(x, y, w, h, UI_COL_TILE);
            Paint_DrawRectangle(x, y, x + w - 1, y + h - 1, UI_COL_BAR,
                                DOT_PIXEL_1X1, DRAW_FILL_EMPTY);
            Ui::drawTextCentered(x, y + (h - Font20.Height) / 2, w,
                                 s_apps[i]->title(), &Font20,
                                 UI_COL_BAR_TX, UI_COL_TILE);
        }
    }

    // Beruehrung der Startseite auswerten
    void homeTouchDown(int16_t px, int16_t py)
    {
        for (int i = 0; i < s_app_count; i++)
        {
            int16_t x, y, w, h;
            tileRect(i, &x, &y, &w, &h);
            if (px >= x && px < x + w && py >= y && py < y + h)
            {
                Ui::gotoApp(s_apps[i]);
                return;
            }
        }
    }

    void dispatchDown(int16_t x, int16_t y)
    {
        // Statusleiste: "Menue"-Button
        if (s_current != nullptr && y < UI_STATUSBAR_H)
        {
            if (x >= LCD_WIDTH - 96)
                Ui::gotoHome();
            return;
        }
        if (s_current == nullptr)
            homeTouchDown(x, y);
        else
            s_current->onTouchDown(x, y);
    }
}

// ---------------- oeffentliche API ----------------
namespace Ui
{
    bool begin(uint8_t brightness_percent, bool boot_diagnose)
    {
        Serial.println("[Ui] LCD-Init (ST7701 + PIO/DMA-Scanout)...");
        lcd_init(brightness_percent);
        Serial.println("[Ui] LCD-Init fertig - Testbild (8 Farbbalken) aktiv");
        {
            char dbg[80];
            snprintf(dbg, sizeof(dbg),
                     "[Ui] SPI-Pin-Selbsttest (CS/SCK/SDA/RST): 0x%X (soll: 0xF)",
                     lcd_get_spi_selftest());
            Serial.println(dbg);
        }

        // Scanout-Diagnose: Programmzaehler der 4 PIO-Statemachines zweimal
        // auslesen. Aendern sich die Werte, laeuft die Bildausgabe.
        {
            uint8_t pc1[4], pc2[4];
            pio_rgb_get_pcs(pc1);
            delay(10);
            pio_rgb_get_pcs(pc2);
            char dbg[96];
            snprintf(dbg, sizeof(dbg),
                     "[Ui] SM-PCs vsync=%u/%u hsync=%u/%u de=%u/%u rgb=%u/%u %s",
                     pc1[0], pc2[0], pc1[1], pc2[1], pc1[2], pc2[2], pc1[3], pc2[3],
                     (pc1[3] != pc2[3] || pc1[2] != pc2[2]) ? "(Scanout laeuft)"
                                                            : "(rgb/de stehen!)");
            Serial.println(dbg);

            // Pin-Mapping-Diagnose: GPIO-Basis + wie viele der 16
            // Datenleitungen (GPIO24..39) tatsaechlich Pegel wechseln
            pio_rgb_debug_t pdbg;
            pio_rgb_get_debug(&pdbg);
            int active = 0;
            for (int i = 0; i < 16; i++)
                if (pdbg.active_mask & (1u << i))
                    active++;
            snprintf(dbg, sizeof(dbg),
                     "[Ui] GPIOBASE pio1=%lu pio2=%lu, Datenleitungen aktiv: %d/16 (0x%04X)",
                     (unsigned long)pdbg.gpiobase_sync,
                     (unsigned long)pdbg.gpiobase_data,
                     active, pdbg.active_mask);
            Serial.println(dbg);
            snprintf(dbg, sizeof(dbg),
                     "[Ui] Pads: OE=0x%04X ISO=0x%04X (soll: OE=0xFFFF, ISO=0x0000)",
                     pdbg.oe_mask, pdbg.iso_mask);
            Serial.println(dbg);

            if (boot_diagnose)
            {
            // Bildwiederholrate messen: Der DMA-Zaehler springt bei jedem
            // neuen Frame zurueck auf den Maximalwert
            uint32_t prev = pio_rgb_get_remaining();
            int frames = 0;
            uint32_t tm = millis();
            while (millis() - tm < 500)
            {
                uint32_t cur = pio_rgb_get_remaining();
                if (cur > prev)
                    frames++;
                prev = cur;
            }
            snprintf(dbg, sizeof(dbg),
                     "[Ui] Bildwiederholrate: ~%d Hz (soll: ~60)", frames * 2);
            Serial.println(dbg);
            }
        }

        if (boot_diagnose)
        {
        // Farbkanal-Test: Vollbild Rot -> Gruen -> Blau -> Weiss (je 1,5 s).
        // Welche Phasen auf dem Display sichtbar sind (und in welcher Farbe),
        // verraet, welche Datenleitungsgruppen das Panel erreichen:
        //   ROT   = nur GPIO35..39 (R1..R5)
        //   GRUEN = nur GPIO29..34 (G0..G5)
        //   BLAU  = nur GPIO24..28 (B1..B5)
        {
            static const struct { uint16_t col; const char *name; } phases[] = {
                {0xF800, "ROT"}, {0x07E0, "GRUEN"}, {0x001F, "BLAU"}, {0xFFFF, "WEISS"},
            };
            for (unsigned p = 0; p < 4; p++)
            {
                Serial.print("[Ui] Farbtest-Phase: ");
                Serial.println(phases[p].name);
                fillRect(0, 0, LCD_WIDTH, LCD_HEIGHT, phases[p].col);
                delay(1500);
            }
        }

        // Testbild (Farbbalken) nochmals zeigen
        {
            static const uint16_t bars[8] = {0xFFFF, 0xFFE0, 0x07FF, 0x07E0,
                                             0xF81F, 0xF800, 0x001F, 0x0000};
            for (int b = 0; b < 8; b++)
                fillRect(b * (LCD_WIDTH / 8), 0, LCD_WIDTH / 8, LCD_HEIGHT, bars[b]);
            Serial.println("[Ui] Farbtest: 8 Balken");
            delay(1200);
        }
        } // boot_diagnose

        // GUI_Paint an den Framebuffer binden (65K-Farben-Modus)
        Paint_NewImage((UBYTE *)lcd_framebuffer(), LCD_WIDTH, LCD_HEIGHT, 0, WHITE);
        Paint_SetScale(65);

        Serial.println("[Ui] Touch-Init (GT911)...");
        bool touch_ok = touch_init();
        Serial.println(touch_ok ? "[Ui] Touch gefunden" : "[Ui] Touch NICHT gefunden");

        drawHome();
        Serial.println("[Ui] Startseite gezeichnet");
        return touch_ok;
    }

    bool addApp(UiApp *app)
    {
        if (app == nullptr || s_app_count >= UI_MAX_APPS)
            return false;
        s_apps[s_app_count++] = app;
        if (s_current == nullptr)
            drawHome(); // Startseite aktualisieren, falls schon sichtbar
        return true;
    }

    void gotoHome()
    {
        if (s_current != nullptr)
        {
            s_current->onExit();
            s_current = nullptr;
        }
        drawHome();
    }

    void gotoApp(UiApp *app)
    {
        if (app == nullptr)
        {
            gotoHome();
            return;
        }
        if (s_current != nullptr)
            s_current->onExit();
        s_current = app;
        drawStatusBar(app->title(), true);
        clearContent();
        app->onEnter();
    }

    UiApp *currentApp()
    {
        return s_current;
    }

    void setScreenTimeout(uint32_t timeout_ms)
    {
        s_screen_timeout_ms = timeout_ms;
        s_last_activity_ms = millis();
    }

    uint32_t getScreenTimeout()
    {
        return s_screen_timeout_ms;
    }

    bool isScreenOff()
    {
        return s_screen_off;
    }

    void wakeScreen()
    {
        if (!s_screen_off)
            return;
        s_screen_off = false;
        lcd_set_brightness(s_saved_brightness);
        s_last_activity_ms = millis();
    }

    void screenOff()
    {
        if (s_screen_off)
            return;
        s_saved_brightness = lcd_get_brightness();
        if (s_saved_brightness == 0)
            s_saved_brightness = 60; // Notanker: nie mit 0 % aufwachen
        s_screen_off = true;
        lcd_set_brightness(0);
    }

    void noteActivity()
    {
        s_last_activity_ms = millis();
    }

    void clearContent(uint16_t color)
    {
        fillRect(0, UI_CONTENT_Y, LCD_WIDTH, UI_CONTENT_H, color);
    }

    void fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color)
    {
        if (x < 0) { w += x; x = 0; }
        if (y < 0) { h += y; y = 0; }
        if (x + w > LCD_WIDTH)  w = LCD_WIDTH - x;
        if (y + h > LCD_HEIGHT) h = LCD_HEIGHT - y;
        if (w <= 0 || h <= 0)
            return;
        uint16_t *fb = lcd_framebuffer();
        for (int16_t row = y; row < y + h; row++)
        {
            uint16_t *p = fb + (size_t)row * LCD_WIDTH + x;
            for (int16_t col = 0; col < w; col++)
                p[col] = color;
        }
    }

    void drawTextCentered(int16_t x, int16_t y, int16_t w, const char *text,
                          sFONT *font, uint16_t fg, uint16_t bg)
    {
        int16_t tw = (int16_t)(strlen(text) * font->Width);
        int16_t tx = x + (w - tw) / 2;
        if (tx < x)
            tx = x;
        // GUI_Paint-Reihenfolge: (Vordergrund, Hintergrund)
        Paint_DrawString_EN(tx, y, text, font, fg, bg);
    }

    void loop()
    {
        uint32_t now = millis();

        // ---- Touch einlesen und Ereignisse ableiten ----
        touch_read();
        touch_data_t d;
        bool pressed = touch_get(&d);

        if (pressed)
        {
            s_last_press_ms = now;
            s_last_activity_ms = now;
            int16_t x = (int16_t)d.coords[0].x;
            int16_t y = (int16_t)d.coords[0].y;
            if (!s_touching)
            {
                s_touching = true;
                s_tx = x;
                s_ty = y;
                if (s_screen_off)
                {
                    // Bildschirm aus: Beruehrung weckt nur auf und wird
                    // NICHT als Eingabe weitergereicht
                    s_wake_swallow = true;
                    wakeScreen();
                }
                else if (!s_wake_swallow)
                {
                    dispatchDown(x, y);
                }
            }
            else if (!s_wake_swallow && (x != s_tx || y != s_ty))
            {
                s_tx = x;
                s_ty = y;
                if (s_current != nullptr)
                    s_current->onTouchMove(x, y);
            }
        }
        else if (s_touching && (now - s_last_press_ms) > TOUCH_RELEASE_TIMEOUT_MS)
        {
            // GT911 liefert zwischen den Reports kurz "keine Punkte" —
            // erst nach Timeout als Loslassen werten.
            s_touching = false;
            if (s_wake_swallow)
                s_wake_swallow = false; // Weck-Tipper still beenden
            else if (s_current != nullptr)
                s_current->onTouchUp(s_tx, s_ty);
        }

        // ---- Bildschirmschoner ----
        if (s_screen_timeout_ms > 0 && !s_screen_off && !s_touching &&
            (now - s_last_activity_ms) >= s_screen_timeout_ms)
        {
            screenOff();
        }

        // ---- aktive App ticken ----
        if (s_current != nullptr)
            s_current->onTick(now);
    }
}
