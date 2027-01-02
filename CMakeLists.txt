cmake_minimum_required(VERSION 3.24)
project(vulpen LANGUAGES CXX)
# An exported view: the folder of the one view this build makes a program of, named for
# it, to give its players (view export). Set, the build links that view alone and leaves
# out what an export carries none of: the library, projects/, the triangle and the tools.
set(VULPEN_EXPORT "" CACHE PATH "The folder of a view to build alone, as its own program")
if(VULPEN_EXPORT)
  get_filename_component(exported ${VULPEN_EXPORT} NAME)
else()
  set(exported "")
endif()
# A branch switch, a clean rebuild or a mutant put back compiles sources the tree compiled
# before, so ccache, where installed, hands those objects back. A person's own launcher
# wins, and a machine without ccache builds as before.
find_program(VULPEN_CCACHE ccache)
if(VULPEN_CCACHE AND NOT CMAKE_CXX_COMPILER_LAUNCHER)
  set(CMAKE_CXX_COMPILER_LAUNCHER "${VULPEN_CCACHE}")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# The engine writes its text with std::format, which GCC's library has from GCC 13, so an
# older compiler is named here, before the build, rather than failing in every file that
# includes <format>. A build folder keeps the compiler it was first configured with, so a
# newer one takes the folder started over.
include(CheckCXXSourceCompiles)
check_cxx_source_compiles([[
#include <format>
int main() { return std::format("{}", 0).empty(); }]] VULPEN_HAS_FORMAT)
if(NOT VULPEN_HAS_FORMAT)
  # Each preset builds in out/build/<its name>, so the folder names the preset.
  cmake_path(GET CMAKE_BINARY_DIR FILENAME preset)
  message(FATAL_ERROR
    "${CMAKE_CXX_COMPILER} (${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}) has no "
    "std::format, which Vulpen needs: GCC 13 or newer, or a Clang whose standard library "
    "has it. Name one and start the build folder over, as in\n"
    "  CC=gcc-14 CXX=g++-14 cmake --preset ${preset} --fresh")
endif()

find_package(Vulkan REQUIRED)
# CPP11 fills Vulkan structs with designated initializers and leaves the zero fields out,
# which GCC's -Wextra would flag in every one of them. A contract's alignas pads it to the
# stride std430 gives it, which MSVC's C4324 would flag in every contract. MSVC's /W4
# refuses a name that hides another (C4456, C4459), which -Wall leaves out: -Wshadow
# refuses most of them on Linux too (RP00, RP01). GCC misses a variable of a namespace
# around the function's own, an unnamed one's included; src/tools/hidden-names.py names
# those (check.py quick). -Wconversion refuses a number that would lose its fraction or
# its high bits unsaid, as int count = 2.9f does, in a project's nodes too; a sign alone
# it lets by, as GCC's does and Clang's would not.
set(warnings
    "$<IF:$<BOOL:${MSVC}>,/W4;/wd4324,-Wall;-Wextra;-Wpedantic;-Wshadow;-Wconversion;-Wno-sign-conversion;-Wno-missing-field-initializers>")
# The same input gives the same bits on every machine (C01, C10). GCC fuses a*b+c into
# one rounding wherever the CPU has FMA, as ARM64 always does, so release would differ
# from debug and from x86; MSVC does not fuse by default.
if(NOT MSVC)
  add_compile_options(-ffp-contract=off)
endif()
# Every source is UTF-8, as GCC and Clang read it. MSVC reads a file with no byte order
# mark in the system's code page instead, so a u8"é" would hold other bytes on Windows.
# A program there reads its narrow text, as a path's string(), in that code page too,
# unless its manifest names UTF-8: each program lists utf8_manifest among its sources.
set(utf8_manifest "")
if(MSVC)
  add_compile_options($<$<COMPILE_LANGUAGE:C,CXX>:/utf-8>)
  set(utf8_manifest ${PROJECT_SOURCE_DIR}/src/runtime/cmake/utf-8.manifest)
endif()
# Standard containers check their bounds in a debug build and in one with live swaps,
# which ./run.sh takes: an index out of range ends the run where it is and says so (A02),
# for about 3 percent of the CPU's share of the ide's frame. Not in one that ships.
add_compile_definitions(
  $<$<OR:$<CONFIG:Debug>,$<BOOL:${VULPEN_LIVE}>>:_GLIBCXX_ASSERTIONS>)
