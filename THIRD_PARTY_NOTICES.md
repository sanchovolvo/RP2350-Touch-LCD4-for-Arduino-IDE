# Third-Party Notices / Hinweise zu Fremdkomponenten

This repository contains, alongside original framework code (MIT-licensed,
see LICENSE), components from third parties. / Dieses Repository enthält
neben eigenem Gerüst-Code (MIT-Lizenz, siehe LICENSE) Komponenten Dritter.

## 1. Waveshare demo code / Waveshare-Demo-Code

The following files are taken from or closely based on the official
Waveshare demo package for the RP2350-Touch-LCD-4
(https://www.waveshare.com/wiki/RP2350-Touch-LCD-4):

- `pio_rgb.pio`, `pio_rgb.pio.h`, `pio_rgb.c/.h` (PIO scanout; DMA layer rewritten, one timing fix — see docs/BUG_ANALYSIS.md)
- `lcd_st7701.c` (ST7701S init sequence and SPI routine)
- `touch_gt911.cpp` (GT911 register protocol)
- `bsp_i2c.c/.h`, `bsp_qmi8658.c/.h`, `bsp_pcf85063.c/.h`
- `GUI_Paint.c/.h` (drawing library, with a bounds-check bugfix)

The Waveshare demo package is distributed by Waveshare for use with their
products and does not contain an explicit license text. Copyright remains
with Waveshare. These files are redistributed here with attribution, in
unmodified or clearly marked modified form, for the purpose of making the
product usable. If Waveshare objects to this redistribution, the files
will be removed.

Der Waveshare-Demo-Code wird von Waveshare ohne expliziten Lizenztext für
die Verwendung mit ihren Produkten verbreitet. Das Urheberrecht verbleibt
bei Waveshare. Die Dateien sind hier mit Quellenangabe und gekennzeichneten
Änderungen enthalten, um das Produkt nutzbar zu machen. Sollte Waveshare
der Weitergabe widersprechen, werden die Dateien entfernt.

## 2. Fonts (STMicroelectronics)

`font8.c`, `font12.c`, `font16.c`, `font20.c`, `font24.c`, `fonts.h`
originate from the STM32 evaluation board support package:

> Copyright (c) 2014 STMicroelectronics — BSD-3-Clause

The original license headers are retained inside the files, as required.
Die Original-Lizenzköpfe sind, wie gefordert, in den Dateien erhalten.

## 3. Not included / Nicht enthalten

The Waveshare demo's LVGL and FatFS/SdFat libraries are NOT part of this
repository. / LVGL und FatFS/SdFat aus dem Waveshare-Demo sind NICHT
enthalten.
