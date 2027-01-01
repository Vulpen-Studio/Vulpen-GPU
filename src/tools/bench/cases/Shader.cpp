#include "baseclasses/Shader.cpp"

#include "baseclasses/Platform.h"
#include "runtime/Text.h"
#include "tools/bench/Bench.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <format>
#include <string>
#include <vector>

// baseclasses/Shader.cpp: SPIR-V reflection (RA03). The build's own shaders are the
// worlds: every one but the fail-loud test's reflects, those of src/tools/tests/mistakes
// say what they say, a row each, and a damaged copy of any, cut short or with a word
// changed, as a disk or a killed build may leave one, is refused naming its file, or
// read; never anything else (A02). They are the debug build's, as every preset compiles
// a shader alike and only a full build compiles the views'.

namespace VP::bench {

template <> struct Shown<Field> {
  static std::string text(const Field &field, Names &names) {
    std::string text = std::format("{} {} at {}", field.type, field.name, field.offset);
    if (field.buffer())
      text += std::format(" stride {} {}",
                          field.stride,
                          field.access == Access::read    ? "read"
                          : field.access == Access::write ? "write"
                                                          : "read_write");
    if (!field.members.empty())
      text += " members " + show(field.members, names);
    return text;
  }
};

template <> struct Shown<Varying> {
  static std::string text(const Varying &varying, Names &) {
    return std::format("{} {} at {}", varying.type, varying.name, varying.location);
  }
};

namespace {

std::filesystem::path build_folder(const Rows &rows) {
  return rows.repo() / "out" / "build" / "debug";
}

// Every shader the build compiled, by its path from the build's folder, sorted; the
// fail-loud test's mistakes alone or all but them.
std::vector<std::filesystem::path> shaders(const Rows &rows, bool mistakes) {
  std::vector<std::filesystem::path> found;
  const std::filesystem::path build = build_folder(rows);
  if (!std::filesystem::exists(build))
    return found;
  for (const auto &entry : std::filesystem::recursive_directory_iterator(build))
    if (entry.is_regular_file() && entry.path().extension() == ".spv") {
      const std::filesystem::path relative = entry.path().lexically_relative(build);
      if ((relative.generic_string().starts_with("views/mistakes/")) == mistakes &&
          !relative.generic_string().starts_with("bench/"))
        found.push_back(relative);
    }
  std::ranges::sort(found);
  return found;
}

std::string reflected(const Shader &shader) {
  Names names;
  return std::format("fields {} block {} frame {} frame_size {} workgroup {} outputs {} "
                     "inputs {}",
                     show(shader.fields(), names),
                     shader.block_size(),
                     show(shader.frame(), names),
                     shader.frame_size(),
                     show(shader.workgroup_size(), names),
                     show(shader.outputs(), names),
                     show(shader.inputs(), names)) +
         (shader.stores().empty() ? "" : " stores " + show(shader.stores(), names));
}

// A copy of the words damaged as the seed picks: cut after some word, one bit flipped,
// a word zeroed or filled, or an instruction's word count made huge.
std::string damaged(const std::string &bytes, Random &random, std::string &how) {
  std::string copy = bytes;
  const std::size_t words = copy.size() / 4;
  const std::size_t word = 5 + random.below(words > 5 ? words - 5 : 1);
  switch (random.below(5)) {
    case 0:
      copy.resize(word * 4);
      how = std::format("cut after word {}", word);
      break;
    case 1: {
      const std::size_t bit = random.below(32);
      copy[word * 4 + bit / 8] =
          static_cast<char>(copy[word * 4 + bit / 8] ^ (1 << (bit % 8)));
      how = std::format("word {} bit {} flipped", word, bit);
      break;
    }
    case 2:
      copy.replace(word * 4, 4, 4, '\0');
      how = std::format("word {} zeroed", word);
      break;
    case 3:
      copy.replace(word * 4, 4, 4, '\xff');
      how = std::format("word {} filled", word);
      break;
    default:
      copy[word * 4 + 3] = '\x7f'; // the high half of the first word is its word count
      how = std::format("word {} counts 32,000 words", word);
  }
  return copy;
}

// An instruction of a module made by hand: its count of words is set as it is packed.
struct Instruction {
  std::uint32_t opcode;
  std::vector<std::uint32_t> operands;
};

std::string module_of(const std::vector<Instruction> &instructions) {
  std::vector<std::uint32_t> words{spirv::magic, 0x00010300, 0, 100, 0};
  for (const Instruction &instruction : instructions) {
    words.push_back(static_cast<std::uint32_t>(instruction.operands.size() + 1)
                        << spirv::word_count_shift |
                    instruction.opcode);
    words.insert(words.end(), instruction.operands.begin(), instruction.operands.end());
  }
  return std::string(reinterpret_cast<const char *>(words.data()),
                     words.size() * sizeof(std::uint32_t));
}

std::vector<Instruction> with(std::vector<Instruction> first,
                              const std::vector<Instruction> &rest) {
  first.insert(first.end(), rest.begin(), rest.end());
  return first;
}

// A name of up to three characters, as the one word a literal holds it in.
std::uint32_t word(std::string_view name) {
  std::uint32_t packed = 0;
  std::memcpy(&packed, name.data(), std::min<std::size_t>(name.size(), 3));
  return packed;
}

void says(Rows &rows, std::string_view what, const std::string &bytes) {
  const std::filesystem::path file = rows.root() / "made.spv";
  Files::save(file, bytes);
  std::string said;
  try {
    said = reflected(Shader(file));
  } catch (...) {
    said = thrown();
  }
  rows.row(std::format("{} -> {}", what, said));
}

} // namespace

void cases(Bench &bench) {
  bench.check("Shader.cpp/Shader::Shader every shader of the build", [](Rows &rows) {
    std::string failing;
    const std::filesystem::path build = build_folder(rows);
    for (const std::filesystem::path &shader : shaders(rows, false)) {
      try {
        Shader reflect(build / shader);
      } catch (const std::exception &refused) {
        failing +=
            std::format("; {}: {}", shader.generic_string(), escaped(refused.what()));
      }
    }
    rows.row(failing.empty() ? "every shader of the build but the mistakes' reflects"
                             : "these are refused" + failing);
  });

  bench.check("Shader.cpp/Shader::Shader the mistakes' shaders", [](Rows &rows) {
    const std::filesystem::path build = build_folder(rows);
    for (const std::filesystem::path &shader : shaders(rows, true)) {
      std::string said;
      try {
        said = reflected(Shader(build / shader));
      } catch (const std::exception &refused) {
        said = "throws " + escaped(refused.what());
      }
      rows.row(std::format("{} -> {}", shader.generic_string(), said));
    }
  });

  // The first compute shader of the build with a word of its local size zeroed, each of
  // the three in turn, as a damaged file may hold it: a dispatch's workgroups are its
  // invocations divided by that size.
  bench.check("Shader.cpp/Shader::Shader a local size zeroed", [](Rows &rows) {
    const std::filesystem::path build = build_folder(rows);
    const std::vector<std::filesystem::path> all = shaders(rows, false);
    const auto compute =
        std::ranges::find_if(all, [](const std::filesystem::path &shader) {
          return shader.generic_string().ends_with(".comp.spv");
        });
    if (compute == all.end()) {
      rows.row("no compute shader: the debug build makes them");
      return;
    }
    const std::string bytes = Files::text(build / *compute);
    std::vector<std::uint32_t> words(bytes.size() / sizeof(std::uint32_t));
    std::memcpy(words.data(), bytes.data(), words.size() * sizeof(std::uint32_t));
    // OpExecutionMode (16) whose mode is LocalSize (17): x, y and z follow.
    std::size_t at = spirv::header_words;
    while (at + 5 < words.size() &&
           !((words[at] & spirv::opcode_mask) == spirv::op_execution_mode &&
             words[at + 2] == spirv::mode_local_size))
      at += std::max<std::size_t>(words[at] >> spirv::word_count_shift, 1);
    if (at + 5 >= words.size()) {
      rows.row(compute->generic_string() + " holds no local size");
      return;
    }
    const std::filesystem::path file = rows.root() / "zeroed.spv";
    for (std::size_t operand = 0; operand < 3; ++operand) {
      std::vector<std::uint32_t> zeroed = words;
      zeroed[at + 3 + operand] = 0;
      Files::save(file,
                  std::string(reinterpret_cast<const char *>(zeroed.data()),
                              zeroed.size() * sizeof(std::uint32_t)));
      std::string said;
      try {
        Names names;
        said = "workgroup " + show(Shader(file).workgroup_size(), names);
      } catch (...) {
        said = thrown();
      }
      rows.row(std::format("{}, its local size's {} zeroed -> {}",
                           compute->generic_string(),
                           "xyz"[operand],
                           said));
    }
  });

  // Modules made by hand, each of the few instructions its question needs: reflection
  // reads the words and never runs them, so a row stands at the exact edge it asks
  // about, which no shader of the build reaches: a limit and one past it, a type no
  // shader holds, and each way a write gets through a buffer declared read only (V10).
  bench.check("Shader.cpp/Shader::Shader words made by hand", [](Rows &rows) {
    enum : std::uint32_t {
      real = 1, // a float
      wide,     // a float or an int of 64 bits
      reals,
      wides,
      in, // a buffer declared read only, and a pointer to it
      in_pointer,
      loose, // a buffer that reads and writes
      loose_pointer,
      out, // a buffer of wides
      out_pointer,
      bare, // a struct of no member and no name
      image,
      pass,
      pass_pointer,
      variable,
      given,
      made,
      chain,
      other, // what nothing here declares
    };
    constexpr std::uint32_t buffer = spirv::storage_physical_storage_buffer;

    says(rows, "the header alone", module_of({}));
    says(rows, "three words of the header", module_of({}).substr(0, 12));
    says(rows, "no word at all", "");
    // A folder opens as a file does, so only its kind tells it apart.
    try {
      rows.row("a folder in place of the file -> " + reflected(Shader(rows.root())));
    } catch (...) {
      rows.row("a folder in place of the file -> " + thrown());
    }
    std::string wrong = module_of({{spirv::op_name, {real, word("a")}}});
    wrong[0] ^= 1;
    says(rows, "eight words, the first not SPIR-V's", wrong);

    for (const std::uint32_t index :
         {spirv::struct_members_most - 1, spirv::struct_members_most})
      says(rows,
           std::format("a struct's member {}", index),
           module_of({{spirv::op_member_name, {bare, index, word("m")}}}));

    for (const std::uint32_t format : {15u, 16u})
      says(rows,
           std::format("a store into an image of format {}", format),
           module_of({{spirv::op_type_image,
                       {image, real, 1, 0, 0, 0, spirv::sampled_no, format}},
                      {spirv::op_load, {image, made, other}}}));

    // The pass block, of one field x of a type at an offset.
    const auto block = [](std::uint32_t type,
                          std::uint32_t offset,
                          std::vector<Instruction> types) {
      return module_of(with(
          std::move(types),
          {{spirv::op_decorate, {variable, spirv::decoration_descriptor_set, pass_set}},
           {spirv::op_decorate, {variable, spirv::decoration_binding, pass_binding}},
           {spirv::op_member_name, {pass, 0, word("x")}},
           {spirv::op_member_decorate, {pass, 0, spirv::decoration_offset, offset}},
           {spirv::op_type_struct, {pass, type}},
           {spirv::op_type_pointer, {pass_pointer, spirv::storage_uniform, pass}},
           {spirv::op_variable, {pass_pointer, variable, spirv::storage_uniform}}}));
    };
    const std::vector<Instruction> a_float{{spirv::op_type_float, {real, 32}}};
    // The last offset whose field and block still end within 32 bits, and the next.
    for (const std::uint32_t offset : {0u, 4294967276u, 4294967277u, 4294967295u})
      says(rows,
           std::format("a float at offset {}", offset),
           block(real, offset, a_float));
    says(rows, "a double", block(wide, 0, {{spirv::op_type_float, {wide, 64}}}));
    says(rows,
         "a struct of no member and no name",
         block(bare, 0, {{spirv::op_type_struct, {bare}}}));
    const auto buffer_of = [&](Instruction element) {
      return block(out_pointer,
                   0,
                   {element,
                    {spirv::op_decorate, {wides, spirv::decoration_array_stride, 8}},
                    {spirv::op_type_runtime_array, {wides, wide}},
                    {spirv::op_member_decorate, {out, 0, spirv::decoration_offset, 0}},
                    {spirv::op_type_struct, {out, wides}},
                    {spirv::op_type_pointer, {out_pointer, buffer, out}}});
    };
    says(rows, "a buffer of doubles", buffer_of({spirv::op_type_float, {wide, 64}}));
    says(rows, "a buffer of 64-bit ints", buffer_of({spirv::op_type_int, {wide, 64, 1}}));
    says(
        rows, "a buffer of 64-bit uints", buffer_of({spirv::op_type_int, {wide, 64, 0}}));

    // A buffer In declared read only, one that is not, and what a shader does with a
    // pointer to In that each way of getting one gives.
    const std::vector<Instruction> buffers{
        {spirv::op_name, {in, word("In")}},
        {spirv::op_member_decorate, {in, 0, spirv::decoration_non_writable}},
        {spirv::op_type_float, {real, 32}},
        {spirv::op_type_runtime_array, {reals, real}},
        {spirv::op_type_struct, {in, reals}},
        {spirv::op_type_pointer, {in_pointer, buffer, in}},
        {spirv::op_type_struct, {loose, reals}},
        {spirv::op_type_pointer, {loose_pointer, buffer, loose}}};
    const Instruction element{spirv::op_access_chain, {other, chain, made, 0, 0}};
    const Instruction store{spirv::op_store, {chain, other}};
    const auto does = [&](std::string_view what, const std::vector<Instruction> &after) {
      says(rows, what, module_of(with(buffers, after)));
    };
    const Instruction parameter{spirv::op_function_parameter, {in_pointer, made}};
    does("a read through a parameter", {parameter, element});
    does("a store through a parameter", {parameter, element, store});
    does("a store through what a call returned",
         {{spirv::op_function_call, {in_pointer, made, other}}, element, store});
    does("a store through a member taken from a value",
         {{spirv::op_composite_extract, {in_pointer, made, other, 0}}, element, store});
    const Instruction held{spirv::op_function_parameter, {in_pointer, given}};
    does("a cast to a buffer that writes",
         {held, {spirv::op_bitcast, {loose_pointer, made, given}}});
    does("a cast to a buffer declared read only",
         {held, {spirv::op_bitcast, {in_pointer, made, given}}});
    does("a store through a cast to a buffer declared read only",
         {held, {spirv::op_bitcast, {in_pointer, made, given}}, element, store});
    // A buffer comes from the pass block alone: one made from a number follows no
    // declaration, by two uints or by one of 64 bits, while a number taken from a
    // buffer harms nothing.
    does("a buffer that writes made from two uints",
         {{spirv::op_bitcast, {loose_pointer, made, other}}});
    does("a buffer declared read only made from two uints",
         {{spirv::op_bitcast, {in_pointer, made, other}}});
    does("a buffer made from a 64-bit uint",
         {{spirv::op_convert_u_to_ptr, {loose_pointer, made, other}}});
    does("two uints taken from a buffer declared read only",
         {held, {spirv::op_bitcast, {real, made, given}}});
    // The atomics that write lie in one run of opcodes; an atomic load, one before it,
    // writes nothing.
    for (const auto &[name, opcode] : {std::pair{"load", spirv::op_atomic_exchange - 2},
                                       std::pair{"exchange", spirv::op_atomic_exchange},
                                       std::pair{"xor", spirv::op_atomic_xor}})
      does(std::format("an atomic {} through a parameter", name),
           {parameter, element, {opcode, {real, other, chain, 0, 0, other}}});
  });

  // Thirty damaged copies of each shader, each seeded by the shader's path.
  bench.check("Shader.cpp/Shader::Shader a damaged shader", [](Rows &rows) {
    constexpr std::size_t copies = 30;
    constexpr std::size_t shown_failures = 12;
    const std::filesystem::path build = build_folder(rows);
    const std::filesystem::path file = rows.root() / "Copy.comp.spv";
    std::size_t failed = 0;
    std::size_t tried = 0;
    for (const std::filesystem::path &shader : shaders(rows, false)) {
      const std::string bytes = Files::text(build / shader);
      Random random(hash_of(shader.generic_string()));
      for (std::size_t copy = 0; copy < copies; ++copy) {
        std::string how;
        Files::save(file, damaged(bytes, random, how));
        ++tried;
        // Named first, so a copy that ends the process leaves its name; dropped once it
        // did not.
        std::fprintf(
            stderr, "reading %s, %s\n", shader.generic_string().c_str(), how.c_str());
        try {
          Shader reflect(file);
          rows.skip();
        } catch (const std::runtime_error &refused) {
          rows.skip();
          if (std::string_view(refused.what()).find(file.stem().string()) !=
              std::string_view::npos)
            continue;
          if (++failed <= shown_failures)
            rows.row(std::format("fails: {}, {}: refused naming no file: {}",
                                 shader.generic_string(),
                                 how,
                                 escaped(refused.what())));
        } catch (...) {
          rows.skip();
          if (++failed <= shown_failures)
            rows.row(
                std::format("fails: {}, {}: {}", shader.generic_string(), how, thrown()));
        }
      }
    }
    rows.row(failed == 0
                 ? "holds: a damaged shader is refused naming its file, or read"
                 : std::format("fails: a damaged shader is refused naming its file, or "
                               "read, in {} of the copies",
                               failed == tried ? "all" : "some"));
  });
}

} // namespace VP::bench