# The asan and tsan presets: a sanitizer report ends the run.
set(VULPEN_SANITIZERS "" CACHE STRING "Sanitizers to build with, as -fsanitize names them")
if(VULPEN_SANITIZERS)
  add_compile_options(-fsanitize=${VULPEN_SANITIZERS} -fno-sanitize-recover=all
                      -fno-omit-frame-pointer)
  add_link_options(-fsanitize=${VULPEN_SANITIZERS})
endif()
# A crash log names offsets in the program, which only its symbols turn into lines (RC09),
# so an export built by MSVC keeps them, as its link writes them to a .pdb. /Z7 leaves
# each object's in the object, where no two compiles write one shared .pdb at once.
if(VULPEN_EXPORT AND MSVC)
  add_compile_options($<$<COMPILE_LANGUAGE:C,CXX>:/Z7>)
endif()

# The baseclasses, the GPU layer, are a library of their own, which vulpen and the
# baseclasses' triangle link, so they build and run without the runtime (RA00). An object
# library, as an archive would leave out the objects vulpen itself never calls, which a
# live build's modules may call (src/runtime/cmake/nodes.cmake).
add_library(baseclasses OBJECT
  src/baseclasses/Engine.cpp
  src/baseclasses/Log.cpp
  src/baseclasses/Mechanics.cpp
  src/baseclasses/Passes.cpp
  src/baseclasses/Pipelines.cpp
  src/baseclasses/Platform.cpp
  src/baseclasses/PlatformDesktop.cpp
  src/baseclasses/Resources.cpp
  src/baseclasses/Shader.cpp
  src/baseclasses/Swapchain.cpp)
target_compile_options(baseclasses PRIVATE "${warnings}")
target_include_directories(baseclasses PUBLIC src)
# Vendored code is not ours to warn about (RA02).
target_include_directories(baseclasses SYSTEM PRIVATE src/external-libraries)
target_link_libraries(baseclasses PUBLIC Vulkan::Vulkan PRIVATE glfw ${CMAKE_DL_LIBS})
# The speakers (Platform.cpp, sokol_audio): PulseAudio on Linux where its headers are
# installed (libpulse-dev), which PipeWire desktops serve too; Windows links its own;
# elsewhere no device, so the build needs none (V07) and the run says so.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  find_path(VULPEN_PULSE_INCLUDE pulse/simple.h)
  find_library(VULPEN_PULSE_SIMPLE pulse-simple)
  find_library(VULPEN_PULSE pulse)
  if(VULPEN_PULSE_INCLUDE AND VULPEN_PULSE_SIMPLE AND VULPEN_PULSE)
    target_link_libraries(baseclasses PRIVATE ${VULPEN_PULSE_SIMPLE} ${VULPEN_PULSE})
  else()
    target_compile_definitions(baseclasses PRIVATE SOKOL_DUMMY_BACKEND)
  endif()
elseif(NOT WIN32)
  target_compile_definitions(baseclasses PRIVATE SOKOL_DUMMY_BACKEND)
endif()
set_target_properties(baseclasses PROPERTIES COMPILE_WARNING_AS_ERROR ON)
# Vulkan's validation checks a run where its layer is installed (RVK00): a debug build's,
# and the live preset's, which names it, as its release flags alone would leave it out.
string(COMPARE EQUAL "${CMAKE_BUILD_TYPE}" Debug validation_default)
option(VULPEN_VALIDATION "Check a run with Vulkan's validation layer, where installed"
       ${validation_default})
target_compile_definitions(baseclasses PRIVATE VP_VALIDATION=$<BOOL:${VULPEN_VALIDATION}>)

# The runtime, the rest of the engine, is a library of objects too, for the same reason;
# vulpen's main() only runs it (A04).
add_library(runtime OBJECT
  src/runtime/Binder.cpp
  src/runtime/Checks.cpp
  src/runtime/Commands.cpp
  src/runtime/Edits.cpp
  src/runtime/Live.cpp
  src/runtime/Manifest.cpp
  src/runtime/Modules.cpp
  src/runtime/Ports.cpp
  src/runtime/Runtime.cpp
  src/runtime/Schedule.cpp
  src/runtime/Undo.cpp
  src/runtime/Views.cpp)
