# RP2350_Touch_LCD4 — Arduino-Bibliothek (deutsche Dokumentation)

*English version: [README.md](README.md) — technical bug analysis:
[docs/BUG_ANALYSIS.md](docs/BUG_ANALYSIS.md) — Lizenz: [LICENSE](LICENSE) +
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)*

LCD-Standardgerüst für das **Waveshare RP2350-Touch-LCD-4** (4″, 480×480, ST7701S-RGB-Panel, GT911-Touch) als Arduino-Sketch. Es stellt Display, Touch und eine einfache Seiten-/App-Verwaltung bereit, sodass mehrere Anwendungen auf einem gemeinsamen Grundgerüst laufen: Jede App bekommt eine Kachel im Startmenü, eine Statusleiste mit Titel und einen „Menue“-Button zum Zurückspringen.

Die hardwarenahen Teile (ST7701S-Initialisierung, PIO/DMA-RGB-Scanout, GT911, GUI_Paint-Zeichenfunktionen) sind aus dem offiziellen Waveshare-Demo-Paket portiert — die Pinbelegung ist damit verifiziert.

## Arduino-IDE einrichten

1. Boardverwalter-URL (Datei → Voreinstellungen):
   `https://github.com/earlephilhower/arduino-pico/releases/download/4.5.2/package_rp2040_index.json`
2. Im Boardverwalter „Raspberry Pi Pico“ (arduino-pico, Earle Philhower) installieren, Version ≥ 4.5.2.
3. Einstellungen unter Werkzeuge:
   - **Board:** Generic RP2350
   - **Chip Variant: RP2350B** — zwingend! Das Display hängt an GPIO 24–40, die es nur beim RP2350B gibt. Mit der Standardeinstellung „RP2350A“ kompiliert der Sketch zwar (ältere Versionen dieses Gerüsts), zeigt aber nur einen weißen Schirm mit Pixelstreifen. Der Sketch bricht deshalb jetzt mit einer Fehlermeldung ab, wenn die falsche Variante gewählt ist.
   - **Flash Size:** 16 MB
   - **CPU Speed:** 240 MHz (der Sketch setzt den Takt zusätzlich selbst)
4. Diese Bibliothek als ZIP über *Sketch → Bibliothek einbinden → .ZIP-Bibliothek hinzufügen…* installieren (oder ins `Arduino/libraries/`-Verzeichnis legen). Dann *Datei → Beispiele → RP2350_Touch_LCD4 → Minimal* oder *FullDemo* öffnen und hochladen. Beim ersten Flashen die BOOT-Taste gedrückt halten, USB anstecken, loslassen, sobald das Laufwerk `RP2350` erscheint.

Die ausführliche Boot-Diagnose ist jetzt ein Laufzeit-Parameter: `Ui::begin(helligkeit, /*boot_diagnose=*/true)`. Es sind keine weiteren Bibliotheken nötig. Das PIO-Programm liegt fertig assembliert als `pio_rgb.pio.h` bei; die Datei `pio_rgb.pio` ist nur der dokumentierende Quelltext dazu und wird beim Kompilieren nicht gebraucht.

## Aufbau

| Datei | Aufgabe |
|---|---|
| `RP2350_Touch_LCD4_Base.ino` | Setup/Loop, App-Registrierung, 6 Beispiel-Apps (Zähler, Zeichnen, Einstellungen, System-Info, Uhr, Sensor) |
| `board_pins.h` | Komplette Pinbelegung des Boards (zentral) |
| `lcd_st7701.h/.c` | Panel-Init (3-Draht-SPI) + Backlight-PWM + Scanout-Start |
| `pio_rgb.pio/.h/.c` | Kontinuierlicher RGB565-Scanout über PIO1+PIO2 und DMA |
| `bsp_i2c.h/.c` | I²C1 (GPIO 6/7) — geteilt von Touch, IMU (QMI8658) und RTC (PCF85063) |
| `bsp_qmi8658.h/.c` | IMU-Treiber (Beschleunigung/Gyroskop, Waveshare) |
| `bsp_pcf85063.h/.c` | RTC-Treiber (batteriegepufferte Echtzeituhr, Waveshare) |
| `touch_gt911.h/.cpp` | Touch-Treiber (5 Punkte, interruptgesteuert) |
| `GUI_Paint.h/.c`, `font*.c` | Zeichenfunktionen und Fonts (Waveshare) |
| `ui.h/.cpp` | App-Gerüst: Startmenü, Statusleiste, Buttons, Touch-Ereignisse |

