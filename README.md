# GerbLens

GerbLens is a Gerber viewer for Windows. Overlay PCB layers, inspect individual features, measure distances in millimeters, and export a raster mask at a specified DPI. The viewer and exporter both support OpenGL and CPU rendering.

![GerbLens showing the built-in PCB with blue traces, gold pads and white silkscreen](docs/gerblens-board.png)

## Inspect a board

GerbLens starts with the example board shown above. Try **Solo** on the Pads layer, then **Show all** to see how the traces line up with the pads. **File > Reset example** brings the example back at any time.

Press `Ctrl+O` to open one or more Gerber files. Use `Ctrl+Shift+O` to add files without replacing the current board. In the **Layers** panel, you can reorder layers, hide them, and change their colors and opacity.

| Key | Action |
| --- | --- |
| `V` | Click a feature to inspect it, or drag a rectangle to select an export area. |
| `M` | Measure between points. Hold `Alt` to bypass snapping. |
| `H` | Pan. You can also hold the middle mouse button in any tool. |
| `Z` | Drag right or up to zoom in, left or down to zoom out. |
| `F` | Fit the board to the window. |
| `L` / `T` | Toggle the Layers panel or the toolbar. |
| `Esc` | Clear the overlay. |
| `F1` | Show the controls. |

GerbLens implements a subset of Gerber. Check critical geometry against your source design before using an export for fabrication.

## Export a mask

Press `Ctrl+E` to export the entire board, the current view, or a rectangular selection. Set the resolution in DPI and check the resulting pixel dimensions before saving.

**Visible layers merge into a single mask.** Display colors and opacity do not determine the output shades. To export just the pads, for example, solo the Pads layer first.

* **1-bit black and white** produces packed binary pixels with no antialiasing. The CPU renderer writes packed bits directly in bands, avoiding a full-size grayscale buffer.
* **8-bit grayscale** supports antialiased edges. Choose PNG if you need a transparent background.

Both modes support PNG, TIFF, and BMP. You can mirror the output horizontally or switch to white ink.

<img src="docs/gerblens-export.png" width="475" alt="Exporting the example board as a 1-bit PNG at 1200 DPI using the CPU renderer">

## Build on Windows

Tested with Qt 6.11.2 and MinGW-w64 GCC 13.1 (64-bit). Use a C++20 compiler, CMake 3.16 or newer, and matching builds of these dependencies:

* Qt 6 with Widgets and OpenGLWidgets
* [QWindowKit](https://github.com/stdware/qwindowkit) with its Widgets component. Static builds also need the matching Qt Core, Gui, and Widgets private development files.
* zlib. The project looks for it in the Qt MinGW toolchain before falling back to CMake's standard search.

In PowerShell, put CMake, MinGW and the Qt `bin` directory on `PATH`. From the repository root, replace the two example paths with your Qt kit and QWindowKit installation prefixes:

```powershell
cmake -S . -B build -G "MinGW Makefiles" `
  -DCMAKE_BUILD_TYPE=Release `
  "-DCMAKE_PREFIX_PATH=C:/Qt/6.11.2/mingw_64;C:/QWindowKit/install"
cmake --build build --target GerbLens --parallel
.\build\GerbLens.exe
```

If you linked QWindowKit dynamically, also put its DLL directory on `PATH`.

### Rendering and benchmarks

The GPU renderer uses OpenGL 4.5 Core. If the graphics driver or a remote session cannot provide that context, launch `.\build\GerbLens.exe --cpu` or set `GERBLENS_CPU=1`. You can also switch via **View > Use CPU renderer**. The export dialog has its own CPU option.

On x86-64 GCC builds, the CPU rasterizer selects SSE2, AVX2, or AVX-512F at runtime. For comparisons, set `GERBLENS_SIMD` to `scalar`, `sse2`, or `avx2` to limit the instruction set.

The optional benchmark requires OpenGL 4.5. Run it without arguments for synthetic scenes or pass a Gerber file to benchmark your own board.

```powershell
cmake --build build --target GerbLensBench --parallel
.\build\GerbLensBench.exe
.\build\GerbLensBench.exe .\board.gbr
```

## Source layout

All application code and embedded resources live under `src/`.

| Directory | Contents |
| --- | --- |
| `app/`, `bench/` | Application entry point, Windows resources and icons, and the standalone benchmark |
| `core/` | Shared math types, polarity and cancellation helpers |
| `gerber/` | Command reader, parser, aperture macros and document model |
| `geometry/`, `scene/` | Geometry construction, tessellation, spatial indexing and inspection |
| `render/` | Shared rendering interfaces, `cpu/` rasterizer, and `opengl/` backend with its shaders |
| `view/`, `ui/` | Viewport, canvases, camera and Qt widgets |
| `export/` | Image export and PNG encoding |

## License

Copyright (C) 2026 Newo Ether

GerbLens is free software. You may redistribute it and modify it under the terms of the [GNU General Public License](LICENSE) as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later version.

GerbLens comes without any warranty. See [LICENSE](LICENSE) for the full terms.

`SPDX-License-Identifier: GPL-3.0-or-later`
