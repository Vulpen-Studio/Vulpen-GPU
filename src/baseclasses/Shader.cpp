#include "baseclasses/Shader.h"

#include "baseclasses/Fail.h"

#include <algorithm>
#include <climits>
#include <format>
#include <fstream>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace VP {

namespace {

// The numbers reflection reads, as the SPIR-V specification defines them.
namespace spirv {

// "Jesus saith unto him, Have I been so long time with you, and yet hast thou not known
// me, Philip? he that hath seen me hath seen the Father; and how sayest thou then, Shew
// us the Father?" John 14:9

constexpr std::uint32_t magic = 0x07230203;
constexpr std::size_t header_words = 5;
constexpr std::uint32_t word_count_shift = 16;
constexpr std::uint32_t opcode_mask = 0xffff;
constexpr std::uint32_t op_name = 5;
constexpr std::uint32_t op_member_name = 6;
constexpr std::uint32_t op_execution_mode = 16;
constexpr std::uint32_t op_type_int = 21;
constexpr std::uint32_t op_type_float = 22;
constexpr std::uint32_t op_type_vector = 23;
constexpr std::uint32_t op_type_image = 25;
constexpr std::uint32_t op_type_array = 28;
constexpr std::uint32_t op_type_runtime_array = 29;
constexpr std::uint32_t op_type_struct = 30;
constexpr std::uint32_t op_type_pointer = 32;
constexpr std::uint32_t op_function_parameter = 55;
constexpr std::uint32_t op_function_call = 57;
constexpr std::uint32_t op_variable = 59;
constexpr std::uint32_t op_load = 61;
constexpr std::uint32_t op_store = 62;
constexpr std::uint32_t op_copy_memory = 63;
constexpr std::uint32_t op_access_chain = 65;
constexpr std::uint32_t op_in_bounds_access_chain = 66;
constexpr std::uint32_t op_ptr_access_chain = 67;
constexpr std::uint32_t op_in_bounds_ptr_access_chain = 70;
constexpr std::uint32_t op_composite_extract = 81;
constexpr std::uint32_t op_copy_object = 83;
constexpr std::uint32_t op_convert_u_to_ptr = 120;
constexpr std::uint32_t op_bitcast = 124;
constexpr std::uint32_t op_atomic_store = 228;
// The atomics that write, each with its pointer third: exchange to xor in one run.
constexpr std::uint32_t op_atomic_exchange = 229;
constexpr std::uint32_t op_atomic_xor = 242;
constexpr std::uint32_t op_atomic_f_min = 5614;
constexpr std::uint32_t op_atomic_f_max = 5615;
constexpr std::uint32_t op_atomic_f_add = 6035;
constexpr std::uint32_t op_decorate = 71;
constexpr std::uint32_t op_member_decorate = 72;
constexpr std::uint32_t mode_local_size = 17;
constexpr std::uint32_t decoration_array_stride = 6;
constexpr std::uint32_t decoration_non_writable = 24;
constexpr std::uint32_t decoration_non_readable = 25;
constexpr std::uint32_t decoration_location = 30;
constexpr std::uint32_t decoration_binding = 33;
constexpr std::uint32_t decoration_descriptor_set = 34;
constexpr std::uint32_t decoration_offset = 35;
constexpr std::uint32_t storage_input = 1;
constexpr std::uint32_t storage_uniform = 2;
constexpr std::uint32_t storage_output = 3;
constexpr std::uint32_t storage_push_constant = 9;
constexpr std::uint32_t storage_physical_storage_buffer = 5349;
// An image type's operands, past its opcode: whether a sampler or a store reaches it, and
// its format, an index into the formats' names as GLSL gives them.
constexpr std::size_t image_sampled = 6;
constexpr std::size_t image_format = 7;
constexpr std::uint32_t sampled_no = 2;
constexpr std::array<std::string_view, 16> image_formats{"no",
                                                         "rgba32f",
                                                         "rgba16f",
                                                         "r32f",
                                                         "rgba8",
                                                         "rgba8_snorm",
                                                         "rg32f",
                                                         "rg16f",
                                                         "r11f_g11f_b10f",
                                                         "r16f",
                                                         "rgba16",
                                                         "rgb10_a2",
                                                         "rg16",
                                                         "rg8",
                                                         "r16",
                                                         "r8"};
// Its universal limits: the most members a struct holds.
constexpr std::uint32_t struct_members_most = 16383;
} // namespace spirv

constexpr std::uint32_t scalar_bytes = 4;
// A buffer is a 64-bit device address in the pass block (RV02).
constexpr std::uint32_t address_bytes = sizeof(std::uint64_t);
constexpr std::uint32_t std140_block_alignment = 16;
// How GLSL starts the names of its built-ins, which are no ports.
constexpr std::string_view built_in = "gl_";

struct Member {
  std::string name;
  std::uint32_t offset = 0;
  bool non_writable = false;
  bool non_readable = false;
};

// What one pass over the words collects, by result id. A type keeps its opcode first,
// then the operands after its result id.
struct Module {
  std::unordered_map<std::uint32_t, std::string> names;
  std::unordered_map<std::uint32_t, std::vector<Member>> members;
  std::unordered_map<std::uint32_t, std::vector<std::uint32_t>> types;
  std::unordered_map<std::uint32_t, std::uint32_t> strides, sets, bindings, locations;
  std::vector<std::pair<std::uint32_t, std::uint32_t>> uniforms; // pointer type, variable
  std::vector<std::uint32_t> push_constants;                     // pointer types
  // Pointer type, variable.
  std::vector<std::pair<std::uint32_t, std::uint32_t>> outputs, inputs;
  std::array<std::uint32_t, 3> workgroup_size{};
  // The type of each pointer a load, a parameter, a call or a member taken from a value
  // makes, and the block of the buffer each pointer into a read-only one reaches; the
  // blocks a store or an atomic writes through one, those cast to a buffer that writes,
  // whose type hides them from then on, and those made from a number, which no
  // declaration follows at all. glslang lets a shader write a buffer_reference it
  // declares readonly, while the engine places the barriers from that declaration (V10).
  std::unordered_map<std::uint32_t, std::uint32_t> pointer_types, read_only;
  std::vector<std::uint32_t> written_read_only, cast_read_only, from_number;
  std::vector<std::string_view> stores; // the formats of the images it stores into

