/**
 * FullDemo — Vollstaendiges Beispiel der RP2350_Touch_LCD4-Bibliothek
 * (Waveshare RP2350-Touch-LCD-4, 480x480, ST7701S + GT911)
 *
 * Version: v10
 *   (massgeblich ist SKETCH_VERSION in board_pins.h — bei Aenderungen
 *   bitte beide Stellen aktualisieren; Historie im README)
 *
 * Lizenz: MIT (eigener Code) + Fremdanteile, siehe LICENSE und
 * THIRD_PARTY_NOTICES.md im Repository.
 *
 * Arduino-IDE-Einstellungen (arduino-pico-Core von Earle Philhower, >= 4.5.2):
 *   Werkzeuge -> Board:        "Generic RP2350"
 *   Werkzeuge -> Chip Variant: "RP2350B" (wichtig! GPIO > 31 werden benutzt)
 *   Werkzeuge -> Flash Size:   16 MB
 *   Werkzeuge -> CPU Speed:    240 MHz (wird zusaetzlich im Code gesetzt)
 *
 * Aufbau des Gerüsts:
 *   board_pins.h   — komplette Pinbelegung des Boards
 *   lcd_st7701.c   — Display-Init + RGB-Scanout (PIO1/PIO2 + DMA)
 *   touch_gt911.cpp— Touch-Controller (I2C, Interrupt)
 *   GUI_Paint.c    — Zeichenfunktionen (Waveshare, RGB565-Framebuffer)
 *   ui.cpp         — Seiten-/App-Verwaltung, Startmenue, Statusleiste
 *
 * Eigene Anwendung hinzufuegen:
 *   1. Klasse von UiApp ableiten (siehe CounterApp als Kopiervorlage)
 *   2. Instanz anlegen und in setup() mit Ui::addApp(&meineApp) registrieren
 *   -> Die App erscheint automatisch als Kachel auf der Startseite.
 */
#include <RP2350_Touch_LCD4.h>
#include "hardware/clocks.h"
#include <EEPROM.h>         // Einstellungen dauerhaft speichern (Flash)
#include <time.h>

// ============================================================
// Dauerhafte Einstellungen (Helligkeit + Display-Timeout)
// ============================================================
// Auswahlstufen fuer "Display aus nach ..." (0 = nie)
static const uint32_t TIMEOUT_PRESETS_S[] = {0, 15, 30, 60, 120, 300, 600};
static const char *TIMEOUT_LABELS[] = {"Aus", "15 s", "30 s", "1 min", "2 min", "5 min", "10 min"};
static const int TIMEOUT_COUNT = 7;

struct PersistSettings
{
    uint32_t magic;      // Gueltigkeitskennung
    uint8_t brightness;  // 10..100 %
    uint8_t timeout_idx; // Index in TIMEOUT_PRESETS_S
};
static PersistSettings g_settings;
#define SETTINGS_MAGIC 0x4C344331u // "L4C1"

static void settings_load()
{
    EEPROM.begin(64);
    EEPROM.get(0, g_settings);
    if (g_settings.magic != SETTINGS_MAGIC ||
        g_settings.brightness < 10 || g_settings.brightness > 100 ||
        g_settings.timeout_idx >= TIMEOUT_COUNT)
    {
        g_settings.magic = SETTINGS_MAGIC;
        g_settings.brightness = 60;
        g_settings.timeout_idx = 3; // Standard: 1 min
    }
}

static void settings_save()
{
    EEPROM.put(0, g_settings);
    EEPROM.commit();
}

static void settings_apply_timeout()
{
    Ui::setScreenTimeout(TIMEOUT_PRESETS_S[g_settings.timeout_idx] * 1000UL);
}