target_compile_options(runtime PRIVATE "${warnings}")
target_include_directories(runtime SYSTEM PRIVATE src/external-libraries)
target_link_libraries(runtime PUBLIC baseclasses)
set_target_properties(runtime PROPERTIES COMPILE_WARNING_AS_ERROR ON)
# A sanitizer's build holds a node kept through a rebuild to what its bind would say, by
# binding it once more. That makes anew whatever pointer or copy of another node's the
# kept one held, so a stale one never shows there: the preset asan-kept leaves it out.
string(COMPARE NOTEQUAL "${VULPEN_SANITIZERS}" "" binds_again_default)
option(VULPEN_BINDS_AGAIN "Bind a node kept through a rebuild once more, to compare"
       ${binds_again_default})
target_compile_definitions(runtime PRIVATE VP_BINDS_AGAIN=$<BOOL:${VULPEN_BINDS_AGAIN}>)
# Started with no manifest, an exported program runs its view, beside it (RP02).
target_compile_definitions(runtime PRIVATE VP_EXPORTED="${exported}")

add_executable(vulpen src/main.cpp ${utf8_manifest})
target_compile_options(vulpen PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:${warnings}>")
# GLFW builds from its pinned source; the vendored copy leaves out its docs, tests and
# examples, so they must stay off.
set(GLFW_BUILD_DOCS OFF)
set(GLFW_BUILD_TESTS OFF)
set(GLFW_BUILD_EXAMPLES OFF)
set(GLFW_INSTALL OFF)
add_subdirectory(src/external-libraries/glfw EXCLUDE_FROM_ALL)
# A node's module may call the engine by hand (native C++), so a live build's vulpen
# exports the engine to the modules it loads (src/runtime/cmake/nodes.cmake); a release
# build links the nodes in. A DLL, though, resolves every symbol at its link, and Windows
# locks a running vulpen.exe, which a live build would relink once the commit's stamp
# turned dirty, were the modules linked against it; so there a live build's engine is a
# DLL of its own, which vulpen and every module link, and which only an engine change
# relinks.
string(COMPARE EQUAL "${CMAKE_BUILD_TYPE}" Debug live_default)
if(VULPEN_EXPORT)
  set(live_default OFF)
endif()
option(VULPEN_LIVE "Swap the nodes' C++ and GLSL while vulpen runs" ${live_default})
if(VULPEN_EXPORT AND VULPEN_LIVE)
  message(FATAL_ERROR "VULPEN_EXPORT builds a view's nodes into its program, which VULPEN_LIVE swaps while it runs: set VULPEN_LIVE off")
endif()
if(VULPEN_LIVE AND WIN32)
  add_library(engine SHARED)
  target_link_libraries(engine PUBLIC runtime baseclasses)
  set_target_properties(engine PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON
                                          RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}$<0:>)
  target_link_libraries(vulpen PRIVATE engine)
  # Every module's link builds the engine first, and quit restart links vulpen as well, so
  # a run's build relinks a file the run holds once one went stale: each goes aside first.
  set(link_inputs ${CMAKE_BINARY_DIR}/link-inputs/$<CONFIG>)
  file(GENERATE OUTPUT ${link_inputs}/engine.txt
       CONTENT "$<JOIN:$<TARGET_OBJECTS:runtime>;$<TARGET_OBJECTS:baseclasses>,\n>\n")
  file(GENERATE OUTPUT ${link_inputs}/vulpen.txt
       CONTENT "$<JOIN:$<TARGET_OBJECTS:vulpen>;$<TARGET_LINKER_FILE:engine>,\n>\n")
  foreach(held IN ITEMS engine vulpen)
    add_custom_command(TARGET ${held} PRE_LINK
                       COMMAND ${CMAKE_COMMAND} -DFILE=$<TARGET_FILE:${held}>
                               -DINPUTS=${link_inputs}/${held}.txt
                               -P ${PROJECT_SOURCE_DIR}/src/runtime/cmake/set-aside.cmake
                       VERBATIM)
  endforeach()
