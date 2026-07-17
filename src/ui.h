/**
 * ui.h — Leichtgewichtiges Mehrseiten-GUI-Gerüst
 *
 * Konzept:
 *  - Jede Anwendung ("App") erbt von UiApp und implementiert title(),
 *    onEnter() (Vollbild zeichnen) sowie optional Touch-/Tick-Callbacks.
 *  - Ui::addApp() registriert die App; die Startseite zeigt automatisch
 *    ein Kachelmenue aller Apps.
 *  - Statusleiste oben: Titel links, "Menue"-Button rechts (zurueck zur
 *    Startseite).
 *  - Gezeichnet wird direkt in den Framebuffer mit den GUI_Paint-
 *    Funktionen (Paint_DrawString_EN, Paint_DrawRectangle, ...).
 *
 * Koordinaten: Vollbild 480x480. Der Inhaltsbereich einer App beginnt
 * bei y = UI_CONTENT_Y (unterhalb der Statusleiste).
 */
#ifndef __UI_H__
#define __UI_H__

#include <Arduino.h>
#include "board_pins.h"
#include "lcd_st7701.h"
#include "touch_gt911.h"
#include "GUI_Paint.h"

// ---------------- Layout ----------------
#define UI_STATUSBAR_H  44
#define UI_CONTENT_Y    UI_STATUSBAR_H
#define UI_CONTENT_H    (LCD_HEIGHT - UI_STATUSBAR_H)
#define UI_MAX_APPS     8

// ---------------- Farben (RGB565) ----------------
#define UI_COL_BG       0xEF7E  // Hellgrau (Hintergrund)
#define UI_COL_BAR      0x2188  // Dunkles Blaugrau (Statusleiste)
#define UI_COL_BAR_TX   0xFFFF  // Text Statusleiste
#define UI_COL_TILE     0x2B1D  // Blau (Kacheln/Buttons)
#define UI_COL_TILE_PR  0x19D6  // Blau gedrueckt
#define UI_COL_TEXT     0x1947  // Dunkler Text
#define UI_COL_MUTED    0x7C33  // Grauer Text
#define UI_COL_OK       0x2589  // Gruen
#define UI_COL_WARN     0xD3A6  // Rot

// ---------------- App-Basisklasse ----------------
class UiApp
{
public:
    virtual ~UiApp() {}

    // Name der App (erscheint auf der Kachel und in der Statusleiste)
    virtual const char *title() = 0;

    // Wird beim Oeffnen aufgerufen: kompletten Inhaltsbereich zeichnen.
    // (Statusleiste zeichnet das Gerüst selbst.)
    virtual void onEnter() {}

    // Wird beim Verlassen aufgerufen (Ressourcen freigeben o. ae.)
    virtual void onExit() {}

    // Wird bei jedem Durchlauf aufgerufen (now = millis()).
    // Eigene Refresh-Intervalle selbst verwalten.
    virtual void onTick(uint32_t now) { (void)now; }

    // Touch-Ereignisse (Bildschirmkoordinaten)
    virtual void onTouchDown(int16_t x, int16_t y) { (void)x; (void)y; }
    virtual void onTouchMove(int16_t x, int16_t y) { (void)x; (void)y; }
    virtual void onTouchUp(int16_t x, int16_t y)   { (void)x; (void)y; }
};

// ---------------- Einfacher Button ----------------
struct UiButton
{
    int16_t x, y, w, h;
    const char *label;
    sFONT *font;
    uint16_t bg;
    uint16_t fg;

    void draw(bool pressed = false) const;
    bool contains(int16_t px, int16_t py) const;
};

// ---------------- Gerüst-API ----------------
namespace Ui
{
    // Initialisiert Display, Touch und Startseite.
    // boot_diagnose = true: ausfuehrliche Startdiagnose (Farbtest
    // Rot/Gruen/Blau/Weiss + Bildwiederholraten-Messung, ~7 s).
    // Rueckgabe false: Touch-Controller nicht gefunden (Display laeuft trotzdem).
    bool begin(uint8_t brightness_percent = 60, bool boot_diagnose = false);

    // App registrieren (vor oder nach begin()); max. UI_MAX_APPS.
    bool addApp(UiApp *app);

    // Zyklisch aus loop() aufrufen: Touch einlesen, Ereignisse verteilen,
    // aktive App ticken.
    void loop();

    // Navigation
    void gotoHome();
    void gotoApp(UiApp *app);
    UiApp *currentApp(); // nullptr = Startseite

    // ---------------- Bildschirmschoner ----------------
    // Nach timeout_ms ohne Beruehrung wird das Backlight abgeschaltet;
    // die naechste Beruehrung weckt den Bildschirm wieder auf (dieser
    // Weck-Tipper wird NICHT an die App weitergereicht).
    // 0 = nie abschalten (Standard).
    void setScreenTimeout(uint32_t timeout_ms);
    uint32_t getScreenTimeout();

    // true, solange der Bildschirm abgeschaltet ist
    bool isScreenOff();

    // Bildschirm sofort aufwecken bzw. sofort abschalten
    void wakeScreen();
    void screenOff();

    // Timeout-Zaehler manuell zuruecksetzen (z. B. wenn eine App durch
    // eigene Ereignisse "Aktivitaet" hat, die kein Touch ist)
    void noteActivity();

    // Zeichenhilfen
    void clearContent(uint16_t color = UI_COL_BG); // Inhaltsbereich fuellen

    // Schnelle, gegen Pufferueberlauf abgesicherte Rechteckfuellung.
    // Fuer Flaechenfuellungen diese Funktion statt Paint_DrawRectangle
    // verwenden (GUI_Paint schreibt bei Endkoordinate 480 ueber den Rand).
    void fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color);

    void drawTextCentered(int16_t x, int16_t y, int16_t w, const char *text,
                          sFONT *font, uint16_t fg, uint16_t bg);
}

#endif
