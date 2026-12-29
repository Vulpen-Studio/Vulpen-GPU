// The GPU layout, declared once for every shader. C++ never keeps a copy: it reads the
// layout back from SPIR-V reflection.
//
// A node's values and buffers live in the pass block its shader declares as
// `layout(set = 1, binding = 0) uniform Pass { ... } pass;`. The loader fills each field
// from the node's param of that name, from the node's C++, or, for a buffer, from a
// connection, and refuses a field that nothing fills (A02).
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_nonuniform_qualifier : require

// Buffers are device addresses (RV02), each declared in one line by its name and what
// an element is, as VP_READS(Corners, Corner); a shader reaches its elements as at[].
// The qualifier in the macro's name is the node's declaration of what it reads and
// writes; the engine places the barriers from it (V10).
#define VP_READS(Name, Element)                                                          \
  layout(buffer_reference, std430) readonly buffer Name {                                \
    Element at[];                                                                        \
  }
#define VP_WRITES(Name, Element)                                                         \
  layout(buffer_reference, std430) writeonly buffer Name {                               \
    Element at[];                                                                        \
  }
#define VP_BUFFER(Name, Element)                                                         \
  layout(buffer_reference, std430) buffer Name {                                         \
    Element at[];                                                                        \
  }

VP_READS(FloatsIn, float);
VP_WRITES(FloatsOut, float);
VP_BUFFER(Floats, float);

// "Who, being in the form of God, thought it not robbery to be equal with God:"
// Philippians 2:6

// A draw's instance count, counted on the GPU: a dispatch adds to it, as
// atomicAdd(pass.drawn.at[0].instance_count, 1), and a draw whose instance_count names
// a DrawCountsIn of its pass block draws that many instances, read there
// (vkCmdDrawIndirect), so the CPU never waits to learn it (VK03). Vulpen zeroes it
// before each frame's passes; only the first element counts.
struct DrawCount {
  uint instance_count;
};

VP_READS(DrawCountsIn, DrawCount);
VP_BUFFER(DrawCounts, DrawCount);

// What every pass may read about the frame; the push constant holds its address (RV02).
// The engine writes each member by its name, at the offset reflection gives it (RA03).
layout(buffer_reference, std430) readonly buffer FrameBlock {
  uvec2 resolution; // a draw's image's in pixels, else the window's, or without one
                    // --size's; else zero
  vec2 cursor;      // the pointer, in pixels from the top left; zero until it moves
  float time;       // seconds, from the frame index at the run's rate, so a replay
                    // matches (C01); a float steps coarser than a frame after about 3 days
  uint index;       // the frame, as the node's C++ counts it; wraps after 2^32
  uint seconds;     // the time's whole seconds, which wrap after 2^32, and
  float fraction;   // the rest of a second, 0 to 1: exact however long the run. What
                    // moves evenly for days wraps them by its own period, as
                    // float(frame.seconds % 60u) + frame.fraction
};

layout(push_constant) uniform Push {
  FrameBlock frame;
};

// Every image a shader samples, and the static samplers (RV02). A pass block names an
// image by a Texture, its slot in textures[], which the loader fills from the node's C++
// or a connection. Slot 0 means unbound, and samples as nothing.
layout(set = 0, binding = 0) uniform texture2D textures[];
layout(set = 0, binding = 1) uniform sampler samplers[];

struct Texture {
  uint index;
};

// samplers[0] to samplers[3], as the engine makes them.
const uint linear_clamp = 0u;
const uint nearest_clamp = 1u;
const uint linear_repeat = 2u;
const uint nearest_repeat = 3u;

// At level 0, given, so no derivatives: every stage and every GPU samples alike
// (GLSL02). nonuniformEXT, since invocations may sample different images.
vec4 sample_linear(Texture image, vec2 uv) {
  if (image.index == 0u)
    return vec4(0.0);
  return textureLod(
      sampler2D(textures[nonuniformEXT(image.index)], samplers[linear_clamp]), uv, 0.0);
}

// The texel nearest uv, for an image read one pixel to one texel.
vec4 sample_nearest(Texture image, vec2 uv) {
  if (image.index == 0u)
    return vec4(0.0);
  return textureLod(
      sampler2D(textures[nonuniformEXT(image.index)], samplers[nearest_clamp]), uv, 0.0);
}

// Between the image's mip levels, level 0 the image and each next half the one before,
// as C++ uploaded them (mip_levels): for an image drawn smaller than it is, at the
// log2 of its texels a pixel. Given, so no derivatives, as above; past the last level the
// last.
vec4 sample_level(Texture image, vec2 uv, float level) {
  if (image.index == 0u)
    return vec4(0.0);
  return textureLod(
      sampler2D(textures[nonuniformEXT(image.index)], samplers[linear_clamp]), uv, level);
}

