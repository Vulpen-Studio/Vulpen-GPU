# Wallpapers

Five scenes in pixel art, each a loop of 12 seconds with no seam. The city's traffic is other in each of five loops, so its video takes a minute.

- [`videos/`](videos): the finished loops, for your desktop. They need no Vulpen: each is a plain MP4, 2560 by 1440. Open one and press the download button.
- [`kde/`](kde): the scenes as a wallpaper of KDE Plasma, live or as a video, at any screen's resolution.
- [`wallpapers/`](wallpapers): the Vulpen project that draws them.

| Scene | Video | Shader |
| --- | --- | --- |
| a low sun over a lake | [`lake.mp4`](videos/lake.mp4), or [`lake.gif`](videos/lake.gif), 960 by 540 | [`Lake.comp`](wallpapers/lake/Lake.comp) |
| northern lights over a cabin | [`aurora.mp4`](videos/aurora.mp4) | [`Aurora.comp`](wallpapers/aurora/Aurora.comp) |
| a neon city in the rain | [`city.mp4`](videos/city.mp4) | [`City.comp`](wallpapers/city/City.comp) |
| Mount Fuji behind a red torii | [`torii.mp4`](videos/torii.mp4) | [`Torii.comp`](wallpapers/torii/Torii.comp) |
| a waterfall under a full moon | [`falls.mp4`](videos/falls.mp4) | [`Falls.comp`](wallpapers/falls/Falls.comp) |

<img src="videos/lake.gif" alt="lake: pixel art of a low sun over dark hills and pines, its light broken on the water of a lake" width="100%" />
<img src="videos/wallpapers.png" alt="Four scenes in pixel art: northern lights over a cabin by a lake, a neon city in the rain, Mount Fuji behind a red torii, and a waterfall under a full moon" width="100%" />

## Make them your own

`./run.sh --wallpapers` from the repository's top runs them, or `view load wallpapers` in the ide. A compute shader draws each scene at 320 by 180 pixels from a ramp of 16 colors, with no C++, and `screen` shows it as sharp squares. They share their look from one file, [`shared/Look.glsl`](wallpapers/shared/Look.glsl).

- **Another scene:** it opens on the lake. `disconnect canvas`, then `connect canvas city.canvas screen.picture`, shows the city.
- **Other hills and clouds:** `param set lake seed 1`.
- **Longer city traffic:** `param set city laps 20` shows 20 loops, each with other trains and cars, before they come again.
- **Other colors:** each scene's ramp is six params, from `core`, the lightest, to `ink`, the darkest: `param set lake amber 0.60,0.80,1.00`.

The videos and the source are under the [Apache License 2.0](../../LICENSE).
