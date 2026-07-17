# RP2350_Touch_LCD4 — Arduino Library

*Deutsche Version: [README.de.md](README.de.md) — the sketch itself is commented in German.*

A working, self-contained **Arduino sketch framework** for the
**Waveshare RP2350-Touch-LCD-4** (4″ 480×480 IPS, ST7701S RGB panel, GT911
touch, RP2350B) — including the fix for a bug in Waveshare's official demo
package that otherwise leaves you with a **black screen with colored stripe
artifacts** when building from their source.

> **The bug in one sentence:** Waveshare's shipped demo *source* does not match
> their shipped pre-built *firmware*; the firmware contains a one-instruction
> PIO timing fix (`mov x, y [16]`) that the published source lacks.
> Full analysis: [docs/BUG_ANALYSIS.md](docs/BUG_ANALYSIS.md).

## Features

- Multi-app framework: apps are small C++ classes; register with
  `Ui::addApp()` and they appear as tiles on an auto-generated home screen
  with status bar and back navigation
- 6 example apps: counter (copy template), touch paint, settings, system
  info, RTC clock (PCF85063), IMU sensor view (QMI8658)
- Continuous RGB565 scanout via PIO1+PIO2 and a self-running, interrupt-free
  chained-DMA loop (~62 fps)
- 5-point capacitive touch (GT911, interrupt-driven)
- Screen timeout with wake-on-touch; brightness and timeout adjustable on
  screen and persisted to flash
- Built-in boot diagnostics (color test, PIO/pad/DMA self-checks, serial
  status at 115200 baud), switchable via `UI_BOOT_DIAGNOSE`
- No external libraries required; the assembled PIO program is included
  (`pio_rgb.pio.h`) because arduino-pico does not process `.pio` files

## Installation

1. Install the **arduino-pico** core (Earle Philhower) ≥ 4.5.2.
2. Download this repository as ZIP and install it via
   *Sketch → Include Library → Add .ZIP Library…* (or clone it into your
   `Arduino/libraries/` folder).
3. Tools settings: Board **Generic RP2350**, Chip Variant **RP2350B**
   (mandatory — guarded by a compile-time check), Flash **16 MB**,
   CPU Speed **240 MHz**.
4. Open *File → Examples → RP2350_Touch_LCD4 → Minimal* (or *FullDemo*),
   compile, flash (hold BOOT, plug in USB, release when the `RP2350` drive
   appears).
5. The IDE's "low memory" warning is expected: the 480×480 framebuffer uses
   450 KB of the 520 KB SRAM by design.

The verbose boot diagnostics (color test, frame-rate measurement) are now a
runtime option: `Ui::begin(brightness, /*boot_diagnose=*/true)`.

## Adding your own app

```cpp
#include <RP2350_Touch_LCD4.h>

class MyApp : public UiApp {
public:
    const char *title() override { return "My App"; }
    void onEnter() override { /* draw your page (below the status bar) */ }
    void onTick(uint32_t now) override { /* periodic updates */ }
    void onTouchDown(int16_t x, int16_t y) override { /* input */ }
};
MyApp myApp;
// in setup():  Ui::addApp(&myApp);
```

## License / third-party code

Original framework code: **MIT** (see [LICENSE](LICENSE)).
Driver and drawing code derived from the Waveshare demo package and
STMicroelectronics BSD-3-Clause fonts: see
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

Provided **as is, without any warranty** — see the license texts.