  // An index past what SPIR-V allows comes only from a damaged file, which would ask for
  // gigabytes, or past index + 1 wrapping to 0, write beyond the list.
  Member &member(std::uint32_t type, std::uint32_t index) {
    if (index >= spirv::struct_members_most)
      fail("a struct's member {} is past the {} SPIR-V allows",
           index,
           spirv::struct_members_most);
    std::vector<Member> &list = members[type];
    if (list.size() <= index)
      list.resize(index + 1);
    return list[index];
  }
};

std::uint32_t at(std::span<const std::uint32_t> operands, std::size_t index) {
  if (index >= operands.size())
    throw std::runtime_error("SPIR-V instruction is shorter than its opcode needs");
  return operands[index];
}

// UTF-8, four bytes to a word, low byte first, ending in a nul.
std::string literal(std::span<const std::uint32_t> words) {
  std::string text;
  for (const std::uint32_t word : words)
    for (std::size_t byte = 0; byte < sizeof word; ++byte) {
      const char character = static_cast<char>(word >> (CHAR_BIT * byte));
      if (character == '\0')
        return text;
      text += character;
    }
  return text;
}

void decorate(Module &module, std::span<const std::uint32_t> operands) {
  const std::uint32_t target = at(operands, 0);
  switch (at(operands, 1)) {
    case spirv::decoration_array_stride:
      module.strides[target] = at(operands, 2);
      break;
    case spirv::decoration_descriptor_set:
      module.sets[target] = at(operands, 2);
      break;
    case spirv::decoration_binding:
      module.bindings[target] = at(operands, 2);
      break;
    case spirv::decoration_location:
      module.locations[target] = at(operands, 2);
      break;
  }
}

void decorate_member(Module &module, std::span<const std::uint32_t> operands) {
  Member &member = module.member(at(operands, 0), at(operands, 1));
  switch (at(operands, 2)) {
    case spirv::decoration_offset:
      member.offset = at(operands, 3);
      break;
    case spirv::decoration_non_writable:
      member.non_writable = true;
      break;
    case spirv::decoration_non_readable:
      member.non_readable = true;
      break;
  }
}

// The block of the buffer a type points to; 0 for any other type.
std::uint32_t buffer_of(const Module &module, std::uint32_t type_id) {
  const auto pointed = module.types.find(type_id);
  return pointed != module.types.end() &&
                 pointed->second.at(0) == spirv::op_type_pointer &&
                 pointed->second.at(1) == spirv::storage_physical_storage_buffer
             ? pointed->second.at(2)
             : 0;
}

bool declared_read_only(const Module &module, std::uint32_t block) {
  const auto members = module.members.find(block);
  return members != module.members.end() && !members->second.empty() &&
         members->second.front().non_writable;
}

// The block of the read-only buffer a pointer reaches into; 0 for any other pointer.
std::uint32_t read_only_block(const Module &module, std::uint32_t pointer) {
  if (const auto into = module.read_only.find(pointer); into != module.read_only.end())
    return into->second;
  const auto type = module.pointer_types.find(pointer);
  const std::uint32_t block =
      type == module.pointer_types.end() ? 0 : buffer_of(module, type->second);
  return declared_read_only(module, block) ? block : 0;
}

// A cast whose result is a buffer. From a number, as a uvec2, it is one no declaration
// follows; from a read-only buffer to one that is not, it sheds the declaration. A
// number taken from a buffer harms nothing.
void casts(Module &module, std::uint32_t type_id, std::uint32_t from) {
  const std::uint32_t to = buffer_of(module, type_id);
  if (to == 0)
    return;
  const auto type = module.pointer_types.find(from);
  if (type == module.pointer_types.end() || buffer_of(module, type->second) == 0)
    module.from_number.push_back(to);
  else if (const std::uint32_t block = read_only_block(module, from);
           block != 0 && !declared_read_only(module, to))
    module.cast_read_only.push_back(block);
}

// A store, an atomic or a copy writing through a pointer into a read-only buffer.
void writes(Module &module, std::uint32_t pointer) {
  if (const std::uint32_t block = read_only_block(module, pointer); block != 0)
    module.written_read_only.push_back(block);
}

// An image a shader loads to store into it, as an image declared writeonly is loaded for
// nothing else; its format, once.
void stores(Module &module, std::uint32_t type_id) {
  const auto type = module.types.find(type_id);
  if (type == module.types.end() || type->second.at(0) != spirv::op_type_image ||
      at(type->second, spirv::image_sampled) != spirv::sampled_no)
    return;
  const std::uint32_t format = at(type->second, spirv::image_format);
  const std::string_view named = format < spirv::image_formats.size()
                                     ? spirv::image_formats[format]
                                     : spirv::image_formats.front();
  if (std::ranges::find(module.stores, named) == module.stores.end())
    module.stores.push_back(named);
}

void read(Module &module, std::uint32_t opcode, std::span<const std::uint32_t> operands) {
  if (opcode >= spirv::op_atomic_exchange && opcode <= spirv::op_atomic_xor)
    return writes(module, at(operands, 2));
  switch (opcode) {
    case spirv::op_load:
      stores(module, at(operands, 0));
      [[fallthrough]];
    case spirv::op_function_parameter:
    case spirv::op_function_call:
    case spirv::op_composite_extract:
      module.pointer_types[at(operands, 1)] = at(operands, 0);
      break;
    case spirv::op_bitcast:
      casts(module, at(operands, 0), at(operands, 2));
      module.pointer_types[at(operands, 1)] = at(operands, 0);
      break;
    case spirv::op_convert_u_to_ptr:
      if (const std::uint32_t to = buffer_of(module, at(operands, 0)); to != 0)
        module.from_number.push_back(to);
      break;
    case spirv::op_access_chain:
    case spirv::op_in_bounds_access_chain:
    case spirv::op_ptr_access_chain:
    case spirv::op_in_bounds_ptr_access_chain:
    case spirv::op_copy_object:
      if (const std::uint32_t block = read_only_block(module, at(operands, 2));
          block != 0)
        module.read_only[at(operands, 1)] = block;
      break;
    case spirv::op_store:
    case spirv::op_copy_memory:
    case spirv::op_atomic_store:
      writes(module, at(operands, 0));
      break;
    case spirv::op_atomic_f_min:
    case spirv::op_atomic_f_max:
    case spirv::op_atomic_f_add:
      writes(module, at(operands, 2));
      break;
    case spirv::op_name: {
      const std::uint32_t id = at(operands, 0);
      module.names[id] = literal(operands.subspan(1));
      break;
    }
    case spirv::op_member_name: {
      Member &member = module.member(at(operands, 0), at(operands, 1));
      member.name = literal(operands.subspan(2));
      break;
    }
    case spirv::op_execution_mode:
      if (at(operands, 1) == spirv::mode_local_size) {
        module.workgroup_size = {at(operands, 2), at(operands, 3), at(operands, 4)};
        // A dispatch's workgroups are its invocations divided by this size, so a damaged
        // file's zero would end the process there.
        if (std::ranges::find(module.workgroup_size, 0u) != module.workgroup_size.end())
          fail("its local size {} by {} by {} holds no "
               "invocation",
               module.workgroup_size[0],
               module.workgroup_size[1],
               module.workgroup_size[2]);
      }
      break;
    case spirv::op_type_int:
    case spirv::op_type_float:
    case spirv::op_type_vector:
    case spirv::op_type_image:
    case spirv::op_type_array:
    case spirv::op_type_runtime_array:
    case spirv::op_type_struct:
    case spirv::op_type_pointer: {
      std::vector<std::uint32_t> &type = module.types[at(operands, 0)];
      type.assign(1, opcode);
      type.insert(type.end(), operands.begin() + 1, operands.end());
      break;
    }
    case spirv::op_variable:
      if (at(operands, 2) == spirv::storage_uniform)
        module.uniforms.emplace_back(at(operands, 0), at(operands, 1));
      else if (at(operands, 2) == spirv::storage_push_constant)
        module.push_constants.push_back(at(operands, 0));
      else if (at(operands, 2) == spirv::storage_output)
        module.outputs.emplace_back(at(operands, 0), at(operands, 1));
      else if (at(operands, 2) == spirv::storage_input)
        module.inputs.emplace_back(at(operands, 0), at(operands, 1));
      break;
    case spirv::op_decorate:
      decorate(module, operands);
      break;
    case spirv::op_member_decorate:
      decorate_member(module, operands);
      break;
  }
}

// A type as GLSL names it, so C++ and the other end of a connection can be compared
// with it; empty for a type reflection does not name yet.
std::string glsl_name(const Module &module, std::uint32_t type_id) {
  const auto found = module.types.find(type_id);
  if (found == module.types.end())
    return {};
  const std::vector<std::uint32_t> &type = found->second;
  const bool scalar = type.size() > 1 && type[1] == CHAR_BIT * scalar_bytes;
  if (type[0] == spirv::op_type_float && scalar)
    return "float";
  if (type[0] == spirv::op_type_int && scalar)
    return type.at(2) ? "int" : "uint";
  if (type[0] == spirv::op_type_vector) {
    const std::string component = glsl_name(module, type.at(1));
    const std::string prefix = component == "float" ? "" : component.substr(0, 1);
    return component.empty() ? "" : std::format("{}vec{}", prefix, type.at(2));
  }
  if (type[0] == spirv::op_type_struct && module.names.contains(type_id))
    return module.names.at(type_id);
  return {};
}

// Bytes of a value C++ can set: a 32-bit scalar or a vector of them; 0 for any other.
std::uint32_t value_bytes(const Module &module, std::uint32_t type_id) {
  const auto found = module.types.find(type_id);
  if (found == module.types.end())
    return 0;
  const std::vector<std::uint32_t> &type = found->second;
  if (type[0] == spirv::op_type_vector)
    return type.at(2) * value_bytes(module, type.at(1));
  const bool scalar = type[0] == spirv::op_type_int || type[0] == spirv::op_type_float;
  return scalar && type.at(1) == CHAR_BIT * scalar_bytes ? scalar_bytes : 0;
}

// A struct's members as GLSL lays them out; none for any other type.
std::vector<Field> members_of(const Module &module, std::uint32_t type_id) {
  const std::vector<std::uint32_t> &type = module.types.at(type_id);
  std::vector<Field> members;
  if (type[0] != spirv::op_type_struct)
    return members;
  for (std::size_t index = 1; index < type.size(); ++index) {
    const Member &member = module.members.at(type_id).at(index - 1);
    members.push_back({.name = member.name,
                       .type = glsl_name(module, type[index]),
                       .offset = member.offset});
  }
  return members;
}

// A buffer is a pointer to a block whose first member is a runtime array: the array's
// stride is the element size, and the member's qualifier says how the shader uses it.
Field describe_buffer(const Module &module, Field field, std::uint32_t block) {
  const std::vector<std::uint32_t> &array = module.types.at(module.types.at(block).at(1));
  if (array.at(0) != spirv::op_type_runtime_array)
    fail("buffer {} must hold one runtime array, such as float at[]", field.name);
  const Member &data = module.members.at(block).at(0);
  field.type = glsl_name(module, array.at(1));
  field.members = members_of(module, array.at(1));
  field.stride = module.strides.at(module.types.at(block).at(1));
  field.access = data.non_writable   ? Access::read
                 : data.non_readable ? Access::write
                                     : Access::read_write;
  return field;
}

// A field of a type no pass block holds: the shader's own mistake, not its file's.
struct Untaken : std::runtime_error {
  using std::runtime_error::runtime_error;
};

Field describe(const Module &module, const Member &member, std::uint32_t type_id) {
  const std::vector<std::uint32_t> &type = module.types.at(type_id);
  if (type[0] == spirv::op_type_pointer &&
      type.at(1) == spirv::storage_physical_storage_buffer)
    return describe_buffer(
        module, {.name = member.name, .offset = member.offset}, type.at(2));
  if (const std::string name = glsl_name(module, type_id);
      name == texture_type || name == image_type || name == depth_test_type ||
      name == depth_write_type)
    return {.name = member.name, .type = name, .offset = member.offset};
  if (value_bytes(module, type_id) == 0)
    throw Untaken(std::format(
        "its pass block's field {} is of a type none takes, as an array, a matrix and a "
        "struct are: use float, int, uint, a vector of them, a buffer, a Texture, an "
        "Image, a DepthTest or a DepthWrite",
        member.name));
  return {
      .name = member.name, .type = glsl_name(module, type_id), .offset = member.offset};
}

// Where a field ends in its block. An offset near the top of 32 bits comes only from a
// damaged file; its end, or the block's size rounded up, would wrap to the block's
// start, and C++ would write the field far outside the block.
std::uint32_t end_of(const Field &field, std::uint32_t bytes) {
  if (std::uint64_t{field.offset} + bytes + std140_block_alignment - 1 > UINT32_MAX)
    fail("field {} at offset {} ends past what a block's 32 bits count",
         field.name,
         field.offset);
  return field.offset + bytes;
}

// The pass block's fields, and its size rounded up to a whole std140 block.
std::pair<std::vector<Field>, std::uint32_t> pass_block(const Module &module) {
  for (const auto &[pointer, variable] : module.uniforms) {
    const auto set = module.sets.find(variable);
    const auto binding = module.bindings.find(variable);
    if (set == module.sets.end() || set->second != pass_set ||
        binding == module.bindings.end() || binding->second != pass_binding)
      continue;
    const std::uint32_t block = module.types.at(pointer).at(2);
    const std::vector<std::uint32_t> &members = module.types.at(block);
    std::vector<Field> fields;
    std::uint32_t end = 0;
    for (std::size_t index = 1; index < members.size(); ++index) {
      const Field &field = fields.emplace_back(
          describe(module, module.members.at(block).at(index - 1), members[index]));
      // A Texture, an Image and a depth hold a slot as a uint.
      const std::uint32_t bytes = field.buffer() ? address_bytes
                                  : field.texture() || field.image() || field.depth()
                                      ? scalar_bytes
                                      : value_bytes(module, members[index]);
      end = std::max(end, end_of(field, bytes));
    }
    const std::uint32_t size = (end + std140_block_alignment - 1) /
                               std140_block_alignment * std140_block_alignment;
    return {std::move(fields), size};
  }
  return {};
}

// The block the push constant's one member points to, described as the pass block's
// fields are, and its size. A shader has no other push constant, since every pass pushes
// this one address (RV02).
std::pair<std::vector<Field>, std::uint32_t> frame_block(const Module &module) {
  if (module.push_constants.empty())
    return {};
  const std::uint32_t push = module.types.at(module.push_constants.front()).at(2);
  const std::vector<std::uint32_t> &members = module.types.at(push);
  const auto address =
      members.size() == 2 ? module.types.find(members[1]) : module.types.end();
  if (module.push_constants.size() != 1 || address == module.types.end() ||
      address->second.at(0) != spirv::op_type_pointer ||
      address->second.at(1) != spirv::storage_physical_storage_buffer)
    throw std::runtime_error("its push constant is not the frame block's address, as "
                             "baseclasses/GpuLayout.glsl declares it (RV02)");
  const std::uint32_t block = address->second.at(2);
  const std::vector<std::uint32_t> &block_members = module.types.at(block);
  std::vector<Field> fields;
  std::uint32_t end = 0;
  for (std::size_t index = 1; index < block_members.size(); ++index) {
    fields.push_back(
        describe(module, module.members.at(block).at(index - 1), block_members[index]));
    end = std::max(end, end_of(fields.back(), value_bytes(module, block_members[index])));
  }
  return {std::move(fields), end};
}

// A varying's type as GLSL names it, an array's with [] after its element's, as a
// tessellation or a geometry stage takes a varying one a corner.
std::string varying_name(const Module &module, std::uint32_t type_id) {
  const auto found = module.types.find(type_id);
  if (found == module.types.end() || found->second[0] != spirv::op_type_array)
    return glsl_name(module, type_id);
  const std::string element = varying_name(module, found->second.at(1));
  return element.empty() ? element : element + "[]";
}

// What the shader writes out of its stage or reads in, by name; a built-in, or a block
// GLSL leaves unnamed, is none.
std::vector<Varying>
varyings_of(const Module &module,
            const std::vector<std::pair<std::uint32_t, std::uint32_t>> &variables) {
  std::vector<Varying> varyings;
  for (const auto &[pointer, variable] : variables) {
    const auto name = module.names.find(variable);
    if (name == module.names.end() || name->second.empty() ||
        name->second.starts_with(built_in))
      continue;
    const auto location = module.locations.find(variable);
    varyings.push_back(
        {.name = name->second,
         .location = location == module.locations.end() ? 0 : location->second,
         .type = varying_name(module, module.types.at(pointer).at(2))});
  }
  return varyings;
}

std::vector<std::uint32_t> read_words(const std::filesystem::path &spirv) {
  std::ifstream file(spirv, std::ios::binary | std::ios::ate);
  if (!file)
    fail("{} cannot be read", spirv.string());
  // A folder opens too, and tells a size no memory holds.
  if (std::error_code unread; !std::filesystem::is_regular_file(spirv, unread))
    fail("{} is no file", spirv.string());
  std::vector<std::uint32_t> words(static_cast<std::size_t>(file.tellg()) /
                                   sizeof(std::uint32_t));
  file.seekg(0);
  file.read(reinterpret_cast<char *>(words.data()),
            static_cast<std::streamsize>(words.size() * sizeof(std::uint32_t)));
  return words;
}

// What reflection refuses names no file, as only a damaged file gets there; the file is
// named here, as the refusals of its words name it (A02). A field no pass block takes is
// a person's to change, so it names the shader they wrote, the SPIR-V's name without its
// last extension.
template <class Reflect>
void naming(const std::filesystem::path &spirv, const Reflect &reflect) {
  try {
    reflect();
  } catch (const Untaken &refused) {
    fail("{}: {}", spirv.stem().string(), refused.what());
  } catch (const std::exception &refused) {
    fail("{} is damaged: {}", spirv.string(), refused.what());
  }
}

} // namespace

