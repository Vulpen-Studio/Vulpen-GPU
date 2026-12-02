# An exported view: the slice of Vulpen's tree that builds a view alone as its own program
# (VULPEN_EXPORT, CMakeLists.txt), and the view, in a folder of their own, which a person
# builds on each system its players use (RP03) and hands on. With BUILD on, it builds it
# here too, its output in build.log there, and lays out what players get in run/<preset>/.
# The projects part's view export runs it, and reads how it ended from RESULT, a line.
#
#   cmake -DVIEW=<view's folder> -DTO=<export's folder> [-DBUILD=ON] [-DRESULT=<file>]
#         -P export.cmake
#
# A folder there already is written over only when it is an export of the same view,
# keeping its builds; any other one is refused, as the script would delete what it holds.

cmake_minimum_required(VERSION 3.24)

get_filename_component(root ${CMAKE_CURRENT_LIST_DIR}/../../.. ABSOLUTE)

function(ended text)
  if(RESULT)
    file(WRITE ${RESULT} "${text}\n")
  endif()
endfunction()

function(refuse text)
  ended("refused: ${text}")
  message(FATAL_ERROR "${text}")
endfunction()

if(NOT VIEW OR NOT TO)
  refuse("usage: cmake -DVIEW=<view's folder> -DTO=<export's folder> [-DBUILD=ON] -P ${CMAKE_CURRENT_LIST_FILE}")
endif()
get_filename_component(VIEW ${VIEW} ABSOLUTE)
get_filename_component(TO ${TO} ABSOLUTE)
get_filename_component(name ${VIEW} NAME)
if(NOT EXISTS ${VIEW}/view.vlp)
  refuse("${VIEW} holds no view.vlp, so it is no view to export")
endif()
string(FIND "${TO}/" "${VIEW}/" inside)
if(inside EQUAL 0)
  refuse("${TO} is inside the view it exports, which would copy itself")
endif()