// ============================================================
// Schutz gegen falsche Board-Einstellung:
// Das Display haengt an GPIO 24..40 — die gibt es nur beim RP2350B.
// Bei falscher Chip-Variante kompiliert der Sketch sonst durch,
// zeigt aber genau das Fehlerbild "weisser Schirm mit Pixelstreifen".
// ============================================================
#if defined(PICO_RP2350A) && (PICO_RP2350A == 1)
#error "Falsche Chip-Variante! Werkzeuge -> Chip Variant -> 'RP2350B' waehlen (Board: Generic RP2350)."
#endif
#if defined(NUM_BANK0_GPIOS) && (NUM_BANK0_GPIOS < 48)
#error "Dieses Board braucht 48 GPIOs (RP2350B). Werkzeuge -> Chip Variant -> 'RP2350B' waehlen."
#endif

// ============================================================
// CPU-Takt wie im Waveshare-Demo auf 240 MHz setzen
// ============================================================
static void set_cpu_clock(uint32_t freq_mhz)
{
    set_sys_clock_khz(freq_mhz * 1000, true);
    clock_configure(clk_peri, 0,
                    CLOCKS_CLK_PERI_CTRL_AUXSRC_VALUE_CLKSRC_PLL_SYS,
                    freq_mhz * 1000 * 1000,
                    freq_mhz * 1000 * 1000);
}

// ============================================================
// App 1: Zaehler — KOPIERVORLAGE fuer eigene Anwendungen
// ============================================================
class CounterApp : public UiApp
{
    int value = 0;
    UiButton btnMinus = {60, 300, 140, 90, "-", &Font24, UI_COL_TILE, UI_COL_BAR_TX};
    UiButton btnPlus  = {280, 300, 140, 90, "+", &Font24, UI_COL_TILE, UI_COL_BAR_TX};

    void drawValue()
    {
        char buf[16];
        snprintf(buf, sizeof(buf), "%d", value);
        // Wertfeld leeren und neu schreiben
        Ui::fillRect(90, 150, 300, 70, UI_COL_BG);
        Ui::drawTextCentered(90, 170, 300, buf, &Font24, UI_COL_TEXT, UI_COL_BG);
    }

public:
    const char *title() override { return "Zaehler"; }

    void onEnter() override
    {
        Ui::drawTextCentered(0, 90, LCD_WIDTH, "Beispiel-App: Zaehler",
                             &Font20, UI_COL_MUTED, UI_COL_BG);
        btnMinus.draw();
        btnPlus.draw();
        drawValue();
    }

    void onTouchDown(int16_t x, int16_t y) override
    {
        if (btnMinus.contains(x, y)) { value--; btnMinus.draw(true); drawValue(); }
        if (btnPlus.contains(x, y))  { value++; btnPlus.draw(true);  drawValue(); }
    }

    void onTouchUp(int16_t x, int16_t y) override
    {
        (void)x; (void)y;
        btnMinus.draw();
        btnPlus.draw();
    }
};

// ============================================================
// App 2: Zeichnen — zeigt Touch-Move-Ereignisse (Malflaeche)
// ============================================================
class PaintApp : public UiApp
{
    static constexpr int16_t AREA_Y = UI_CONTENT_Y + 60; // Malbereich unterhalb der Palette
    uint16_t color = BLACK;
    int16_t last_x = -1, last_y = -1;
    UiButton btnClear = {LCD_WIDTH - 110, UI_CONTENT_Y + 10, 96, 40, "Neu", &Font16, UI_COL_WARN, UI_COL_BAR_TX};

    void drawPalette()
    {
        const uint16_t cols[4] = {BLACK, RED, UI_COL_TILE, UI_COL_OK};
        for (int i = 0; i < 4; i++)
        {
            int16_t x = 14 + i * 56;
            Ui::fillRect(x, UI_CONTENT_Y + 10, 44, 40, cols[i]);
            if (cols[i] == color)
                Paint_DrawRectangle(x - 3, UI_CONTENT_Y + 7, x + 47, UI_CONTENT_Y + 53,
                                    UI_COL_BAR, DOT_PIXEL_2X2, DRAW_FILL_EMPTY);
        }
        btnClear.draw();
    }

