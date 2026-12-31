# Wallpapers

Five scenes in pixel art, each a loop of 12 seconds with no seam. The videos need no Vulpen: each is a plain MP4, 2560 by 1440. Open one and press the download button.

| Scene | Video | Shader |
| --- | --- | --- |
| a low sun over a lake | [`lake.mp4`](lake.mp4), or [`lake.gif`](lake.gif), 960 by 540 | [`Lake.comp`](lake/Lake.comp) |
| northern lights over a cabin | [`aurora.mp4`](aurora.mp4) | [`Aurora.comp`](aurora/Aurora.comp) |
| a neon city in the rain | [`city.mp4`](city.mp4) | [`City.comp`](city/City.comp) |
| Mount Fuji behind a red torii | [`torii.mp4`](torii.mp4) | [`Torii.comp`](torii/Torii.comp) |
| a waterfall under a full moon | [`falls.mp4`](falls.mp4) | [`Falls.comp`](falls/Falls.comp) |

<img src="lake.gif" alt="lake: pixel art of a low sun over dark hills and pines, its light broken on the water of a lake" width="100%" />
<img src="wallpapers.png" alt="Four scenes in pixel art: northern lights over a cabin by a lake, a neon city in the rain, Mount Fuji behind a red torii, and a waterfall under a full moon" width="100%" />

## Make them your own

`./run.sh --wallpapers` from the repository's top runs them, or `view load wallpapers` in the ide. A compute shader draws each scene at 320 by 180 pixels from a ramp of 16 colors, with no C++, and `screen` shows it as sharp squares. They share their look from one file, [`shared/Look.glsl`](shared/Look.glsl).

- **Another scene:** it opens on the lake. `disconnect canvas`, then `connect canvas city.canvas screen.picture`, shows the city.
- **Other hills and clouds:** `param set lake seed 1`.
- **Other colors:** each scene's ramp is six params, from `core`, the lightest, to `ink`, the darkest: `param set lake amber 0.60,0.80,1.00`.

The videos and the source are under the [Apache License 2.0](../../LICENSE).