Shader::Shader(const std::filesystem::path &spirv) : _words(read_words(spirv)) {
  if (_words.size() < spirv::header_words || _words[0] != spirv::magic)
    fail("{} is not SPIR-V", spirv.string());
  Module module;
  for (std::size_t word = spirv::header_words; word < _words.size();) {
    const std::uint32_t count = _words[word] >> spirv::word_count_shift;
    if (count == 0 || word + count > _words.size())
      fail("{} is truncated", spirv.string());
    naming(spirv, [&] {
      read(module,
           _words[word] & spirv::opcode_mask,
           std::span<const std::uint32_t>(_words).subspan(word + 1, count - 1));
    });
    word += count;
  }
  naming(spirv, [&] {
    _workgroup_size = module.workgroup_size;
    _stores = std::move(module.stores);
    _outputs = varyings_of(module, module.outputs);
    _inputs = varyings_of(module, module.inputs);
    std::tie(_fields, _block_size) = pass_block(module);
    std::tie(_frame, _frame_size) = frame_block(module);
  });
  const auto named = [&](std::uint32_t block) {
    const auto name = module.names.find(block);
    return name == module.names.end() ? std::string("buffer") : name->second;
  };
  // Named by its source, as Sum.comp, which is what the person wrote it in.
  if (!module.written_read_only.empty())
    fail("{} writes a {}, a buffer VP_READS declares read only, so no barrier guards the "
         "write (V10): declare it VP_BUFFER to read and write it, or VP_WRITES",
         spirv.stem().string(),
         named(module.written_read_only.front()));
  if (!module.cast_read_only.empty())
    fail("{} casts a {}, a buffer VP_READS declares read only, to one that writes, so no "
         "barrier guards a write through it (V10): declare it VP_BUFFER, or cast it to "
         "a buffer VP_READS declares",
         spirv.stem().string(),
         named(module.cast_read_only.front()));
  if (!module.from_number.empty())
    fail("{} makes a {} from a number, a buffer no declaration follows, so no barrier "
         "guards it (V10): reach a buffer through the pass block, and an element of it "
         "by its index",
         spirv.stem().string(),
         named(module.from_number.front()));
}

std::span<const std::uint32_t> Shader::words() const {
  return _words;
}

const std::vector<Field> &Shader::fields() const {
  return _fields;
}

std::uint32_t Shader::block_size() const {
  return _block_size;
}

const std::vector<Field> &Shader::frame() const {
  return _frame;
}

std::uint32_t Shader::frame_size() const {
  return _frame_size;
}

const std::array<std::uint32_t, 3> &Shader::workgroup_size() const {
  return _workgroup_size;
}

const std::vector<Varying> &Shader::outputs() const {
  return _outputs;
}

const std::vector<Varying> &Shader::inputs() const {
  return _inputs;
}

const std::vector<std::string_view> &Shader::stores() const {
  return _stores;
}

} // namespace VP