    void clearCanvas()
    {
        Ui::fillRect(0, AREA_Y, LCD_WIDTH, LCD_HEIGHT - AREA_Y, WHITE);
    }

public:
    const char *title() override { return "Zeichnen"; }

    void onEnter() override
    {
        drawPalette();
        clearCanvas();
    }

    void onTouchDown(int16_t x, int16_t y) override
    {
        if (btnClear.contains(x, y)) { clearCanvas(); return; }

        // Farbauswahl?
        if (y < AREA_Y)
        {
            const uint16_t cols[4] = {BLACK, RED, UI_COL_TILE, UI_COL_OK};
            for (int i = 0; i < 4; i++)
            {
                int16_t px = 14 + i * 56;
                if (x >= px && x <= px + 44) { color = cols[i]; drawPalette(); }
            }
            return;
        }
        last_x = x;
        last_y = y;
        Paint_DrawPoint(x, y, color, DOT_PIXEL_3X3, DOT_FILL_AROUND);
    }

    void onTouchMove(int16_t x, int16_t y) override
    {
        if (y < AREA_Y || last_x < 0)
            return;
        Paint_DrawLine(last_x, last_y, x, y, color, DOT_PIXEL_3X3, LINE_STYLE_SOLID);
        last_x = x;
        last_y = y;
    }

    void onTouchUp(int16_t x, int16_t y) override
    {
        (void)x; (void)y;
        last_x = last_y = -1;
    }
};

// ============================================================
// App 3: Einstellungen — Helligkeit + Display-Abschaltung (persistent)
// ============================================================
class SettingsApp : public UiApp
{
    UiButton btnDim     = {60, UI_CONTENT_Y + 120, 140, 64, "-10%", &Font20, UI_COL_TILE, UI_COL_BAR_TX};
    UiButton btnBright  = {280, UI_CONTENT_Y + 120, 140, 64, "+10%", &Font20, UI_COL_TILE, UI_COL_BAR_TX};
    UiButton btnToPrev  = {60, UI_CONTENT_Y + 310, 100, 64, "<", &Font24, UI_COL_TILE, UI_COL_BAR_TX};
    UiButton btnToNext  = {320, UI_CONTENT_Y + 310, 100, 64, ">", &Font24, UI_COL_TILE, UI_COL_BAR_TX};

    void drawBrightness()
    {
        uint8_t b = lcd_get_brightness();
        char buf[24];
        snprintf(buf, sizeof(buf), "Helligkeit: %3d%%", b);
        Ui::fillRect(60, UI_CONTENT_Y + 20, 360, 30, UI_COL_BG);
        Ui::drawTextCentered(0, UI_CONTENT_Y + 22, LCD_WIDTH, buf, &Font20, UI_COL_TEXT, UI_COL_BG);

        // Balken
        Ui::fillRect(60, UI_CONTENT_Y + 60, 360, 30, WHITE);
        Paint_DrawRectangle(60, UI_CONTENT_Y + 60, 419, UI_CONTENT_Y + 89,
                            UI_COL_BAR, DOT_PIXEL_1X1, DRAW_FILL_EMPTY);
        int16_t fill_w = (int32_t)356 * b / 100;
        if (fill_w > 0)
            Ui::fillRect(62, UI_CONTENT_Y + 62, fill_w, 26, UI_COL_TILE);
    }

    void drawTimeout()
    {
        Ui::drawTextCentered(0, UI_CONTENT_Y + 240, LCD_WIDTH, "Display aus nach:",
                             &Font20, UI_COL_MUTED, UI_COL_BG);
        Ui::fillRect(170, UI_CONTENT_Y + 322, 140, 40, UI_COL_BG);
        Ui::drawTextCentered(170, UI_CONTENT_Y + 328, 140,
                             TIMEOUT_LABELS[g_settings.timeout_idx],
                             &Font20, UI_COL_TEXT, UI_COL_BG);
    }

