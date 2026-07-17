# Why the Waveshare RP2350-Touch-LCD-4 demo source shows a black screen — and the one-word fix

**TL;DR:** The C/PIO source code in Waveshare's official demo package for the
RP2350-Touch-LCD-4 does **not** match the pre-built firmware (`.uf2`) shipped in
the same package. The pre-built firmware contains a one-instruction timing fix
in the PIO program that drives the RGB panel. Without it, the display shows
only a black screen with a few colored stripe artifacts, although every signal
is electrically present. The fix: the first instruction of the `rgb` PIO
program must carry a **16-cycle delay** — `mov x, y [16]` instead of
`mov x, y`.

## Symptom

- Panel backlight on, display black (or white), with a narrow band of colored
  1-pixel stripes at one edge.
- All diagnostics pass: ST7701S SPI init runs, PIO state machines execute,
  DMA sustains ~62 fps, all 16 RGB data lines toggle at the pads.
- The pre-built `firmware/*.uf2` files from the same Waveshare zip work fine
  on the same hardware.

## Root cause

The panel is driven by four PIO state machines (vsync, hsync, de, rgb data).
The `rgb` state machine outputs one line of pixels while the `rgb_de` state
machine holds DE high, then raises PIO IRQ 0; `rgb_de` responds by dropping
DE and continuing with the next line.

At the end of each line there is a race: the `rgb` SM wraps around and
immediately samples the DE pin again (`wait 1 pin 4`). But DE is read back
through the pad and the 2-flip-flop input synchronizer, which adds a few
cycles of latency. At that moment the *stale* DE value still reads **high**,
so the `rgb` SM starts pulling and outputting pixels of the next line during
the horizontal blanking period. Every line consumes pixels early, the
data/DE alignment collapses, and the panel displays garbage or black.

Waveshare's shipped *source* (`libraries/bsp/pio_rgb.pio`) contains:

```
mov x, y side 0     ; width
wait 1 pin 4        ; wait for DE
```

(`side 0` on a program with no `.side_set` declaration — already suspicious.)

Disassembling the working `lcd_flush_rgb.uf2` shows that the *shipped
firmware* was built from a **newer, corrected source**: the instruction is
encoded as `0xB022`, and the corresponding state machine is configured with
**no side-set**, which makes the delay/side-set field a plain **16-cycle
delay**:

```
mov x, y [16]       ; width  — 16-cycle delay lets DE actually fall
wait 1 pin 4        ; before it is sampled again
```

Those 16 idle cycles (at full system clock) give the `rgb_de` SM and the
pad/synchronizer path enough time to drop DE before the `rgb` SM looks at it.
The race disappears; the picture is stable.

The published source was never updated to match. Anyone who builds from
Waveshare's source — with the Pico SDK or with Arduino — gets the broken
behavior; anyone who flashes the prebuilt `.uf2` gets the fixed one.

## How it was found

Every layer on the RP2350 side was instrumented and verified one by one
(SPI pins toggling via IO_BANK0 `INFROMPAD` readback, PIO program counters
advancing, GPIOBASE/PINCTRL registers, pad ISO/OE state, DMA frame rate),
until only the panel-facing behavior was left. The working `.uf2` was then
unpacked (UF2 → flash image), the ST7701S init table was extracted and found
byte-identical to the source — but the PIO instruction arrays differed in
exactly one word. Disassembling the firmware's `pio_rgb_init` (Thumb-2)
confirmed the state machine is configured without side-set, proving the word
is a delay, not a side-set operation.

## Other pitfalls fixed in this repository (Arduino port)

1. **arduino-pico does not auto-assemble `.pio` files** — a pre-generated
   `pio_rgb.pio.h` is included.
2. **Chip variant must be RP2350B** (Tools → Chip Variant). The RGB data bus
   uses GPIO 24–39; with the RP2350A setting the sketch compiles but the
   upper GPIOs don't exist (white/black screen). A compile-time guard was
   added.
3. **RP2350 pad isolation:** pads used via raw SDK calls stayed isolated
   under arduino-pico in our tests. The driver now explicitly clears
   ISO/OD and sets IE on all LCD pins (data, sync, and the ST7701 SPI pins).
4. **DMA refresh:** the original IRQ-driven 80-line chunk feeding was
   replaced by a self-running two-channel DMA chain (data channel +
   re-trigger control channel) — zero CPU/IRQ involvement.
5. **GUI_Paint bounds bug:** `Paint_SetPixel` used `>` instead of `>=` in its
   bounds check, writing out of bounds at coordinate 480.
6. **GUI_Paint color-swap bug:** `Paint_DrawString_EN` declares its parameters
   as `(foreground, background)` but passed them to `Paint_DrawChar` in
   **swapped order** — text drawn onto a same-colored fill (buttons, status
   bar) was invisible. Fixed so the declared order is honored.

## Credits

Found and fixed in a joint debugging session: hardware tests and logs by the
board owner; instrumentation, binary analysis and port by Claude (Anthropic).
Thanks to Dr Jon (EA: Pico & Pico 2) for publicly pointing out quality issues
with this Waveshare package.
