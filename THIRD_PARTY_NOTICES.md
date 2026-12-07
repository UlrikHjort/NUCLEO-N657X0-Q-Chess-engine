# Third party notices

The N6 Chess sources are under the MIT license (see `LICENSE`). The
following parts are not, and keep their own licenses.

## Git submodules (not part of this repository)

These are fetched from the official repositories with
`git submodule update --init` and are used unmodified. Their license
files are in the respective directories.

| Directory | Upstream | Version | License |
|-----------|----------|---------|---------|
| `third_party/stm32n6xx-hal-driver` | https://github.com/STMicroelectronics/stm32n6xx-hal-driver | v1.3.0 | BSD-3-Clause |
| `third_party/cmsis-device-n6` | https://github.com/STMicroelectronics/cmsis-device-n6 | v1.3.0 | Apache-2.0 |
| `third_party/CMSIS_6` | https://github.com/ARM-software/CMSIS_6 | v6.2.0 | Apache-2.0 |
| `third_party/stm32-mw-extmem-mgr` | https://github.com/STMicroelectronics/stm32-mw-extmem-mgr | v1.5.0 | ST SLA0044 (see its LICENSE.md) |

The build compiles the startup code and the `system_stm32n6xx_*.c` files
directly from `third_party/cmsis-device-n6`.

Note: the ExtMem manager (SLA0044) may only be used with STMicroelectronics
devices. N6 Chess runs on an STM32N657, so this is fulfilled.

## Files in this repository with another license

* `common/stm32n6xx_hal_conf.h` is derived from
  `stm32n6xx_hal_conf_template.h` of the STM32N6 HAL.
  Copyright (c) 2023 STMicroelectronics, BSD-3-Clause.
  Only the list of enabled HAL modules was changed.

## Font

The chess piece and text bitmaps in `app/assets.c` are rendered by
`tools/gen_assets.py` from the DejaVu Sans font. DejaVu is derived from
Bitstream Vera; the DejaVu changes are in the public domain. The Bitstream
Vera license:

```
Copyright (c) 2003 by Bitstream, Inc. All Rights Reserved. 
Bitstream Vera is a trademark of Bitstream, Inc.
DejaVu changes are in public domain.

Permission is hereby granted, free of charge, to any person obtaining a copy
of the fonts accompanying this license ("Fonts") and associated
documentation files (the "Font Software"), to reproduce and distribute the
Font Software, including without limitation the rights to use, copy, merge,
publish, distribute, and/or sell copies of the Font Software, and to permit
persons to whom the Font Software is furnished to do so, subject to the
following conditions:

The above copyright and trademark notices and this permission notice shall
be included in all copies of one or more of the Font Software typefaces.

The Font Software may be modified, altered, or added to, and in particular
the designs of glyphs or characters in the Fonts may be modified and
additional glyphs or characters may be added to the Fonts, only if the fonts
are renamed to names not containing either the words "Bitstream" or the word
"Vera".

This License becomes null and void to the extent applicable to Fonts or Font
Software that has been modified and is distributed under the "Bitstream
Vera" names.

The Font Software may be sold as part of a larger software package but no
copy of one or more of the Font Software typefaces may be sold by itself.

THE FONT SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS
OR IMPLIED, INCLUDING BUT NOT LIMITED TO ANY WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT OF COPYRIGHT, PATENT,
TRADEMARK, OR OTHER RIGHT. IN NO EVENT SHALL BITSTREAM OR THE GNOME
FOUNDATION BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, INCLUDING
ANY GENERAL, SPECIAL, INDIRECT, INCIDENTAL, OR CONSEQUENTIAL DAMAGES,
WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF
THE USE OR INABILITY TO USE THE FONT SOFTWARE OR FROM OTHER DEALINGS IN THE
FONT SOFTWARE.

Except as contained in this notice, the names of Gnome, the Gnome
Foundation, and Bitstream Inc., shall not be used in advertising or
otherwise to promote the sale, use or other dealings in this Font Software
without prior written authorization from the Gnome Foundation or Bitstream
Inc., respectively. For further information, contact: fonts at gnome dot
org.
```