    void adjustBrightness(int delta)
    {
        int b = (int)lcd_get_brightness() + delta;
        if (b < 10) b = 10;   // nie ganz dunkel — Bedienbarkeit erhalten
        if (b > 100) b = 100;
        lcd_set_brightness((uint8_t)b);
        g_settings.brightness = (uint8_t)b;
        settings_save();
        drawBrightness();
    }

    void adjustTimeout(int dir)
    {
        g_settings.timeout_idx = (uint8_t)((g_settings.timeout_idx + TIMEOUT_COUNT + dir) % TIMEOUT_COUNT);
        settings_apply_timeout();
        settings_save();
        drawTimeout();
    }

public:
    const char *title() override { return "Einstellungen"; }

    void onEnter() override
    {
        drawBrightness();
        btnDim.draw();
        btnBright.draw();
        drawTimeout();
        btnToPrev.draw();
        btnToNext.draw();
    }

    void onTouchDown(int16_t x, int16_t y) override
    {
        if (btnDim.contains(x, y))    { btnDim.draw(true);    adjustBrightness(-10); }
        if (btnBright.contains(x, y)) { btnBright.draw(true); adjustBrightness(+10); }
        if (btnToPrev.contains(x, y)) { btnToPrev.draw(true); adjustTimeout(-1); }
        if (btnToNext.contains(x, y)) { btnToNext.draw(true); adjustTimeout(+1); }
    }

    void onTouchUp(int16_t x, int16_t y) override
    {
        (void)x; (void)y;
        btnDim.draw();
        btnBright.draw();
        btnToPrev.draw();
        btnToNext.draw();
    }
};

// ============================================================
// App 4: System-Info — zeigt zyklische Aktualisierung (onTick)
// ============================================================
class InfoApp : public UiApp
{
    uint32_t last_update = 0;

    void drawLine(int row, const char *label, const char *value)
    {
        int16_t y = UI_CONTENT_Y + 30 + row * 44;
        Paint_DrawString_EN(30, y, label, &Font20, UI_COL_MUTED, UI_COL_BG);
        Ui::fillRect(240, y, 230, Font20.Height, UI_COL_BG);
        Paint_DrawString_EN(240, y, value, &Font20, UI_COL_TEXT, UI_COL_BG);
    }

    void refresh()
    {
        char buf[32];

        snprintf(buf, sizeof(buf), "%lu MHz", clock_get_hz(clk_sys) / 1000000UL);
        drawLine(0, "CPU-Takt:", buf);

        snprintf(buf, sizeof(buf), "%lu KB", (unsigned long)(rp2040.getFreeHeap() / 1024));
        drawLine(1, "Freier Heap:", buf);

        unsigned long s = millis() / 1000UL;
        snprintf(buf, sizeof(buf), "%lu:%02lu:%02lu", s / 3600UL, (s / 60UL) % 60UL, s % 60UL);
        drawLine(2, "Laufzeit:", buf);

        touch_data_t d;
        int points = touch_get(&d) ? d.points : 0;
        snprintf(buf, sizeof(buf), "%d Punkt(e)", points);
        drawLine(3, "Touch:", buf);

        snprintf(buf, sizeof(buf), "%dx%d RGB565", LCD_WIDTH, LCD_HEIGHT);
        drawLine(4, "Display:", buf);

        drawLine(5, "Version:", SKETCH_VERSION);
    }

public:
    const char *title() override { return "System-Info"; }

    void onEnter() override
    {
        refresh();
        last_update = millis();
    }

    void onTick(uint32_t now) override
    {
        if (now - last_update >= 500) // alle 500 ms aktualisieren
        {
            last_update = now;
            refresh();
        }
    }
};