else()
  target_link_libraries(vulpen PRIVATE runtime baseclasses)
  set_target_properties(vulpen PROPERTIES ENABLE_EXPORTS ${VULPEN_LIVE})
endif()
# The $<0:> stops multi-config generators (Visual Studio) from adding a Debug/ or
# Release/ folder, so the run scripts find the binary at out/build/<preset>/.
set_target_properties(vulpen PROPERTIES COMPILE_WARNING_AS_ERROR ON
                                        RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}$<0:>)
if(VULPEN_EXPORT)
  set_target_properties(vulpen PROPERTIES OUTPUT_NAME ${exported})
endif()
# /DEBUG, which writes the .pdb, turns off what a release link drops and folds, so /OPT
# turns it on again. The program names its .pdb by the file's name alone, never by the
# folder it was built in, which may hold a person's name. The .pdb takes the program's
# name, written out here: Visual Studio's generator escapes the % of the linker's own
# %_PDB%, so the program would name %%%wave.pdb%%%.
if(VULPEN_EXPORT AND MSVC)
  set_target_properties(vulpen PROPERTIES PDB_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}$<0:>)
  target_link_options(vulpen PRIVATE /DEBUG /OPT:REF /OPT:ICF /PDBALTPATH:${exported}.pdb)
endif()

# Stamped at every build, not at configure: a configure-time stamp keeps naming
# the old commit after the next `git commit`, and never sees a dirty tree. A source
# download (GitHub's Source code zip) holds no history to ask: there git archive has
# written the commit into archive-commit.txt (.gitattributes), where a clone keeps the
# placeholder, which matches no commit.
file(STRINGS ${PROJECT_SOURCE_DIR}/src/runtime/cmake/archive-commit.txt archived)
string(REGEX MATCH "^[0-9a-f]+$" archived "${archived}")
set(generated ${CMAKE_BINARY_DIR}/generated)
add_custom_target(commit
  COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${PROJECT_SOURCE_DIR} -DARCHIVED=${archived}
          -DOUTPUT=${generated}/commit.h -P ${PROJECT_SOURCE_DIR}/src/runtime/cmake/commit.cmake
  BYPRODUCTS ${generated}/commit.h
  VERBATIM)
add_dependencies(vulpen commit)
target_include_directories(vulpen PRIVATE ${generated})
target_include_directories(runtime PRIVATE ${generated})

# What Windows shows of the program: its icon on the taskbar and in alt+tab, and its name,
# maker and commit in its properties (src/runtime/icon/vulpen.rc.in). An export names its
# view and no maker, which only the view's author can name. The compile options above are
# C++'s, which the resource compiler would refuse.
if(WIN32)
  enable_language(RC)
  set(VULPEN_ICON ${PROJECT_SOURCE_DIR}/src/runtime/icon/vulpen.ico)
  if(VULPEN_EXPORT)
    set(VULPEN_PRODUCT ${exported})
    set(VULPEN_FILE ${exported})
    set(VULPEN_COMPANY "")
    set(VULPEN_COPYRIGHT "")
  else()
    set(VULPEN_PRODUCT Vulpen)
    set(VULPEN_FILE vulpen)
    set(VULPEN_COMPANY "Vulpen Studio")
    set(VULPEN_COPYRIGHT "Copyright 2026 Vulpen Studio")
  endif()
  configure_file(src/runtime/icon/vulpen.rc.in ${generated}/vulpen.rc @ONLY)
  target_sources(vulpen PRIVATE ${generated}/vulpen.rc)
endif()

# Gates run before the compile, so a broken rule fails the build before any object is
# built; mutable-globals reads the objects, so it runs after the link (C13). Statistics run
# after the link at every build, so docs/statistics/ never goes stale; only a release
# build is timed, since debug timings say nothing about what ships. So are the README's
# pictures taken, by a release build's vulpen of the ide headless, after the timings, which
# a run beside them would slow.
# An export carries no tools, so its gates are none: it builds what Vulpen's build passed.
set(tools ${PROJECT_SOURCE_DIR}/src/tools)
if(VULPEN_EXPORT)
  add_custom_target(gates)
else()
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  add_custom_target(gates COMMAND ${Python3_EXECUTABLE} ${tools}/gates.py ${CMAKE_BINARY_DIR}
                    VERBATIM)
