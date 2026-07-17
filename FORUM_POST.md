# Vorlagen für Veröffentlichung / Templates for announcements

## English (forum / GitHub discussion / video comment)

**Subject: [SOLVED] Waveshare RP2350-Touch-LCD-4: black screen when building
from the official demo source — one-instruction PIO fix**

If you build Waveshare's demo source for the RP2350-Touch-LCD-4 yourself
(Pico SDK or Arduino), you likely get a black screen with a few colored
1-pixel stripes — while the prebuilt .uf2 files from the very same zip work.

Reason: the shipped source does not match the shipped firmware. Binary
analysis of the working firmware shows the first instruction of the "rgb"
PIO program is `mov x, y [16]` (16-cycle delay). The published source lacks
the delay, which creates a race on the DE readback at every line wrap
(input synchronizer latency) — pixels get clocked out during blanking and
the image collapses.

I've published a working Arduino framework for this board (multi-app UI,
touch, RTC/IMU demos, screen timeout) including this fix and several
arduino-pico-specific ones (RP2350B chip variant guard, pad isolation,
pre-assembled PIO header, IRQ-free DMA scanout):

→ https://github.com/sanchovolvo/RP2350-Touch-LCD4-for-Arduino-IDE/upload/main

Full technical write-up in docs/BUG_ANALYSIS.md.

## Deutsch (Forum)

**Betreff: [GELÖST] Waveshare RP2350-Touch-LCD-4: schwarzer Bildschirm beim
Bauen aus dem offiziellen Demo-Quelltext — Ein-Befehl-Fix im PIO-Programm**

Wer den Demo-Quelltext von Waveshare selbst kompiliert (Pico SDK oder
Arduino), bekommt sehr wahrscheinlich einen schwarzen Bildschirm mit
farbigen Pixelstreifen — während die fertigen .uf2-Dateien aus demselben
Zip funktionieren. Ursache: Quelltext und ausgelieferte Firmware stimmen
nicht überein. Die Firmware enthält im „rgb“-PIO-Programm die Instruktion
`mov x, y [16]` (16 Wartezyklen); im veröffentlichten Quelltext fehlt die
Verzögerung, wodurch beim Zeilenumbruch eine Race-Condition am DE-Signal
entsteht. Funktionierendes Arduino-Gerüst mit diesem und weiteren Fixes:

→ https://github.com/sanchovolvo/RP2350-Touch-LCD4-for-Arduino-IDE/upload/main

## Meldung an Waveshare (service@waveshare.com)

Subject: RP2350-Touch-LCD-4: demo source code does not match shipped firmware

Dear Waveshare team,

the demo package for the RP2350-Touch-LCD-4 contains prebuilt firmware that
works, but the included source code is an older revision: in
libraries/bsp/pio_rgb.pio the first instruction of the "rgb" program lacks
the 16-cycle delay (`mov x, y [16]`) that is present in the shipped
firmware binaries. Building from the published source therefore produces a
black screen (DE readback race at line wrap). Please update the demo zip so
that the source matches the firmware. A detailed analysis is available
here: <REPO-URL>

Best regards