// ============================================================
// App 5: Uhr — Echtzeituhr mit PCF85063 (Batterie-gepuffert)
// ============================================================
class ClockApp : public UiApp
{
    struct tm now;
    int last_sec = -1;
    UiButton btnHour = {60, 330, 140, 70, "+Std", &Font20, UI_COL_TILE, UI_COL_BAR_TX};
    UiButton btnMin  = {280, 330, 140, 70, "+Min", &Font20, UI_COL_TILE, UI_COL_BAR_TX};

    void drawTime()
    {
        char buf[24];
        snprintf(buf, sizeof(buf), "%02d:%02d:%02d", now.tm_hour, now.tm_min, now.tm_sec);
        Ui::fillRect(90, 130, 300, 40, UI_COL_BG);
        Ui::drawTextCentered(0, 135, LCD_WIDTH, buf, &Font24, UI_COL_TEXT, UI_COL_BG);

        static const char *wd[7] = {"So", "Mo", "Di", "Mi", "Do", "Fr", "Sa"};
        snprintf(buf, sizeof(buf), "%s %02d.%02d.%04d", wd[now.tm_wday % 7],
                 now.tm_mday, now.tm_mon + 1, now.tm_year + 1900);
        Ui::fillRect(90, 190, 300, 30, UI_COL_BG);
        Ui::drawTextCentered(0, 195, LCD_WIDTH, buf, &Font20, UI_COL_MUTED, UI_COL_BG);
    }

    void adjust(int dh, int dm)
    {
        bsp_pcf85063_get_time(&now);
        now.tm_hour = (now.tm_hour + dh) % 24;
        now.tm_min = (now.tm_min + dm) % 60;
        bsp_pcf85063_set_time(&now);
        drawTime();
    }

public:
    const char *title() override { return "Uhr"; }

    void onEnter() override
    {
        bsp_pcf85063_get_time(&now);
        // RTC noch nie gestellt? (Jahr unplausibel) -> Startwert setzen
        if (now.tm_year < 120 || now.tm_year > 199)
        {
            now.tm_year = 2026 - 1900;
            now.tm_mon = 0;
            now.tm_mday = 1;
            now.tm_wday = 4;
            now.tm_hour = 12;
            now.tm_min = 0;
            now.tm_sec = 0;
            bsp_pcf85063_set_time(&now);
        }
        Ui::drawTextCentered(0, 80, LCD_WIDTH, "PCF85063-Echtzeituhr",
                             &Font20, UI_COL_MUTED, UI_COL_BG);
        btnHour.draw();
        btnMin.draw();
        last_sec = -1;
        drawTime();
    }

    void onTick(uint32_t now_ms) override
    {
        static uint32_t last_poll = 0;
        if (now_ms - last_poll < 200)
            return;
        last_poll = now_ms;
        bsp_pcf85063_get_time(&now);
        if (now.tm_sec != last_sec)
        {
            last_sec = now.tm_sec;
            drawTime();
        }
    }

    void onTouchDown(int16_t x, int16_t y) override
    {
        if (btnHour.contains(x, y)) { btnHour.draw(true); adjust(1, 0); }
        if (btnMin.contains(x, y))  { btnMin.draw(true);  adjust(0, 1); }
    }

    void onTouchUp(int16_t x, int16_t y) override
    {
        (void)x; (void)y;
        btnHour.draw();
        btnMin.draw();
    }
};

// ============================================================
// App 6: Sensor — QMI8658-IMU (Beschleunigung + Gyroskop)
// ============================================================
class SensorApp : public UiApp
{
    bool imu_ok = false;
    bool imu_tried = false;
    uint32_t last_update = 0;

    void drawValue(int row, const char *label, float value, const char *unit)
    {
        int16_t y = UI_CONTENT_Y + 30 + row * 42;
        char buf[28];
        Paint_DrawString_EN(30, y, label, &Font20, UI_COL_MUTED, UI_COL_BG);
        snprintf(buf, sizeof(buf), "%9.1f %s", (double)value, unit);
        Ui::fillRect(180, y, 280, Font20.Height, UI_COL_BG);
        Paint_DrawString_EN(180, y, buf, &Font20, UI_COL_TEXT, UI_COL_BG);
    }

public:
    const char *title() override { return "Sensor"; }