## Eigene Anwendung hinzufügen

Von `UiApp` ableiten (die `CounterApp` im Sketch ist als Kopiervorlage kommentiert):

```cpp
class MeineApp : public UiApp {
public:
    const char *title() override { return "Meine App"; }
    void onEnter() override {
        // Inhaltsbereich (unterhalb der Statusleiste, ab y = UI_CONTENT_Y) zeichnen
        Ui::drawTextCentered(0, 200, LCD_WIDTH, "Hallo!", &Font24, UI_COL_TEXT, UI_COL_BG);
    }
    void onTick(uint32_t now) override { /* zyklische Updates */ }
    void onTouchDown(int16_t x, int16_t y) override { /* Eingaben */ }
};

MeineApp meineApp;
// in setup():
Ui::addApp(&meineApp);
```

Mehr braucht es nicht — die Kachel im Startmenü, Statusleiste und Navigation übernimmt das Gerüst. Ein Bildschirmschoner ist eingebaut: `Ui::setScreenTimeout(60 * 1000)` in `setup()` schaltet das Backlight nach 60 s ohne Berührung ab; die nächste Berührung weckt wieder auf, ohne versehentlich einen Button auszulösen (`0` = nie abschalten). Gezeichnet wird direkt in den Framebuffer, wahlweise mit den `GUI_Paint`-Funktionen (`Paint_DrawString_EN`, `Paint_DrawCircle`, …) oder `Ui::fillRect` für Flächen.

## Diagnose

Die ausführliche Boot-Diagnose (Farbtest Rot/Grün/Blau/Weiß + Bildwiederholraten-Messung, ~7 s) ist über `UI_BOOT_DIAGNOSE` in `board_pins.h` schaltbar und ab v8 standardmäßig **aus** (Schnellstart). Die schnellen Selbsttests (SPI-Pins, Statemachines, Pads) und alle seriellen Statusmeldungen laufen immer. Bei Anzeigeproblemen `UI_BOOT_DIAGNOSE` auf `1` setzen.

Mit eingeschalteter Diagnose passiert beim Start Folgendes, daran lässt sich ein Problem eingrenzen:

1. **Testbild:** Direkt nach der Display-Initialisierung zeigt das Gerüst für ca. 1 Sekunde **8 senkrechte Farbbalken** (weiß/gelb/cyan/grün/magenta/rot/blau/schwarz). Sind die Balken zu sehen, funktioniert der komplette Anzeigepfad (Panel-Init, PIO, DMA, Framebuffer).
2. Danach erscheint die **Startseite** mit Kacheln.

Fehlerbilder:

- **Weißer Schirm, keine Balken** → RGB-Scanout läuft nicht. Häufigste Ursache: Chip Variant nicht „RP2350B“ (siehe oben) oder CPU-Takt-Problem.
- **Balken bleiben stehen, keine Startseite** → Programm hängt nach der Display-Init; serielle Ausgabe prüfen.
- **„Wenig Speicher verfügbar“-Warnung der IDE** → normal und unkritisch: Der Framebuffer belegt konstruktionsbedingt 450 KB von 520 KB RAM. Solange das Kompilieren durchläuft, ist alles in Ordnung.

Der Sketch meldet jeden Startschritt über den **seriellen Monitor (115200 Baud)**: CPU-Takt, LCD-Init, Touch gefunden/nicht gefunden, Startseite aktiv. Zusätzlich wird der Zustand der vier PIO-Statemachines ausgegeben („SM-PCs … Scanout laeuft“) — daran ist direkt ablesbar, ob die Bildausgabe aktiv ist.

## Technische Hinweise

