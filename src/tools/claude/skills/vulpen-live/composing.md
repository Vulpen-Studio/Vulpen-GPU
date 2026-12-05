# Making things in Vulpen

How a person builds with Vulpen: nodes, their files, wires, the library, the ide and its input. Answer a how-to from this map first. Then read at most the one example it names, and give the person the lines to type or the code to write.

## Words

- **View, or project:** one manifest, `view.vlp`, and a folder for each node, as `projects/<name>/`. `view new <name>` makes one, `view load <name>` opens one, `view save` writes the manifest, `view list` names the views open.
- **Node:** `[node "name"]` in the manifest, and the folder of its name; `corners.top` is `corners/top/`. The files in a node's folder are its code:
  - a `.vert` and a `.frag` make a **draw** of `vertex_count` vertices, and `instance_count` instances;
  - a `.comp` makes a **compute** of `invocations` invocations;
  - a `.cpp` is its **operator**, C++ on the CPU: `bind` runs once, `cook` every frame before the node's shaders run.
  - A node may hold any of them together. A node with no files of its own, only nodes inside, is a group, which the graph shows as one box.
- **Param:** `param = key=value` under the node, a vector's parts joined by commas, as `param = color=1,0,0`. It fills the shader's pass-block field of that name, and C++ reads it as `node.param<float>("key")`. `param set <node> <key> <value>` changes it while it runs.
- **Connection, or wire:** `[connection "name"]`, then `from = a.port` and `to = b.port`. A port is a field of a node's pass block, or what its C++ binds, by that name. `connect a.port b.port` wires it while it runs, and `disconnect <name>` unwires it.
- **Contract:** what a wire carries when it is not floats or an image: a GLSL struct in the view's `contracts/X.glsl`, and its C++ mirror in `contracts/X.h`. **Shared code:** a header in `shared/` that C++ and GLSL both include.
- **Saving builds live.** Save a node's C++ or shader and the running Vulpen builds it and swaps it in. The log names a build's errors with `file:row`.
- **The library:** recipes to drop into a view, in `src/runtime/recipes/vulpen/library/`. A part is one job, as `parts/image/`; a component is parts wired together. `recipe list` names them, and `recipe drop <recipe> [<name>]` copies one into the view as a node to edit. `info <node>` shows a node's words, folder and files.

## A new node

`new <folder>/<Name>.cpp <folder>/<Name>.vert <folder>/<Name>.frag` makes node `<folder>` from the starter files: a triangle that runs at once. `new <folder>/<Name>.cpp <folder>/<Name>.comp` makes a compute node instead. Each file holds every way data can come in or go out, commented out and numbered alike in each file. Uncomment a number's lines in each file and save. The starters are in `src/runtime/recipes/vulpen/library/parts/files/start/` (`Name.vert.in`, `Name.frag.in`, `Name.comp.in`, `Name.cpp.in`):

- [1] a param from the person: `float speed;` in the pass block, `param set <node> speed 0.5`
- [2] a value C++ sets each frame: `float phase;`; C++ `node.value<float>("phase")`, then `frame.set(_phase, x)`
- [3] a buffer C++ writes, one element a vertex or invocation: `VP_READS(Vec4sIn, vec4);` above the pass block and `Vec4sIn points;` in it (only `FloatsIn`, `FloatsOut` and `Floats` come declared); C++ `node.upload<glm::vec4>("points")`, then `frame.write(_points)`
- [4] a buffer from another node, over a wire: `FloatsIn angles;` (example: `triangle-wire`)
- [5] results back to C++: `FloatsOut results;`; C++ `node.readback<float>("results")`, then `frame.read(_results)`
- [6] an image to sample: `Texture picture;`, read as `sample_linear(pass.picture, uv)`; filled by C++ `node.texture<glm::u8vec4>("picture")`, or by a wire, `connect <writer>.canvas <node>.picture`
- [7] an image a compute writes: `Image canvas;`, written as `store(pass.canvas, pixel, color)`, its size `image_size(pass.canvas)`
- [8] what a draw's vertex stage hands its fragment stage: a varying

Two lines write the fields for you, so a person need not type a declaration:

- `param declare <file> <type> [<name>]` writes a field into a shader's pass block (`param declare face/Face.frag float tint`), or a param's line into a `.cpp`. Tab lists the types.
- `connect declare <port> <file> <name>` writes the field that reads what a port writes, a `Texture` for an image and a buffer of its element for a buffer, then connects the port to it: `connect declare raster.canvas screen/Screen.frag picture`.

## Shaders

Every shader starts `#include "baseclasses/GpuLayout.glsl"`. Its ports and params are the fields of one block:

```glsl
layout(set = 1, binding = 0) uniform Pass {
  uint frames_per_turn; // a param
  FloatsIn angles;      // a wire from another node
} pass;
```

- A buffer's elements are `pass.angles.at[i]`. Floats come as `FloatsIn` to read and `FloatsOut` to write. A contract's come as `VP_READS(Corners, Corner);` or `VP_WRITES(Corners, Corner);` above the block, then `Corners corners;` in it.
- Every pass may read `frame.resolution` (pixels), `frame.cursor` (the pointer, in pixels), `frame.time` (seconds) and `frame.index` (the frame).
- A `.frag` writes `layout(location = 0) out vec4 pixel;`.
- A compute runs in one dimension: `invocations = N` in the manifest (`node set <node> invocations=65536`), 64 to a workgroup, as the starter's `layout(local_size_x = 64) in;`. For an image, step each invocation over the pixels, as `triangle-compute/raster/Raster.comp` does:

  ```glsl
  const ivec2 size = image_size(pass.canvas);
  const uint pixels = uint(size.x * size.y);
  const uint threads = gl_NumWorkGroups.x * gl_WorkGroupSize.x;
  for (uint i = gl_GlobalInvocationID.x; i < pixels; i += threads) {
    const ivec2 pixel = ivec2(i % uint(size.x), i / uint(size.x));
    store(pass.canvas, pixel, vec4(1.0));
  }
  ```
