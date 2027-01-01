# Making things in Vulpen

How a person builds with Vulpen: nodes, their files, wires, the library and the ide. Answer a how-to from this map, the starters and the cards first. Then read at most the one example it names, and give the person the lines to type or the code to write.

## Words

- **View, or project:** one manifest, `view.vlp`, and a folder for each node, as `projects/<name>/`. `view new <name>` makes one, `view load <name>` opens one, `view save` writes the manifest.
- **Node:** `[node "name"]` in the manifest, and the folder of its name; `corners.top` is `corners/top/`. The files in its folder are its code: a `.vert` and a `.frag` make a **draw**, a `.comp` a **compute**, and a `.cpp` its **operator**, C++ on the CPU, alone or beside either. A node holds a draw or a compute, never both: two nodes and a wire do. A node with only nodes inside is a group, one box in the graph.
- **Param:** fills the pass block's field of its name, a vector's parts joined by commas; `param set <node> <key> <value>` changes it while it runs.
- **Connection, or wire:** joins ports, a port being a field of a node's pass block, or what its C++ binds, by that name. `connect a.port b.port` wires it while it runs, and `disconnect <name>` unwires it. A wire may end at a param's field too, a number or a vector the shaders alone read: it then holds the first element of the writer's buffer, each frame as written, and its `param =` line is what it holds while no wire ends there.
- **Contract:** what a wire carries when it is not floats or an image: a struct in the view's `contracts/X.h`, written once, which C++ and GLSL both include; or a GLSL struct in `contracts/X.glsl`, and its C++ twin in `contracts/X.h`. **Shared code:** a header in `shared/` that C++ and GLSL both include.
- **Files of your own:** a picture, a table or a sound lies in the folder of the node that reads it, as a part's `file` param counts from there. A folder of such files alone is a node too, `[node "data"]` with no code in it, as every folder in a view is a node's, and one that is none is named at each load.
- **The library:** recipes in `src/runtime/recipes/vulpen/library/`. A part does one job, and a component is parts wired together; `ide/` there holds those the cli and the ide are built from, and `postfx/` the effects on an image. `recipe list` names them, and `recipe drop <recipe> [<name>]` copies one into the view as a node to edit. `info <node>` shows a node's words, folder, files and wires.

## The manifest

Every word it has, in one example. `#` starts a comment.

```ini
[manifest]
version = 1                     # its one word

[node "sim"]                    # folder sim/, as sim/Sim.comp and sim/Sim.cpp
invocations = 65536             # a .comp's threads, 64 a workgroup; or a buffer port whose length counts them, any length where the shader holds uint invocations;
param = speed=0.5               # fills the pass block's speed; C++ node.param<float>("speed")
param = canvas=512,512          # an Image's size, by the field's name; else the frame's
image = canvas=R16G16B16A16_SFLOAT  # an image port's format; R8G8B8A8_UNORM when none
log = info                      # error, warn, info or debug, for it and the nodes inside it
operator = Sim                  # the C++ class, only when its folder registers several

[node "draw"]                   # draw/Draw.vert and draw/Draw.frag
vertex_count = 3                # vertices an instance
instance_count = 100            # or a buffer port whose used length counts them

[node "draw.shade"]             # a node inside draw, in folder draw/shade/

[node "photo"]                  # as recipe drop picture photo wrote it: the view's own copy, in photo/
recipe = picture@eca9c125       # the recipe it came from, and its fingerprint; a bare name is refused in a view
param = file=photo.png          # a file's path counts from the node's folder

[connection "canvas"]
from = sim.canvas               # node.port that writes; <view>: is a hosted view's window
to = draw.picture               # node.port that reads; to again for each further reader

[view "inner"]                  # hosts another view
file = inner/view.vlp           # from this folder; inner/view.vlp when left out
```

## A new node

`new <folder>/<Name>.cpp <folder>/<Name>.vert <folder>/<Name>.frag` makes node `<folder>`, a triangle that runs at once; `new <folder>/<Name>.cpp <folder>/<Name>.comp` makes a compute. Each file holds every way data comes in or goes out, commented out and numbered alike in each file, as the starters below show: [1] a param, [2] a value C++ sets each frame, [3] a buffer C++ writes, [4] a buffer over a wire, [5] results back to C++, [6] an image to sample, [7] an image a compute writes, [8] a varying from the .vert to the .frag. Uncomment a number's lines in each file and save. A buffer nothing fills is refused; a value nothing sets reads 0, and an image nothing fills black, each with a warning that names the line to type.

- `param declare <file> <type> [<name>]` writes a field into a shader's pass block, as `param declare face/Face.frag float tint`, or a param's line into a `.cpp`. Tab lists the types.
- `connect declare <port> <file> <name>` writes the field that reads a port, then connects it: `connect declare raster.canvas screen/Screen.frag picture`.

## GLSL: what baseclasses/GpuLayout.glsl gives