endif()
add_dependencies(baseclasses gates)
add_dependencies(runtime gates)
add_dependencies(vulpen gates)
if(NOT MSVC AND NOT VULPEN_EXPORT) # it reads the objects with objdump
  add_custom_target(globals ALL
    COMMAND ${Python3_EXECUTABLE} ${tools}/mutable-globals.py ${CMAKE_BINARY_DIR} VERBATIM)
  # barriers: src/tools/tests/tests.cmake. It reads every view's objects too, which a dev
  # build makes as modules vulpen does not wait for.
  add_dependencies(globals vulpen vulpen_modules baseclasses-triangle barriers)
endif()
# The release preset's vulpen, the one that ships, is the one timed and pictured; the live
# preset's, of the same flags, is neither.
set(shipped "$<AND:$<CONFIG:Release>,$<NOT:$<BOOL:${VULPEN_LIVE}>>>")
# It lists the files with git, and keeps the repository's records, which a download has
# no history to keep them in; so do the README's pictures, after the tests.
if(NOT archived AND NOT VULPEN_EXPORT)
  add_custom_target(statistics ALL
    COMMAND ${Python3_EXECUTABLE} ${tools}/fetch-statistics.py
            "$<${shipped}:--binary;$<TARGET_FILE:vulpen>>"
    COMMAND_EXPAND_LISTS VERBATIM)
  add_dependencies(statistics vulpen)
endif()

# GLSL to SPIR-V at <out>/<name>.spv, as Shader loads it; the arguments after out are the
# compiler's include flags. Every shader is GLSL 4.60 that may #include, so the build gives
# each its version and the include extension, and a shader starts with what it does:
# glsl.cmake writes them before it into <out>/<name>.glsl, which glslang compiles with the
# shader's own folder first among the includes, and an error still names the shader and
# counts its lines from its first. A driver may take invalid SPIR-V without a word, or
# crash on it, so <name>.spv.valid, which a target depends on, exists only once spirv-val
# passed, and the build fails while any shader does not (RV02).
find_program(GLSLANG glslangValidator REQUIRED)
find_program(SPIRV_VAL spirv-val REQUIRED)
set(glsl_version 460)
set(glsl_preamble "#extension GL_GOOGLE_include_directive : require")
set(glsl_script ${PROJECT_SOURCE_DIR}/src/runtime/cmake/glsl.cmake)
function(vulpen_spirv shader out)
  get_filename_component(name ${shader} NAME)
  get_filename_component(folder ${shader} DIRECTORY)
  add_custom_command(OUTPUT ${out}/${name}.glsl
    COMMAND ${CMAKE_COMMAND} -DSHADER=${shader} -DOUTPUT=${out}/${name}.glsl
            -DVERSION=${glsl_version} -DPREAMBLE=${glsl_preamble} -P ${glsl_script}
    DEPENDS ${shader} ${glsl_script} VERBATIM)
  add_custom_command(OUTPUT ${out}/${name}.spv
    COMMAND ${GLSLANG} --target-env vulkan1.1 --quiet -I${folder} ${ARGN}
            --depfile ${out}/${name}.d -o ${out}/${name}.spv ${out}/${name}.glsl
    DEPENDS ${out}/${name}.glsl DEPFILE ${out}/${name}.d VERBATIM)
  add_custom_command(OUTPUT ${out}/${name}.spv.valid
    COMMAND ${SPIRV_VAL} --target-env vulkan1.1 ${out}/${name}.spv
    COMMAND ${CMAKE_COMMAND} -E touch ${out}/${name}.spv.valid
    DEPENDS ${out}/${name}.spv VERBATIM)
