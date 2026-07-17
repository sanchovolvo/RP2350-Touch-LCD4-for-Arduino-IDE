/**
 * Minimal — kleinstes Beispiel der RP2350_Touch_LCD4-Bibliothek
 *
 * Board-Einstellungen (arduino-pico-Core >= 4.5.2):
 *   Board "Generic RP2350", Chip Variant "RP2350B" (!),
 *   Flash 16 MB, CPU Speed 240 MHz
 */
#include <RP2350_Touch_LCD4.h>
#include "hardware/clocks.h"

class HalloApp : public UiApp
{
    int taps = 0;

public:
    const char *title() override { return "Hallo"; }

    void onEnter() override
    {
        Ui::drawTextCentered(0, 200, LCD_WIDTH, "Hallo Welt!",
                             &Font24, UI_COL_TEXT, UI_COL_BG);
        Ui::drawTextCentered(0, 260, LCD_WIDTH, "(Bildschirm antippen)",
                             &Font16, UI_COL_MUTED, UI_COL_BG);
    }

    void onTouchDown(int16_t x, int16_t y) override
    {
        (void)x; (void)y;
        char buf[24];
        snprintf(buf, sizeof(buf), "%d Tipper", ++taps);
        Ui::fillRect(140, 320, 200, 30, UI_COL_BG);
        Ui::drawTextCentered(0, 322, LCD_WIDTH, buf, &Font20, UI_COL_TILE, UI_COL_BG);
    }
};

HalloApp halloApp;

void setup()
{
    Serial.begin(115200);

    // 240 MHz wie das Waveshare-Demo (fuer den 16-MHz-Pixeltakt noetig)
    set_sys_clock_khz(240000, true);
    clock_configure(clk_peri, 0,
                    CLOCKS_CLK_PERI_CTRL_AUXSRC_VALUE_CLKSRC_PLL_SYS,
                    240000000, 240000000);

    Ui::begin(60);          // Display + Touch + Startseite, 60 % Helligkeit
    Ui::addApp(&halloApp);  // erscheint als Kachel auf der Startseite
}

void loop()
{
    Ui::loop();
    delay(5);
}
