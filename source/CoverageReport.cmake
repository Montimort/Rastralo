# Runs the unit tests and writes which lines of Rastralo they reach. This is the script behind
# the target "coverage", which sets the variables.
set(data "${BUILD_DIR}/coverage")
file(REMOVE_RECURSE "${data}")
file(MAKE_DIRECTORY "${data}/raw")

# Stops at the first command that fails.
function(run)
  execute_process(COMMAND ${ARGN} RESULT_VARIABLE result)
  if(NOT result EQUAL 0)
    message(FATAL_ERROR "This failed: ${ARGN}")
  endif()
endfunction()

# Every test is a process of its own (%p) and writes its own file.
set(ENV{LLVM_PROFILE_FILE} "${data}/raw/%m-%p.profraw")
run("${CMAKE_CTEST_COMMAND}" --output-on-failure -j "${JOBS}" -C "${CONFIG}")

file(GLOB raw "${data}/raw/*.profraw")
string(REPLACE ";" "\n" raw "${raw}")
file(WRITE "${data}/raw.txt" "${raw}\n")
run("${LLVM_PROFDATA}" merge -sparse "-input-files=${data}/raw.txt" -o "${data}/all.profdata")

# The programs come with the libraries of Rastralo. Only its own folders count.
string(REPLACE "|" ";" programs "${PROGRAMS}")
list(POP_FRONT programs first)
set(what "${first}")
foreach(program IN LISTS programs)
  list(APPEND what "-object=${program}")
endforeach()
list(APPEND what "-instr-profile=${data}/all.profdata")
set(sources "")
foreach(folder core musicxml audio layout app)
  list(APPEND sources "${SOURCE_DIR}/${folder}")
endforeach()

run("${LLVM_COV}" show ${what} -format=html "-output-dir=${data}/html" -show-line-counts-or-regions
    ${sources})
execute_process(COMMAND "${LLVM_COV}" export ${what} -format=lcov ${sources}
  OUTPUT_FILE "${data}/coverage.lcov" RESULT_VARIABLE result)
if(NOT result EQUAL 0)
  message(FATAL_ERROR "The file for editors could not be written")
endif()
run("${LLVM_COV}" report ${what} ${sources})
file(REMOVE_RECURSE "${data}/raw" "${data}/raw.txt")
message("The report is in ${data}/html/index.html")