endfunction()
# CMake keeps in a shader target's list every file its shaders ever included, so one gone
# since, as a header renamed, had make compile them anew at every build, and each node of
# them wait for it. A list naming such a file goes, and make takes the dependencies from
# the depfiles again.
file(GLOB shader_lists ${CMAKE_BINARY_DIR}/CMakeFiles/*_spirv.dir/compiler_depend.internal)
foreach(shader_list IN LISTS shader_lists)
  file(STRINGS ${shader_list} includes REGEX "^ ")
  list(REMOVE_DUPLICATES includes)
  foreach(include IN LISTS includes)
    string(STRIP "${include}" include)
    if(NOT EXISTS "${include}")
      get_filename_component(shader_target ${shader_list} DIRECTORY)
      file(REMOVE ${shader_list} ${shader_target}/compiler_depend.make)
      break()
    endif()
  endforeach()
endforeach()

# The engine's one shader, which copies a value a connection ends at into the pass block
# of the node that reads it (runtime/Schedule.cpp): its SPIR-V lands in runtime/ beside
# the views' mirror, where the schedule loads it, and vulpen is not built without it.
set(driven_out ${CMAKE_BINARY_DIR}/runtime)
vulpen_spirv(${PROJECT_SOURCE_DIR}/src/runtime/Driven.comp ${driven_out}
             -I${PROJECT_SOURCE_DIR}/src)
add_custom_target(vulpen_driven DEPENDS ${driven_out}/Driven.comp.spv.valid)
add_dependencies(vulpen vulpen_driven)

# The baseclasses' triangle, with its shaders beside it, where it finds them (RP02).
if(NOT VULPEN_EXPORT)
  set(triangle ${PROJECT_SOURCE_DIR}/src/baseclasses/examples/triangle)
  set(triangle_out ${CMAKE_BINARY_DIR}/baseclasses/examples/triangle)
  vulpen_spirv(${triangle}/Triangle.vert ${triangle_out})
  vulpen_spirv(${triangle}/Triangle.frag ${triangle_out})
  add_executable(baseclasses-triangle ${triangle}/main.cpp ${utf8_manifest}
    ${triangle_out}/Triangle.vert.spv.valid ${triangle_out}/Triangle.frag.spv.valid)
  target_compile_options(baseclasses-triangle PRIVATE "${warnings}")
  target_include_directories(baseclasses-triangle PRIVATE ${generated})
  target_link_libraries(baseclasses-triangle PRIVATE baseclasses)
  set_target_properties(baseclasses-triangle PROPERTIES COMPILE_WARNING_AS_ERROR ON
    OUTPUT_NAME triangle RUNTIME_OUTPUT_DIRECTORY ${triangle_out}$<0:>)
  add_dependencies(baseclasses-triangle commit)
endif()

# Every folder under projects/ with a view.vlp is a view the build compiles, and so is each
# one in a folder there that has none, which groups projects, as triangles/ does the
# triangle's variants; a project made while vulpen runs builds at the next live build.
include(src/runtime/cmake/nodes.cmake)
if(VULPEN_EXPORT)
  vulpen_view(${VULPEN_EXPORT})
else()
  set(projects ${PROJECT_SOURCE_DIR}/projects)
  file(GLOB views LIST_DIRECTORIES true CONFIGURE_DEPENDS ${projects}/* ${projects}/*/*)
  foreach(view IN LISTS views)
    get_filename_component(above ${view} DIRECTORY)
    if(EXISTS ${view}/view.vlp
       AND ("${above}" STREQUAL "${projects}" OR NOT EXISTS ${above}/view.vlp))
      vulpen_view(${view})
    endif()
  endforeach()
  # The nodes the fail-loud test gets wrong on purpose. They build only as modules, so no
  # test code links into a release binary.
  if(VULPEN_LIVE)
    vulpen_view(${PROJECT_SOURCE_DIR}/src/tools/tests/mistakes)
  endif()
  vulpen_recipes(${PROJECT_SOURCE_DIR}/src/runtime/recipes)
  # A project outside projects/, as one in a repository of its own, builds as one in it
  # once run.sh or run.ps1 starts it, or vulpen hosts it, as view load does: they write its
  # folder into mounted-views, a folder a line, in the build tree, which git never sees,
  # and it builds from then on while the folder holds a view.vlp; deleting its line takes
  # it out. The tree holds one view of each name, so they write it in place of the line
  # of a folder of its name, and a second line of a name, which only a hand writes, is not
  # built (A02). One in projects/ or src/ is the build's own to read, as
  # above, or none to build, as a view inside a project's folder, so its line is passed by,
  # as one vulpen hosted there before the build read the folder writes it.
  set(mounted ${CMAKE_BINARY_DIR}/${mounted_file})
  if(NOT EXISTS ${mounted})
    file(WRITE ${mounted} "")
  endif()
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${mounted})
  file(STRINGS ${mounted} mounts)
  set(sources ${PROJECT_SOURCE_DIR}/src)
  foreach(view IN LISTS mounts)
    file(TO_CMAKE_PATH "${view}" view)
    get_filename_component(name ${view} NAME)
    get_property(taken GLOBAL PROPERTY vulpen_view_${name})
    cmake_path(IS_PREFIX projects ${view} NORMALIZE in_projects)
    cmake_path(IS_PREFIX sources ${view} NORMALIZE in_sources)
    if(in_projects OR in_sources)
      continue()
    elseif(taken)
      message(WARNING "${view} is not built: ${taken} is a view named ${name} too")
    elseif(EXISTS ${view}/view.vlp)
      vulpen_view(${view})
    endif()
  endforeach()