- **Framebuffer:** 480×480×RGB565 = 450 KB, statisch im SRAM. Das RP2350-RAM (520 KB) ist damit fast voll — große zusätzliche Puffer/Arrays sparsam einsetzen; bei „region RAM overflowed“ eigene Puffer verkleinern oder in den Flash (`const`/PROGMEM) legen.
- **Scanout:** Läuft nach `Ui::begin()` vollautomatisch per PIO+DMA im Hintergrund; es gibt kein `flush()` — jede Änderung am Framebuffer ist sofort sichtbar. (Kein Vsync/Doppelpuffer, bei großflächigen Animationen ist leichtes Tearing möglich.) Abweichend vom Waveshare-Original arbeitet die DMA als selbstlaufende Endloskette aus zwei verketteten Kanälen — komplett ohne Interrupts und CPU-Beteiligung; das IRQ-basierte Block-Nachladen des Originals lief unter dem arduino-pico-Core nicht zuverlässig.
- **CPU-Takt:** Der Sketch setzt wie das Waveshare-Demo 240 MHz — für den 16-MHz-Pixeltakt-Scanout bitte beibehalten.
- **Belegt sind:** PIO1 + PIO2 (vier Statemachines), zwei DMA-Kanäle, PWM-Slice von GPIO 40 (Backlight), I²C1, GPIO 2/3/16–41. PIO0, alle Interrupts sowie SPI/UART/I²C0 bleiben für eigene Anwendungen frei.
- **Weitere Peripherie des Boards** (Pins in `board_pins.h`): QMI8658-IMU und PCF85063-RTC am selben I²C-Bus (`bsp_i2c.h`-Funktionen nutzbar), SD-Karte (SDIO GP8–13), CAN über XL2515 (SPI), RS485 (UART0 GP0/GP1), Summer (GP45).
- **Bugfix gegenüber dem Original:** `Paint_SetPixel` prüfte die Grenzen mit `>` statt `>=` — bei Koordinate 480 schrieb das Original außerhalb des Framebuffers. Hier korrigiert; zusätzlich gibt es `Ui::fillRect` als sichere, schnelle Flächenfüllung.
- Der Touch-Controller meldet zwischen zwei Reports kurz „keine Berührung“; das Gerüst wertet Loslassen deshalb erst nach 60 ms ohne Kontakt (`ui.cpp`).

## Versionshistorie (Auszug)

- **1.0.1** — Bugfix: `Paint_DrawString_EN` vertauschte intern Vorder- und Hintergrundfarbe (Waveshare-Original) — Button-/Titeltexte waren dadurch unsichtbar. Jetzt korrekt.
- **1.0.0** — Umbau zur Arduino-Bibliothek (src/, examples/, library.properties); Boot-Diagnose als Laufzeit-Parameter von `Ui::begin()`
- **v10** — Display-Timeout in der Einstellungen-App wählbar (Aus/15 s/30 s/1/2/5/10 min); Helligkeit + Timeout werden im Flash gespeichert (EEPROM-Emulation) und beim Start wiederhergestellt
- **v9** — Bildschirmschoner: `Ui::setScreenTimeout(ms)` schaltet das Backlight nach Inaktivität ab; Berührung weckt auf (Weck-Tipper wird verschluckt). Dazu `Ui::wakeScreen()/screenOff()/isScreenOff()/noteActivity()`
- **v8** — IMU-App (QMI8658) und Uhr-App (PCF85063) hinzugefügt; Boot-Diagnose per `UI_BOOT_DIAGNOSE` schaltbar (Standard: aus)
- **v7** — Kern-Fix: `mov x, y [16]` im PIO-rgb-Programm (DE-Synchronizer-Race; per Binäranalyse aus der Original-Firmware rekonstruiert — im veröffentlichten Waveshare-Quelltext fehlt diese Verzögerung!)
- v6 — RP2350-Pad-Freischaltung (ISO/OD) für alle LCD-Pins, SPI-Pin-Selbsttest
- v5 — explizite PIO-Pinregister-Programmierung (GPIOBASE, PINCTRL, Pindirs)
- v4 — DMA-Scanout als interruptfreie Endloskette (statt DMA-IRQ-Nachladen)
- v3 — Chip-Variant-Guard, Farbbalken-Testbild, serielle Diagnose
- v2 — pio_rgb.pio.h fertig assembliert beigelegt
- v1 — Erstversion

## Quellen / Lizenz

Display-/Touch-Treiber, PIO-Programm, GUI_Paint und Fonts basieren auf dem offiziellen Waveshare-Demo-Paket zum RP2350-Touch-LCD-4 (Wiki: waveshare.com/wiki/RP2350-Touch-LCD-4). Gerüst-Code (`ui.*`, Beispiel-Apps): frei verwendbar.