// A draw whose pass block holds one of these tests each fragment against the depth the
// draws before it left in its target this frame, keeping it where it lies as near or
// nearer: gl_Position's z / w, 0 near and 1 far, which each frame clears to 1. A
// DepthWrite then leaves its own depth there, a DepthTest only tests, as a surface seen
// through does. A view's window has a depth for its draws to share; an image a draw
// renders into has one while that draw declares it. A draw without one stacks over what
// came before, in graph order. Its index is 0: the declaration is all a draw needs. Its
// name is a port too: a connection from it to a later pass's Texture hands that pass the
// depth of the image the draw renders into, which it reads by sample_nearest, as some
// GPUs cannot filter a depth.
struct DepthTest {
  uint index;
};

struct DepthWrite {
  uint index;
};

// Every image a dispatch stores into (RV02), each also in textures[] at the same slot, so
// a pass after it samples it through a Texture of that index. A pass block names one by
// an Image, which the engine makes zeroed, at the size a param of the Image's name gives,
// as param = heights=256,256, or else at the frame's, in the format the node's image word
// gives it. A store's format must match its image's, so the array is declared once a
// format, named by how GLSL names it: images[] for R8G8B8A8_UNORM, the default, and
// VP_STORES below for the others. The loader refuses a store that matches no image of its
// pass block, and a format this GPU cannot store into or filter (GLSL02): every GPU
// stores R8G8B8A8_UNORM, R16G16B16A16_SFLOAT and the 32-bit floats, and nearly every one
// the rest, but some cannot filter 32-bit floats.
layout(set = 0, binding = 2, rgba8) uniform writeonly image2D images[];

struct Image {
  uint index;
};

// The image's size in pixels, whatever its format, read where textures[] holds it too;
// zero for an unbound one, slot 0. An Image comes from the pass block, the same for every
// invocation, as indexing without nonuniformEXT asks.
ivec2 image_size(Image image) {
  if (image.index == 0u)
    return ivec2(0);
  return textureSize(sampler2D(textures[image.index], samplers[nearest_clamp]), 0);
}

// color at pixel, from the top left; nothing into an unbound image, and nothing outside
// it, which no GPU then writes differently (GLSL02).
bool stores_at(Image image, ivec2 pixel) {
  return all(greaterThanEqual(pixel, ivec2(0))) && all(lessThan(pixel, image_size(image)));
}

void store(Image image, ivec2 pixel, vec4 color) {
  if (stores_at(image, pixel))
    imageStore(images[image.index], pixel, color);
}

// The same into an image of another format, as store_rgba16f(pass.canvas, pixel, color)
// into an R16G16B16A16_SFLOAT one: each its array and its store, which takes as many
// channels as the format holds.
#define VP_STORES(store_as, format, Color, color)                                        \
  layout(set = 0, binding = 2, format) uniform writeonly image2D images_##format[];      \
  void store_as(Image image, ivec2 pixel, Color value) {                                 \
    if (stores_at(image, pixel))                                                         \
      imageStore(images_##format[image.index], pixel, color);                            \
  }
VP_STORES(store_r8, r8, float, vec4(value)) // R8_UNORM
VP_STORES(store_rg8, rg8, vec2, vec4(value, 0.0, 0.0)) // R8G8_UNORM
VP_STORES(store_rgb10_a2, rgb10_a2, vec4, value) // A2B10G10R10_UNORM_PACK32
VP_STORES(store_r16, r16, float, vec4(value)) // R16_UNORM
VP_STORES(store_rgba16, rgba16, vec4, value) // R16G16B16A16_UNORM
VP_STORES(store_r16f, r16f, float, vec4(value)) // R16_SFLOAT
VP_STORES(store_rg16f, rg16f, vec2, vec4(value, 0.0, 0.0)) // R16G16_SFLOAT
VP_STORES(store_rgba16f, rgba16f, vec4, value) // R16G16B16A16_SFLOAT
// B10G11R11_UFLOAT_PACK32, for light without alpha at half the size of rgba16f
VP_STORES(store_r11f_g11f_b10f, r11f_g11f_b10f, vec3, vec4(value, 1.0))
VP_STORES(store_r32f, r32f, float, vec4(value)) // R32_SFLOAT
VP_STORES(store_rg32f, rg32f, vec2, vec4(value, 0.0, 0.0)) // R32G32_SFLOAT
VP_STORES(store_rgba32f, rgba32f, vec4, value) // R32G32B32A32_SFLOAT

// The two triangles of a quad, as its corners from the top left, so a draw of six
// vertices an instance places a rectangle an instance.
const int quad_vertices = 6;
const vec2 quad_corners[quad_vertices] = vec2[quad_vertices](
    vec2(0.0, 0.0), vec2(1.0, 0.0), vec2(0.0, 1.0),
    vec2(1.0, 0.0), vec2(1.0, 1.0), vec2(0.0, 1.0));

vec2 quad_corner(int vertex) {
  return quad_corners[vertex % quad_vertices];
}

// A point in pixels from the top left of what the draw renders into, where clip space
// puts it. Only a draw asks, and its resolution is the size of what it renders into, so
// never zero here.
vec4 pixel_clip(vec2 pixels) {
  return vec4(pixels / vec2(frame.resolution) * 2.0 - 1.0, 0.0, 1.0);
}
