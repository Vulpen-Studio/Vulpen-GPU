// What a file needs to read alike in C++ and GLSL, so a contract's struct is written once
// and both include it (C02), as contracts/Corner.h, in place of a .glsl and a .h held
// equal: a struct of floats, ints, uints and vectors of them, by GLSL's names, which C++
// reads through glm. VP_BOTH_BEGIN and VP_BOTH_END open and close it, giving C++ the
// view's namespace and those names, and GLSL nothing; GpuLayout.glsl's VP_READS,
// VP_WRITES or VP_BUFFER names its buffer, and tells C++ the struct is its shaders' text.
// The loader holds the two to one size (RA03): a shader lays a vec2 at a multiple of 8
// bytes and a vec3 or vec4 at a multiple of 16, and rounds the struct up so, where C++
// packs them at 4, so the members are ordered and filled until both agree. Two members
// no size tells, each refused at build: a bool, by the code rules, and one C++ aligns to
// 8 bytes, as a double, by element_of.
//
// "There is neither Jew nor Greek, there is neither bond nor free, there is neither male
// nor female: for ye are all one in Christ Jesus." Galatians 3:28
#ifndef VP_BOTH_H
#define VP_BOTH_H

#ifdef __cplusplus

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <cstdint>
#include <type_traits>

// GLSL's names for what a buffer's element holds, in the view's namespace (VP_VIEW), so
// each view's structs stay its own in one binary.
#define VP_BOTH_BEGIN                                                                    \
  namespace VP_VIEW {                                                                    \
  using ::glm::ivec2;                                                                    \
  using ::glm::ivec3;                                                                    \
  using ::glm::ivec4;                                                                    \
  using ::glm::uvec2;                                                                    \
  using ::glm::uvec3;                                                                    \
  using ::glm::uvec4;                                                                    \
  using ::glm::vec2;                                                                     \
  using ::glm::vec3;                                                                     \
  using ::glm::vec4;                                                                     \
  using uint = ::std::uint32_t;
#define VP_BOTH_END }

// Declared, never defined: the loader's element_of finds it by the struct, and so reads
// the struct as the text its shaders compile.
#define VP_READS(Name, Element) ::std::true_type vp_both_read(const Element *)
#define VP_WRITES(Name, Element) ::std::true_type vp_both_read(const Element *)
#define VP_BUFFER(Name, Element) ::std::true_type vp_both_read(const Element *)

#else

#define VP_BOTH_BEGIN
#define VP_BOTH_END

#endif

#endif