endif()
vulpen_link_modules(${generated}/linked-modules.h)
vulpen_list_views()

if(NOT VULPEN_EXPORT)
  include(src/tools/tests/tests.cmake)
  include(src/tools/bench/bench.cmake)
endif()

# The README's pictures, which a release build takes again as it counts the lines, on the
# driver the tests take where the build names one. Every machine then takes the same
# bytes, so a release run that takes a picture other than the commit's found a stale one,
# not another driver's (C01).
if(NOT archived AND NOT VULPEN_EXPORT)
  set(pictures_driver "")
  if(VULPEN_TEST_DRIVER)
    set(pictures_driver VK_DRIVER_FILES=${VULPEN_TEST_DRIVER})
  endif()
  add_custom_target(images ALL
    COMMAND ${CMAKE_COMMAND} -E env ${pictures_driver}
            ${Python3_EXECUTABLE} ${tools}/update-readme-images.py
            "$<${shipped}:--binary;$<TARGET_FILE:vulpen>>"
    COMMAND_EXPAND_LISTS VERBATIM)
  add_dependencies(images statistics)
endif()

# What an exported view's players get, as `cmake --install` lays it out: the program and
# Vulpen's LICENSE and NOTICE, which the Apache License asks to go along with it, and
# beside them in views/ the view's folder, but what each machine keeps of it, its .vulpen/
# and its saves, and none of its code, with what the code was built into in its place: the
# shaders' SPIR-V, where the program looks for them (RP02), and a mark for each C++ file
# it links in. One folder holds both, as a folder named as the program cannot lie beside
# it. Where the toolchain strips, the program goes stripped too, so it names none of the
# code's functions; its symbols stay in the build, which reads a crash log's offsets. An
# MSVC program holds none to strip: they are in its .pdb, which the build keeps as well.
if(VULPEN_EXPORT)
  install(TARGETS vulpen RUNTIME DESTINATION .)
  install(FILES ${PROJECT_SOURCE_DIR}/LICENSE ${PROJECT_SOURCE_DIR}/NOTICE DESTINATION .)
  install(DIRECTORY ${VULPEN_EXPORT}/ DESTINATION views/${exported}
          PATTERN .vulpen EXCLUDE PATTERN .saves EXCLUDE
          PATTERN contracts EXCLUDE PATTERN shared EXCLUDE
          REGEX "[.](cpp|h|hpp|inl|glsl|comp|vert|tesc|tese|geom|frag)$" EXCLUDE)
  install(DIRECTORY ${CMAKE_BINARY_DIR}/views/${exported}/ DESTINATION views/${exported}
          FILES_MATCHING PATTERN "*.spv" PATTERN "*.linked")
  install(FILES ${driven_out}/Driven.comp.spv DESTINATION runtime)
  if(NOT MSVC AND CMAKE_OBJCOPY AND CMAKE_STRIP)
    set(symbols ${CMAKE_BINARY_DIR}/${exported}.debug)
    install(CODE "
      set(program \"\${CMAKE_INSTALL_PREFIX}/${exported}\")
      execute_process(COMMAND \"${CMAKE_OBJCOPY}\" --only-keep-debug \"\${program}\" \"${symbols}\"
                      COMMAND_ERROR_IS_FATAL ANY)
      execute_process(COMMAND \"${CMAKE_STRIP}\" --strip-unneeded \"\${program}\"
                      COMMAND_ERROR_IS_FATAL ANY)")
  endif()
endif()