- GLSL loops are C's: `for (uint i = 0u; i < 3u; ++i) sum += pass.angles.at[i];`. A buffer does not carry its length, so loop to a count the node knows: a param, a constant, or `invocations`.

## How to

- **A vertex shader's value as the fragment's color:** in the `.vert`, `layout(location = 0) out vec3 color;` and set `color` in `main`; in the `.frag`, `layout(location = 0) in vec3 color;` and `pixel = vec4(color, 1.0);`. The rasterizer blends it across the face. Example: `projects/triangles/triangle-wire/face/`. With the vertex and fragment stages as two nodes, a wire joins them by the varying's name: `triangle-files` (`face.color` to `blend.color`).
- **A C++ struct into a compute shader:**
  - Write the struct twice, as a contract: `contracts/Corner.glsl` holds `struct Corner { vec4 position; vec4 color; };` and `VP_READS(Corners, Corner);`. `contracts/Corner.h` holds the same in glm types, with `members()`, as `triangle-files/contracts/Corner.h` shows; C++ writes the struct through it.
  - In C++: `_corners = node.upload<VP_VIEW::Corner>("corners", count);` in `bind`, then fill `frame.write(_corners)` in `cook`.
  - In the shader: `Corners corners;` in the pass block, read as `pass.corners.at[gl_GlobalInvocationID.x]`.
  - If the C++ and the shader are in one node, they join by the name. If they are in two, wire them. Examples: `triangle-files` (`contracts/Corner.*`, `corners/Corners.cpp`) and `triangle-cpp-raster`.
- **One node's image as another's texture:** the writer, a compute, declares `Image canvas;` and stores into it. The reader, a draw, declares `Texture picture;` and samples it. Then `connect writer.canvas reader.picture`. Example: `triangle-compute`. A picture file comes from the library's `picture` part (`recipe drop picture`, then `param set picture file <path>`), and the `image` part shows an image in a rect.
- **A loop over what a wire brings:** the reader declares `FloatsIn values;` in its pass block, and a param `uint count;` says how many, as a buffer does not carry its length:

  ```glsl
  float sum = 0.0;
  for (uint i = 0u; i < pass.count; ++i)
    sum += pass.values.at[i];
  ```

- **Composing:** start from the triangle that is nearest, wire nodes, and drop library parts for the jobs they do. A chain of passes is nodes wired output to input. Data stays on the GPU from node to node until C++ reads it back. The library has no effects such as blur: an effect is a node of your own. A compute declares `Texture picture;` for the image coming in and `Image canvas;` for the one going out, and a draw or the next pass reads its canvas. `view show <port>` shows an image port in the window.
- **Where a new node's files go:** in its folder in the view, named as the node is; the manifest never lists them. `new` makes the folder and its starter files. Saving builds it while Vulpen runs, and `run.sh` builds every node at start. Nothing else to set up.
- **The wires' look in the graph:** `ide: param set ide.desks.cli.graph.graph manhattan no` draws them straight. `ide: param unset ide.desks.cli.graph.graph manhattan` puts them back in their lanes. `ide: arrange` lays the boxes out anew.

## Learn from the triangles

Each project in `projects/triangles/` draws the same turning triangle, one idea further each time. Read its `view.vlp` first: its comments say what it adds.

- `triangle-shaders`: a node of GLSL alone
- `triangle-params`: params
- `triangle-wire`: a wire carrying floats from a compute to a draw
- `triangle-compute`: a wire carrying an image a compute fills
- `triangle`: C++ writing a buffer its own shaders draw
- `triangle-points`: nodes inside a node
- `triangle-files`: a C++ object between C++ nodes, a contract between C++ and GLSL, and a varying between a vertex and a fragment node
- `triangle-twin`: one header both C++ and GLSL include
- `triangle-cpp-raster`: the same raster on the CPU

`projects/wave` reads results back to C++, and `projects/ray-cubes` ray traces with a camera.

## The ide

It has panels: the editor, the graph, the output panel (what the views draw) and the terminal. Every button sends the line its label shows, so anything it does can be typed. The interface map below lists each control's line. From the cli, `ide: ` before a line sends it to the ide.

**The graph:**
- A press selects a box; shift adds one. A drag moves the boxes selected. A drag on the ground moves the graph, and shift with a drag there draws a select box.
- The wheel zooms about the pointer. A second press on a box opens its file, or goes inside it.
- `.` goes into the box selected and `,` goes up a level. `h` goes home.
- The arrows move the selection. Delete removes it, and escape lets go. Control with a selects all, control with z undoes, and with shift too redoes.
- A right press opens the menu of what is under the pointer.

**Keys anywhere** (from `src/runtime/recipes/vulpen/library/parts/keys/keymap.ini`):
- f2 terminal, f3 graph, f4 editor, f5 perform; f1 toggles perform mode, and shift with escape leaves it.
- control with s saves the file, and control with = or - zooms the text.
- f12 jumps to where the name at the editor's caret comes from.

**The terminal:** Tab completes, and up and down go through the history. `help <word>` lists the lines a group holds, as `help param`.
