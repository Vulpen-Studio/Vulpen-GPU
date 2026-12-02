# Run by a Windows build just before it links FILE, a program or a DLL a running vulpen
# may hold, as its live builds link engine.dll and quit restart links vulpen.exe too.
# Windows writes over no file a process maps (LNK1168) but renames one, so a FILE the link
# will write goes aside under a name of its own first, and the run goes on with the old
# code; a later link removes each one set aside that nothing holds any more. Visual
# Studio's build runs this before every link it checks, so a FILE no input is newer than
# stays: the link writes nothing then.
#
#   cmake -DFILE=<file> -DINPUTS=<a file of what the link reads, one a line>
#         -P set-aside.cmake

# "And he said unto them, Come ye yourselves apart into a desert place, and rest a while:
# for there were many coming and going, and they had no leisure so much as to eat."
# Mark 6:31

file(GLOB aside "${FILE}.*.aside")
foreach(old IN LISTS aside)
  # One a running vulpen still maps stays, for a later link.
  execute_process(COMMAND ${CMAKE_COMMAND} -E rm -f "${old}" RESULT_VARIABLE held
                  OUTPUT_QUIET ERROR_QUIET)
endforeach()
if(NOT EXISTS "${FILE}")
  return()
endif()
file(STRINGS "${INPUTS}" inputs)
foreach(input IN LISTS inputs)
  if(EXISTS "${input}" AND "${input}" IS_NEWER_THAN "${FILE}")
    string(RANDOM LENGTH 8 ALPHABET 0123456789abcdef tag)
    # A rename that fails leaves the link to say why it cannot write the file.
    file(RENAME "${FILE}" "${FILE}.${tag}.aside" RESULT renamed)
    break()
  endif()
endforeach()