Every shader starts `#include "baseclasses/GpuLayout.glsl"`. Its ports and params are the fields of one block, `layout(set = 1, binding = 0) uniform Pass { ... } pass;`.

- Buffers: `VP_READS(Name, Element);`, `VP_WRITES(Name, Element);` or `VP_BUFFER(Name, Element);` (read and write) above the block, then a field of that type, read as `pass.values.at[i]`. Declared already: `FloatsIn`, `FloatsOut`, `Floats`, `DrawCountsIn`, `DrawCounts`. A buffer carries no length, so loop to a param, a constant or the invocations. An index past its end is not checked: what it reads, and where it writes, differs from GPU to GPU, so keep it below the count.
- The frame, in every pass: `frame.resolution` (uvec2, pixels), `frame.cursor` (vec2, pixels from the top left), `frame.time` (seconds), `frame.index` (the frame). The time again in two parts that stay exact however long the run: `frame.seconds` (uint, whole seconds) and `frame.fraction` (float, the rest of one), wrapped by a motion's own period as `float(frame.seconds % 60u) + frame.fraction`.
- Image fields: `Texture picture;` to sample, `Image canvas;` that a compute stores into, `DepthTest depth;` or `DepthWrite depth;` for a draw's depth test.
- Sampling, without derivatives: `sample_linear(pass.picture, uv)`, `sample_nearest(pass.picture, uv)`, `sample_level(pass.picture, uv, level)`. An unbound Texture samples vec4(0).
- Storing: `store(pass.canvas, pixel, color)` into R8G8B8A8_UNORM, the default. Another format takes a line `image = canvas=<format>` in its node and its own store, else Vulpen refuses it: R16G16B16A16_SFLOAT, for light past white, `store_rgba16f(pass.canvas, pixel, color)`; B10G11R11_UFLOAT_PACK32, the same without alpha at half the size, `store_r11f_g11f_b10f` a vec3; one or two channels R8_UNORM `store_r8`, R8G8_UNORM `store_rg8`, R16_SFLOAT `store_r16f`, R16G16_SFLOAT `store_rg16f`; exact values R32_SFLOAT `store_r32f`, R32G32_SFLOAT `store_rg32f`, R32G32B32A32_SFLOAT `store_rgba32f`; finer steps than bytes A2B10G10R10_UNORM_PACK32 `store_rgb10_a2`, R16_UNORM `store_r16`, R16G16B16A16_UNORM `store_rgba16`. A draw's color and an image C++ fills take the same formats, and R8G8B8A8_SRGB. `image_size(pass.canvas)` is an ivec2, and a store outside the image does nothing. A loop over the pixels starts as the starter's, `if (i >= uint(size.x * size.y)) return;`: more invocations than pixels crashed a software driver without it.
- Instances counted on the GPU: a compute's `DrawCounts drawn;` adds `atomicAdd(pass.drawn.at[0].instance_count, 1)`, and a draw's `DrawCountsIn drawn;` with `instance_count = drawn` draws that many, once a wire joins them.
- A rectangle an instance: `vertex_count = 6` and `quad_corner(gl_VertexIndex)`, from 0 to 1 from the top left; `pixel_clip(pixels)` makes gl_Position from pixels.
- A `.frag` writes `layout(location = 0) out vec4 pixel;`. A compute runs in one dimension, `layout(local_size_x = 64) in;`, each invocation `gl_GlobalInvocationID.x`. A count that is no multiple of 64, as one a buffer port gives, runs once the pass block holds `uint invocations;`, which Vulpen fills with the count, and `main` starts `if (i >= pass.invocations) return;`, as the last 64 reach past it.

## C++: what runtime/Operator.h gives

A node's class, as the starter below: `class Name final : public VP::Operator` with `void bind(VP::Bind &node) override`, once as the view builds, names in and handles out, and `void cook(VP::Cook &frame) override`, every frame before the node's shaders. After the class, `VP_OPERATOR(Name);`.