# What marks a folder as an export of this view, and names where it came from.
set(marker ${TO}/export.txt)
if(EXISTS ${TO})
  file(GLOB held ${TO}/*)
  if(held AND NOT EXISTS ${marker})
    refuse("${TO} holds files and is no export, so view export leaves it")
  endif()
  if(EXISTS ${marker})
    file(STRINGS ${marker} marked LIMIT_COUNT 1)
    if(NOT marked STREQUAL "view ${name}")
      refuse("${TO} is an export of another view (${marked}), so view export leaves it")
    endif()
  endif()
endif()

# The commit the engine came from, which the program logs at its start (RC07), short as a
# download's archive-commit.txt holds it (%h): an export has no history to ask.
execute_process(COMMAND git -C ${root} rev-parse --short HEAD OUTPUT_VARIABLE commit
                OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE asked ERROR_QUIET)
execute_process(COMMAND git -C ${root} status --porcelain --untracked-files=no -- src
                CMakeLists.txt OUTPUT_VARIABLE changed ERROR_QUIET)
if(NOT asked EQUAL 0 OR NOT commit MATCHES "^[0-9a-f]+$")
  file(STRINGS ${root}/src/runtime/cmake/archive-commit.txt commit LIMIT_COUNT 1)
endif()
set(state "")
if(changed)
  set(state " (with changes not committed)")
endif()

# "And he said unto them, Go ye into all the world, and preach the gospel to every
# creature." Mark 16:15

# Written anew each time, so a file the view or the engine dropped since goes too; its
# builds in out/ and run/ stay, as a build goes on from them.
file(REMOVE_RECURSE ${TO}/src ${TO}/${name})
file(COPY ${root}/CMakeLists.txt ${root}/LICENSE ${root}/NOTICE DESTINATION ${TO})
file(COPY ${root}/src/main.cpp ${root}/src/external-libraries DESTINATION ${TO}/src)
file(COPY ${root}/src/baseclasses DESTINATION ${TO}/src PATTERN examples EXCLUDE)
file(COPY ${root}/src/runtime DESTINATION ${TO}/src PATTERN recipes EXCLUDE)
file(COPY ${VIEW} DESTINATION ${TO} PATTERN .vulpen EXCLUDE PATTERN .saves EXCLUDE)
file(WRITE ${TO}/src/runtime/cmake/archive-commit.txt "${commit}\n")

# On Windows the program links Microsoft's C++ runtime in, so a player's PC needs no
# Visual C++ Redistributable; no runtime crosses a DLL, as the nodes are linked in too.
file(WRITE ${TO}/CMakePresets.json "{
  \"version\": 3,
  \"configurePresets\": [
    {
      \"name\": \"linux-x64\",
      \"binaryDir\": \"\${sourceDir}/out/build/\${presetName}\",
      \"cacheVariables\": {
        \"CMAKE_BUILD_TYPE\": \"Release\",
        \"VULPEN_EXPORT\": \"\${sourceDir}/${name}\"
      },
      \"condition\": {\"type\": \"equals\", \"lhs\": \"\${hostSystemName}\", \"rhs\": \"Linux\"}
    },
    {
      \"name\": \"windows-x64\",
      \"inherits\": \"linux-x64\",
      \"architecture\": {\"value\": \"x64\", \"strategy\": \"set\"},
      \"cacheVariables\": {\"CMAKE_MSVC_RUNTIME_LIBRARY\": \"MultiThreaded\"},
      \"condition\": {\"type\": \"equals\", \"lhs\": \"\${hostSystemName}\", \"rhs\": \"Windows\"}
    }
  ],
  \"buildPresets\": [
    {\"name\": \"linux-x64\", \"configurePreset\": \"linux-x64\", \"configuration\": \"Release\"},
    {\"name\": \"windows-x64\", \"configurePreset\": \"windows-x64\", \"configuration\": \"Release\"}
  ]
}
")

file(WRITE ${TO}/README.md "# ${name}

The view `${name}`, exported from Vulpen ${commit}${state}: the slice of Vulpen that
builds it alone, as its own program, and the view.

Build it on each system its players use, with the prerequisites Vulpen's README names
(a C++20 compiler, CMake, the Vulkan SDK), here on Linux:

    cmake --preset linux-x64
    cmake --build --preset linux-x64
    cmake --install out/build/linux-x64 --prefix run/linux-x64

and on Windows the same with `windows-x64`. Players get `run/<preset>/`: the program
`${name}`, Vulpen's LICENSE and NOTICE, which whoever hands the program on keeps with
it, and `views/${name}/`, the view's files with its compiled shaders, but none of its
code. They need a GPU and driver with Vulkan 1.1 or newer, descriptor indexing and
buffer device address.

A crash log names offsets in the program, which its symbols turn into lines. They stay in
the build, never in `run/`: on Linux in `out/build/linux-x64/${name}.debug`, read with
`addr2line -f -e out/build/linux-x64/${name}.debug <offset>`, and on Windows in
`out/build/windows-x64/${name}.pdb`, read with `llvm-symbolizer --relative-address
--obj=out/build/windows-x64/${name}.exe <offset>`. Keep them; never hand them out.
")
file(WRITE ${marker} "view ${name}\nvulpen ${commit}${state}\n")
set(done "exported ${name} to ${TO}")

if(BUILD)
  if(CMAKE_HOST_WIN32)
    set(preset windows-x64)
  else()
    set(preset linux-x64)
  endif()
  # Each step's output joins build.log; the first that fails ends the export there.
  file(WRITE ${TO}/build.log "")
  function(step)
    execute_process(COMMAND ${CMAKE_COMMAND} ${ARGN} WORKING_DIRECTORY ${TO}
                    RESULT_VARIABLE failed OUTPUT_VARIABLE said ERROR_VARIABLE said)
    file(APPEND ${TO}/build.log "${said}")
    if(failed)
      string(REPLACE ";" " " step "${ARGN}")
      refuse("exported ${name} to ${TO}, but cmake ${step} failed: see ${TO}/build.log")
    endif()
  endfunction()
  # As many jobs as the machine has cores, never Make's unbounded -j (A03).
  cmake_host_system_information(RESULT cores QUERY NUMBER_OF_LOGICAL_CORES)
  step(--preset ${preset})
  step(--build --preset ${preset} --parallel ${cores})
  step(--install out/build/${preset} --prefix run/${preset})
  set(done "${done}; built it into ${TO}/run/${preset}")
endif()
ended("${done}")
message(STATUS "${done}")
