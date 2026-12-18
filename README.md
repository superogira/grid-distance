# GridDistance

Calculate distance and true bearing between two Maidenhead locators and show them on an offline map.

**Compatible radios:** Quansheng **UV-K1** and **UV-K5 V3** running [F4HWN Fusion v7.0.0](https://github.com/armel/uv-k1-k5v3-firmware-custom/releases/tag/v7.0.0).

**Version:** `1.0.0`. The Apps menu lists **GridDistance**; the calculator screen is titled **GRID DISTANCE**. This build has not been tested on a physical radio.

## Install

1. Download [GridDistance-install.zip](https://github.com/superogira/grid-distance/releases/latest/download/GridDistance-install.zip) and extract `GridDistance.app`. If you already have the `.app`, use it directly.
2. Start the radio in normal mode with Fusion v7.0.0 and its matching firmware assets installed. Open [UV Studio](https://armel.github.io/uvstudio/) in a Web Serial browser and connect the radio.
3. Choose **Apps → Community → Install a .app**, select `GridDistance.app`, and install it in a free slot. This is an overlay, not a firmware image; do not use the firmware flasher.
4. On the radio, press **F**, then **7**, select **GridDistance**, and press **MENU**. See the [official overlay guide](https://github.com/armel/uv-k1-k5v3-firmware-custom/wiki/Writing-an-overlay-app) for more details.

## Use

1. Fill **MY**, then press **F** to switch to **DX**. Fill each locator from left to right. Start with `AA`, `AA00`, or `AA00AA` format (2, 4, or 6 characters). The input fields are blank at each launch.
2. **Arrows** cycle the underlined character; hold to repeat. **MENU** moves to the next character once the current slot is filled and wraps after the sixth. In slots 3 and 4, a number key enters that digit and advances.
3. Tap **F** to switch fields. Hold **F** for about 0.6 seconds to switch between kilometres (`km`) and miles (`mi`) without changing fields. This also works on the map and updates the distance there immediately. Each launch starts in kilometres.
4. **`*`** clears from the underlined character onward; from an empty slot it clears the previous character. **EXIT** returns to the Apps menu.

Results update when both fields contain complete locators. For example, `OK03FR` → `IO91WM` gives approximately **9,531 km / 322°**. `AJ00AA` → `RJ90XA` crosses the date line and gives **9 km / 270°**. Distances are displayed in whole kilometres or miles, or `<1 km` / `<1 mi` when nonzero and below one unit. `Bearing: --` means the centers coincide or are exactly opposite on the globe, so there is no unique direction.

## World map

With valid locators in both fields, hold **MENU** for about 0.6 seconds. The top row shows the same distance and initial true bearing as the calculator, for example `~ 9531 km  Bearing: 322 deg T`. A `+` marks **MY** and an `x` marks **DX**; a diamond marks positions that fall on the same pixel. The dashes move from MY to DX without switching off the whole connector. The markers still blink about every half second, while the coastline and result row stay fixed. Press **EXIT** to return to the calculator without clearing the inputs.

The map is a 128×48 monochrome coastline overview with no borders or zoom. Its dotted connector wraps at the international date line. It connects the two positions on the image and is **not** a great-circle route. The calculator's distance and bearing do not come from this line. At world scale, one pixel spans about 2.8° of longitude and 3.75° of latitude, so nearby locators may look identical. See [map sources and regeneration](map/README.md) for the public-domain Natural Earth data.

## What the result means

The app compares the **centers of the two grid cells**, not exact station coordinates. A six-character cell near the equator is about 9.3 × 4.6 km; two- and four-character cells are larger. The model is a sphere of radius 6,371 km, not the WGS84 ellipsoid. The `T` after the bearing means it is measured clockwise from **true north** at MY, not magnetic compass heading, and may change along the path. The result is not a propagation estimate and does not include terrain or altitude.

## Build and verify

Use GNU Make, Python 3, ARM GNU GCC/binutils (`arm-none-eabi-`), and a host C compiler for tests. The unmodified overlay SDK and packer come from F4HWN tag `v7.0.0`, commit `f6f34cbc3e10dd688f8348cc7f4300a859064621`.

```sh
make
make test
make BUILD=build-repeat test
cmp build/GridDistance.app build-repeat/GridDistance.app
```

`make` produces `build/GridDistance.app`; it does not rebuild or flash firmware. The implementation uses exact integer grid centers and fixed-point CORDIC for a global great-circle calculation, with no floating-point or libc in the overlay. The tests compare it with independent double-precision results and exercise keypad and LCD calls with a host mock. The package check verifies its FAP1 header, ABI, limits, and CRC. It targets ABI 1 / API level 3 or newer and was built against the v7.0.0 SDK; it has **not been tested on a physical radio**. It does not transmit, change radio settings, or save entered locators.

The code is distributed under [Apache-2.0](LICENSE). The bundled F4HWN SDK retains its [license](sdk/LICENSE) and [notice](sdk/NOTICE).