- In bind: `node.param<float>("speed")` (a number, a glm vector or a std::string), `node.sets("speed")` for a param it may go without, `node.value<float>("phase")` gives a `VP::Value<float>`, `node.upload<glm::vec4>("points", count)` a `VP::Upload`, `node.readback<float>("results")` a `VP::Readback`, `node.texture<glm::u8vec4>("picture")` a `VP::Texture`.
- A C++ object over a wire, a contract in `contracts/X.h` as in projects/triangles/triangle-files/contracts/Spin.h: the writer keeps `_spin = &node.output<VP_VIEW::Spin>("spin");`, each reader `_spin = &node.input<VP_VIEW::Spin>("spin");`.
- `node.command(usage, help)` registers a command the node answers in `void command(VP::Call &call) override`, through `call.is(_command)`, `call.arguments()` and `call.reply(text)`. Also `node.file(path)`, `node.folder()` and `node.name()`.
- In cook: `frame.set(_phase, x)`; `frame.write(_points)`, a span of every element, or `frame.write(_points, count)`, the used length an instance_count port counts; `frame.read(_results)`, empty until the GPU wrote it, a frame late; `frame.dispatch(64)` runs the node's compute once a call this frame, a multiple of its `local_size_x`, else it is refused, and at most its invocations, and `frame.dispatch(0)` alone not at all, while a node that never calls it runs once; `frame.upload(_picture, pixels, {width, height})` once, while `frame.empty(_picture)`; `frame.seconds()`, `frame.index()`, `frame.resolution()`; `frame.log(VP::Level::info, text)`; `frame.commands().send(line)` runs a line.
- A struct a buffer carries, written once for both languages: `#include "baseclasses/Both.h"`, then between `VP_BOTH_BEGIN` and `VP_BOTH_END` the struct by GLSL's names and its `VP_READS(Corners, Corner);`, as in projects/triangles/triangle-files/contracts/Corner.h. It holds floats, ints, uints and vectors of them, and Vulpen checks before the first frame that both languages give it one size.
- Or the twin of a `.glsl`'s struct: glm members in `namespace VP_VIEW`, and `static constexpr auto members()` returning a `std::array` of `VP_MEMBER(Camera, eye)` and one more for each member, as in projects/ray-cubes/contracts/Camera.h.

## How to

- **A vertex shader's value as the fragment's color:** in the `.vert`, `layout(location = 0) out vec3 color;` and set it in `main`; in the `.frag`, `layout(location = 0) in vec3 color;` and `pixel = vec4(color, 1.0);`. Example: `projects/triangles/triangle-wire/face/`. With the two stages as two nodes, a wire joins them by the varying's name: `triangle-files` (`face.color` to `blend.color`).
- **A C++ struct into a shader:** `contracts/Corner.h` holds `struct Corner { vec4 position; vec4 color; };` and `VP_READS(Corners, Corner);` between `VP_BOTH_BEGIN` and `VP_BOTH_END`, as the C++ card says, and the node's `.cpp` and its shader both include it. C++ binds `node.upload<VP_VIEW::Corner>("corners", count)` and fills it in cook; the shader declares `Corners corners;`. In one node they join by the name; in two, wire them. Example: `triangle-files`.
- **One node's image as another's texture:** the compute declares `Image canvas;` and stores into it, the draw declares `Texture picture;` and samples it, then `connect writer.canvas reader.picture`. Example: `triangle-compute`. A picture file comes from the `picture` part (`recipe drop picture`, then `param set picture file <path>`), and the `image` part shows an image in a rect.
- **One node's number as another's param:** the writer holds a buffer, `FloatsOut value;` its shader writes or `node.upload<float>("value", 1)` its C++ fills, and the reader a plain field, `float angle;`, then `connect writer.value reader.angle`. The reader's shader stays as it is, `pass.angle`, so a part from the library is driven as dropped. A `vec3` takes one vec3 or three floats in a row. Refused, saying so: a param the reader's C++ reads or sets.
- **A compute run several times a frame:** in cook, `frame.dispatch(64)` once for each run, as the substeps of a simulation in place; Vulpen places the barriers between the runs, and every run reads the same pass block.
- **A chain of passes:** nodes wired output to input; data stays on the GPU until C++ reads it back. The library's effects, in its `postfx/`, are `levels`, `blur`, `bloom`, `shafts`, `compositor` and `tone`, which goes last, each from `picture` to `canvas` but for `compositor`, which takes `first` to `fourth`; `bloom` takes one image at `bloom.bright.picture` and `bloom.add.first` and gives `bloom.add.canvas`. Another effect is a node of your own, a compute with `Texture picture;` in and `Image canvas;` out. `view show <port>` shows an image port in the window.

## Learn from the triangles

Each project in `projects/triangles/` draws the same turning triangle, one idea further each time. Read its `view.vlp` first: its comments say what it adds.

- `triangle-shaders`: a node of GLSL alone, its corners params
- `triangle-wire`: a wire carrying floats from a compute to a draw
- `triangle-compute`: a wire carrying an image a compute fills
- `triangle`: C++ writing a buffer its own shaders draw
- `triangle-points`: nodes inside a node
- `triangle-files`: a C++ object between C++ nodes, a contract C++ and GLSL read from one header, and a varying between a vertex and a fragment node
- `triangle-twin`: one header both C++ and GLSL include

`projects/wave` reads results back to C++, and `projects/ray-cubes` ray traces with a camera.

## The ide

- **The graph:** a press selects a box, and shift adds one. A drag moves the boxes selected, a drag on the ground moves the graph, and shift with a drag there draws a select box. The wheel zooms about the pointer, and a second press on a box opens its file or goes inside it. `.` goes into the box selected, `,` up a level and `h` home. The arrows move the selection, delete removes it and escape lets go; control with a selects all, with z undoes, and with shift too redoes. A right press opens the menu of what is under the pointer.
- **The terminal:** Tab completes, and up and down go through the history. `help <word>` lists the lines a group holds, as `help param`.
