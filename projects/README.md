# Projects

The examples that come with Vulpen. From the repository's top, `./run.sh --<name>` runs one alone (`.\run.ps1 --<name>` on Windows); in the ide, `view load <name>` opens it with its graph and code.

| Project | What it is | Try it for |
| --- | --- | --- |
| [`ray-cubes`](#ray-cubes) | a light over water, ray traced | a full renderer in small nodes |
| [`life`](#life) | Conway's Game of Life on a sphere | a simulation that stays on the GPU |
| [`lake`](#lake) | a lake at dusk in 16 colors, as a loop | pixel art, or a moving wallpaper |
| [`wallpapers`](#wallpapers) | four more scenes in the lake's look | one shared look, a scene a node |
| [`triangles`](#triangles) | one triangle, made seven ways | learning Vulpen, one idea at a time |
| [`wave`](#wave) | numbers from the GPU, no window | compute without graphics |
| [`logo`](#logo) | Vulpen's own logo, one node | changing a picture by its params |

## ray-cubes

One light over dark water, mirrored in the waves and in the cubes afloat around it. Compute shaders trace it, three bounces deep. Drag to turn the camera.

`./run.sh --ray-cubes` · [files](ray-cubes)

<img src="../docs/images/perform.png" alt="ray-cubes: a bright light low over dark water at dusk, mirrored in the waves and in the cubes around it" width="100%" />

## life

98,304 cells on a glowing sphere, stepped on the GPU and drawn as cubes. Click to set a glider, which flies the way the mouse was going, and drag to turn the sphere; `engine seed` sows the cells anew.

`./run.sh --life` · [files](life)

<img src="../docs/images/life.png" alt="life: the cells of Conway's Game of Life standing on a sphere of light, a dusk horizon behind it" width="100%" />

## lake

A low sun, three rows of hills and the water that mirrors them, drawn in 16 colors at 320 by 180 pixels and shown as sharp squares. It loops every 12 seconds with no seam. No C++: `param set paint seed 5` makes other hills and clouds, and the colors are params too.

As a wallpaper it needs no Vulpen: [`lake.mp4`](../docs/images/lake.mp4) is 2560 by 1440, and [`lake.gif`](../docs/images/lake.gif) 960 by 540.

`./run.sh --lake` · [files](lake)

<img src="../docs/images/lake.gif" alt="lake: pixel art of a low sun over dark hills and pines, its light broken on the water of a lake" width="100%" />

## wallpapers

Four scenes in the lake's look, each one compute shader: northern lights over a winter lake, a city in the rain, Mount Fuji behind a torii, and a waterfall under the moon. They share the dots, the ramp of 16 colors and the loop of 12 seconds from one file, `shared/Look.glsl`. It opens on the northern lights: `disconnect canvas`, then `connect canvas city.canvas screen.picture`, shows the city.

As wallpapers they need no Vulpen, each 2560 by 1440: [`aurora.mp4`](../docs/images/aurora.mp4), [`city.mp4`](../docs/images/city.mp4), [`torii.mp4`](../docs/images/torii.mp4) and [`falls.mp4`](../docs/images/falls.mp4).

`./run.sh --wallpapers` · [files](wallpapers)

<img src="../docs/images/wallpapers.png" alt="wallpapers: four scenes in pixel art, northern lights over a cabin by a lake, a neon city in the rain, Mount Fuji behind a red torii, and a waterfall under a full moon" width="100%" />

## triangles

The same turning triangle in seven projects, each one idea further than the last. New to Vulpen? Start here, and read each `view.vlp` first.

<img src="../docs/images/triangle.png" alt="The triangle each project draws: red, green and blue at its corners, blended across its face" width="100%" />
<img src="../docs/images/strip-triangles.png" alt="The graphs of the seven triangle projects, from a single node to several joined by wires" width="100%" />

1. [`triangle-shaders`](triangles/triangle-shaders): one node, GLSL alone
2. [`triangle-wire`](triangles/triangle-wire): a wire that carries a buffer from a compute shader to a draw
3. [`triangle-compute`](triangles/triangle-compute): a wire that carries an image
4. [`triangle`](triangles/triangle): C++ that writes what the shaders draw
5. [`triangle-points`](triangles/triangle-points): nodes inside a node
6. [`triangle-files`](triangles/triangle-files): every file a node of its own, joined by contracts
7. [`triangle-twin`](triangles/triangle-twin): one header that C++ and GLSL share

`./run.sh --triangle-shaders`, or any other name above.

## wave

A compute shader fills a buffer, and a second node reads samples of it back and prints them. It needs no window.

`./run.sh --wave --log info` · [files](wave)

```
probe: frame     60: +0.8282514   +0.884058    +0.92781466  +0.95892507  ...
probe: frame    120: +0.7930334   +0.72003484  +0.6372221   +0.5457234   ...
```

## logo

Vulpen's own logo, and the program's icon is drawn from it. One node, no C++: the light behind the V swells while it runs, and its colors, its dots and the place of the V are params. `param set dawn dots 64` makes the dots finer.

`./run.sh --logo` · [files](logo)

<img src="../src/runtime/icon/vulpen.png" alt="Vulpen's logo: a white V on a disc, a low light behind it running from gold to night blue in dots" width="256" />

## Your own

`view new <name>` in the ide makes a project here. Git ignores it, so it stays yours, and it can be a repository of its own.
