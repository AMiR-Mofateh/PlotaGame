# Third-party notices

Plota uses the following third-party components. Their licences apply to the
respective components only.

## Qt 6 — LGPL v3

The binary packages ship the Qt 6 libraries (Qt Core, Qt Gui, Qt Widgets,
Qt Network) and the Qt plugins they need, **dynamically linked** and unmodified.
Qt is licensed under the [GNU Lesser General Public License v3](https://www.gnu.org/licenses/lgpl-3.0.html).

- Copyright © The Qt Company Ltd. and other contributors.
- Source code: <https://download.qt.io/official_releases/qt/> (Qt 6.8.3 was used for the releases).
- You may replace the Qt libraries shipped with Plota with your own compatible builds.

## MinGW-w64 runtime (Windows packages)

`libgcc_s_seh-1.dll` and `libstdc++-6.dll` are part of GCC and are distributed under the
GPL v3 with the GCC Runtime Library Exception. `libwinpthread-1.dll` is part of MinGW-w64
and is distributed under the MIT / ZPL licences.

## Vazirmatn font — SIL Open Font License 1.1

Copyright © 2015 The Vazirmatn Project Authors (<https://github.com/rastikerdar/vazirmatn>).
The full licence text is in `assets/fonts/OFL.txt` (installed as `licenses/Vazirmatn-OFL.txt`).

## Chess piece glyphs

Chess pieces are drawn at runtime from glyphs of a font installed on the system
(`Segoe UI Symbol` on Windows, `DejaVu Sans` / `Noto Sans Symbols 2` on Linux,
`Apple Symbols` on macOS). No glyph data is bundled with Plota.