    void onEnter() override
    {
        if (!imu_tried)
        {
            imu_tried = true;
            imu_ok = (bsp_qmi8658_init() == 1); // sucht Adressen 0x6A/0x6B
        }
        if (!imu_ok)
        {
            Ui::drawTextCentered(0, 200, LCD_WIDTH, "QMI8658 nicht gefunden!",
                                 &Font20, UI_COL_WARN, UI_COL_BG);
            return;
        }
        Ui::drawTextCentered(0, UI_CONTENT_Y + 300, LCD_WIDTH,
                             "QMI8658: Beschleunigung / Drehrate",
                             &Font16, UI_COL_MUTED, UI_COL_BG);
        last_update = 0;
    }

    void onTick(uint32_t now_ms) override
    {
        if (!imu_ok || now_ms - last_update < 100)
            return;
        last_update = now_ms;

        float acc[3], gyro[3];
        bsp_qmi8658_read_acc_xyz(acc);   // mg
        bsp_qmi8658_read_gyro_xyz(gyro); // Grad/s
        drawValue(0, "Acc X:", acc[0], "mg ");
        drawValue(1, "Acc Y:", acc[1], "mg ");
        drawValue(2, "Acc Z:", acc[2], "mg ");
        drawValue(3, "Gyro X:", gyro[0], "dps");
        drawValue(4, "Gyro Y:", gyro[1], "dps");
        drawValue(5, "Gyro Z:", gyro[2], "dps");
    }
};

// ============================================================
// Instanzen + Setup/Loop
// ============================================================
CounterApp appCounter;
PaintApp appPaint;
SettingsApp appSettings;
InfoApp appInfo;
ClockApp appClock;
SensorApp appSensor;

void setup()
{
    Serial.begin(115200);
    // Bis zu 2 s auf den seriellen Monitor warten (nur fuer Diagnose,
    // blockiert nicht, wenn keiner geoeffnet ist)
    uint32_t t0 = millis();
    while (!Serial && (millis() - t0) < 2000)
        delay(10);

    Serial.println("\n[Setup] Start - RP2350_Touch_LCD4_Base " SKETCH_VERSION);

    set_cpu_clock(240); // wie im Waveshare-Demo (PIO-Scanout braucht Reserve)
    Serial.print("[Setup] CPU-Takt: ");
    Serial.print(clock_get_hz(clk_sys) / 1000000UL);
    Serial.println(" MHz");

    settings_load(); // gespeicherte Helligkeit + Timeout aus dem Flash

    // Zweiter Parameter true = ausfuehrliche Boot-Diagnose (Farbtest, ~7 s)
    bool touch_ok = Ui::begin(g_settings.brightness, false);
    if (!touch_ok)
        Serial.println("[Setup] WARNUNG: GT911-Touchcontroller nicht gefunden!");

    Ui::addApp(&appCounter);
    Ui::addApp(&appPaint);
    Ui::addApp(&appSettings);
    Ui::addApp(&appInfo);
    Ui::addApp(&appClock);
    Ui::addApp(&appSensor);

    bsp_pcf85063_init(); // RTC-Oszillator pruefen (I2C ist durch Touch-Init bereit)

    // Display-Abschaltung gemaess gespeicherter Einstellung aktivieren
    // (aenderbar in der Einstellungen-App; Beruehrung weckt wieder auf)
    settings_apply_timeout();
    Serial.println("[Setup] Fertig - Startseite aktiv");
}

void loop()
{
    Ui::loop();
    delay(5); // ~200 Hz Ereignisschleife, Touch bleibt reaktionsschnell
}
