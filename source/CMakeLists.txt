cmake_minimum_required(VERSION 3.16)

project(Rastralo VERSION 1.0.0 LANGUAGES C CXX)
# What kind of version it is: "dev" between releases, "beta" for a beta, empty for a final version.
set(RASTRALO_VERSION_SUFFIX "dev")
# The version as the user sees it, in the program and in both setups. The tag of a release is the
# same with a "v" before it.
set(RASTRALO_VERSION_TEXT "${PROJECT_VERSION}")
if(RASTRALO_VERSION_SUFFIX)
  string(APPEND RASTRALO_VERSION_TEXT "-${RASTRALO_VERSION_SUFFIX}")
endif()

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# Tells clang-tidy and editors how the files are compiled.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(RASTRALO_SANITIZE "Find memory errors and undefined behaviour while running (slower)" OFF)

option(RASTRALO_COVERAGE "Measure which code the unit tests reach (slower, needs Clang)" OFF)
if(RASTRALO_COVERAGE AND NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
  message(FATAL_ERROR "RASTRALO_COVERAGE needs Clang; docs/building.md tells how to choose it.")
endif()

# For our own code only; warnings in the libraries would hide those that matter.
function(rastralo_enable_checks target)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4)
  else()
    # AudioLibraries.c only contains code from others.
    target_compile_options(${target} PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:-Wall;-Wextra;-Wpedantic;-Wshadow;-Wconversion;-Wdouble-promotion;-Wold-style-cast;-Wnon-virtual-dtor;-Woverloaded-virtual>")
  endif()
  if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    target_compile_options(${target} PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:-Wduplicated-cond;-Wduplicated-branches;-Wlogical-op>")
  elseif(CMAKE_CXX_COMPILER_ID MATCHES "Clang" AND NOT MSVC)
    # Clang's -Wconversion covers more than that of GCC. Voices are numbered with int, and the
    # flags of wxWidgets are combined from several enumerations.
    target_compile_options(${target} PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:-Wno-sign-conversion;-Wno-enum-enum-conversion>")
  endif()
  if(RASTRALO_SANITIZE)
    if(MSVC)
      target_compile_options(${target} PRIVATE /fsanitize=address)
    else()
      # Undefined behaviour ends the program, so that tests notice it.
      target_compile_options(${target} PRIVATE
        -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer)
      target_link_options(${target} PUBLIC -fsanitize=address,undefined)
    endif()
  endif()
  if(RASTRALO_COVERAGE)
    target_compile_options(${target} PRIVATE -fprofile-instr-generate -fcoverage-mapping)
    if(NOT MSVC) # clang-cl names the library in the compiled files instead
      target_link_options(${target} PUBLIC -fprofile-instr-generate)
    endif()
  endif()
endfunction()

# Keeps the compiler from warning about the headers of a library.
function(rastralo_use_as_system_library)
  foreach(library IN LISTS ARGN)
    get_target_property(directories ${library} INTERFACE_INCLUDE_DIRECTORIES)
    set_target_properties(${library} PROPERTIES
      INTERFACE_SYSTEM_INCLUDE_DIRECTORIES "${directories}")
  endforeach()
endfunction()

include(FetchContent)

set(wxBUILD_SHARED OFF CACHE BOOL "Build wxWidgets as shared libraries")

# Features the program does not use, some of which need further libraries of the system.
# FORCE also switches them off in build folders that already exist.
foreach(feature MEDIACTRL NOTIFICATION_MESSAGE OPENGL SECRETSTORE SOUND WEBREQUEST WEBVIEW)
  set(wxUSE_${feature} OFF CACHE BOOL "Not used by Rastralo" FORCE)
endforeach()
# The icons only need PNG.
foreach(format JPEG TIFF)
  set(wxUSE_LIB${format} OFF CACHE STRING "Not used by Rastralo" FORCE)
endforeach()

FetchContent_Declare(
  wxWidgets
  GIT_REPOSITORY https://github.com/wxWidgets/wxWidgets.git
  GIT_TAG        v3.2.8
  GIT_SHALLOW    TRUE
  GIT_PROGRESS   TRUE
)
FetchContent_MakeAvailable(wxWidgets)
# Only build the libraries that we link to, and not all of wxWidgets.
set_property(DIRECTORY "${wxwidgets_SOURCE_DIR}" PROPERTY EXCLUDE_FROM_ALL ON)
rastralo_use_as_system_library(wxbase wxcore wxxml wxhtml wxaui wxribbon)

# Sound: two header-only libraries and the recorded piano. See licenses.txt in the root folder.
FetchContent_Declare(
  tsf
  URL      https://raw.githubusercontent.com/schellingb/TinySoundFont/a3621a19c6504885cd9583e6e26c35bc954fc8ec/tsf.h
  URL_HASH SHA256=70d55963c98f60ebb81518eaa1f25d46888d5180eb5f5289fd6b74ffc177d197
  DOWNLOAD_NO_EXTRACT TRUE
)
FetchContent_Declare(
  miniaudio
  URL      https://raw.githubusercontent.com/mackron/miniaudio/0.11.26/miniaudio.h
  URL_HASH SHA256=6b376c7fbb1352ba1e0e432ab66069b335ea9405e45cb6c30b97ef0f3c9c3e0e
  DOWNLOAD_NO_EXTRACT TRUE
)
FetchContent_Declare(
  piano
  URL      https://freepats.zenvoid.org/Piano/UprightPianoKW/UprightPianoKW-small-SF2-20190703.7z
  URL_HASH SHA256=3bd025e7c2ffa9e6f3f99215ce383c9cebbac991cfbf9be1453cdb4328ec3492
)
FetchContent_MakeAvailable(tsf miniaudio piano)
set(PIANO_SOUNDFONT "${piano_SOURCE_DIR}/UprightPianoKW-small-20190703.sf2")

# Needed by the libraries below and by everything that links to them.
find_package(Threads REQUIRED)
if(UNIX AND NOT APPLE)
  find_package(X11 REQUIRED)
endif()

# Programs go to the top of the build folder.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")

# A part may only use those above it. Headers are included with their folder, such as
# "core/Score.h".
add_subdirectory(core)
add_subdirectory(musicxml)
add_subdirectory(audio)
add_subdirectory(layout)
add_subdirectory(app)

option(RASTRALO_SETUP "Let cpack make a setup for Windows, which downloads the WiX Toolset" OFF)
if(UNIX AND NOT APPLE)
  include(Packages.cmake)
elseif(WIN32 AND RASTRALO_SETUP)
  include(WindowsSetup.cmake)
endif()

option(RASTRALO_BUILD_TESTS "Build the unit tests, which downloads GoogleTest" ON)
if(RASTRALO_BUILD_TESTS)
  set(INSTALL_GTEST OFF CACHE BOOL "Install GoogleTest")
  set(BUILD_GMOCK OFF CACHE BOOL "Build GoogleMock")
  set(gtest_force_shared_crt ON CACHE BOOL "Use the same runtime library as the program on Windows")
  FetchContent_Declare(
    googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG        v1.17.0
    GIT_SHALLOW    TRUE
  )
  FetchContent_MakeAvailable(googletest)
  rastralo_use_as_system_library(gtest gtest_main)

  enable_testing()
  add_subdirectory(tests)
endif()

# "cmake --build <folder> --target coverage" runs the unit tests and writes a report to
# coverage/html in the build folder.
if(RASTRALO_COVERAGE AND RASTRALO_BUILD_TESTS)
  # Both have to be of the same version as the compiler, and usually lie next to it.
  string(REGEX MATCH "^[0-9]+" llvm_version "${CMAKE_CXX_COMPILER_VERSION}")
  get_filename_component(llvm_folder "${CMAKE_CXX_COMPILER}" DIRECTORY)
  foreach(tool cov profdata)
    string(TOUPPER "LLVM_${tool}" variable)
    find_program(${variable} NAMES llvm-${tool}-${llvm_version} llvm-${tool} HINTS "${llvm_folder}")
    if(NOT ${variable})
      message(FATAL_ERROR "llvm-${tool} was not found, which belongs to LLVM ${llvm_version}")
    endif()
  endforeach()
  include(ProcessorCount)
  ProcessorCount(processors)
  if(processors LESS 1)
    set(processors 1)
  endif()
  # The program is there for its windows. They have no tests, but are part of the total.
  get_property(programs DIRECTORY tests PROPERTY BUILDSYSTEM_TARGETS)
  list(APPEND programs Rastralo)
  set(program_files "")
  foreach(program IN LISTS programs)
    list(APPEND program_files "$<TARGET_FILE:${program}>")
  endforeach()
  string(REPLACE ";" "|" program_files "${program_files}")
  add_custom_target(coverage
    COMMAND "${CMAKE_COMMAND}" "-DBUILD_DIR=${CMAKE_BINARY_DIR}"
            "-DSOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}" "-DPROGRAMS=${program_files}"
            "-DLLVM_COV=${LLVM_COV}" "-DLLVM_PROFDATA=${LLVM_PROFDATA}" "-DJOBS=${processors}"
            "-DCONFIG=$<CONFIG>" -P "${CMAKE_CURRENT_SOURCE_DIR}/CoverageReport.cmake"
    DEPENDS ${programs}
    WORKING_DIRECTORY "${CMAKE_BINARY_DIR}"
    COMMENT "Measuring what the unit tests reach"
    USES_TERMINAL
    VERBATIM)
endif()

# "cmake --build <folder> --target docs" writes the documentation of the code to docs/html
# in the build folder. It is not part of a normal build.
find_package(Doxygen QUIET OPTIONAL_COMPONENTS dot)
if(DOXYGEN_FOUND)
  set(DOXYGEN_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/docs")
  set(DOXYGEN_USE_MDFILE_AS_MAINPAGE "${CMAKE_CURRENT_SOURCE_DIR}/../README.md")
  # This is a program rather than a library, so the inner workings matter, too.
  set(DOXYGEN_EXTRACT_PRIVATE YES)
  set(DOXYGEN_EXTRACT_STATIC YES)
  set(DOXYGEN_EXTRACT_ANON_NSPACES YES)
  set(DOXYGEN_WARN_NO_PARAMDOC YES)
  # Code that depends on the system, and a macro that looks like a function.
  set(DOXYGEN_MACRO_EXPANSION YES)
  set(DOXYGEN_EXPAND_ONLY_PREDEF YES)
  set(DOXYGEN_PREDEFINED RASTRALO_HAS_PDF "wxIMPLEMENT_APP(app)=")
  doxygen_add_docs(docs core musicxml audio layout app ../README.md ../docs/building.md COMMENT "Writing the documentation to docs/html")
else()
  message(STATUS "Doxygen not found, so there is no \"docs\" target")
endif()

# "cmake --build <folder> --target lint" looks for common mistakes; .clang-tidy lists the checks.
find_program(RUN_CLANG_TIDY NAMES run-clang-tidy run-clang-tidy.py)
if(RUN_CLANG_TIDY)
  # Clang may not find the standard library of GCC, so tell it where that is.
  set(lint_arguments "")
  if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    foreach(directory IN LISTS CMAKE_CXX_IMPLICIT_INCLUDE_DIRECTORIES)
      if(directory MATCHES "/c\\+\\+")
        list(APPEND lint_arguments "-extra-arg-before=-isystem${directory}")
      endif()
    endforeach()
    if(lint_arguments)
      list(APPEND lint_arguments "-extra-arg-before=-nostdinc++")
    endif()
  endif()
  # It needs a lot of memory, so leave some of the processors alone.
  include(ProcessorCount)
  ProcessorCount(processors)
  math(EXPR lint_jobs "(${processors} + 1) / 2")
  if(lint_jobs LESS 1)
    set(lint_jobs 1)
  endif()
  set(RASTRALO_LINT_JOBS ${lint_jobs} CACHE STRING "How many files clang-tidy checks at once")
  add_custom_target(lint
    COMMAND "${RUN_CLANG_TIDY}" -quiet -p "${CMAKE_BINARY_DIR}" -j ${RASTRALO_LINT_JOBS} ${lint_arguments}
            "source/(core|musicxml|audio|layout|app|tests)/.*[.]cpp$$"
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    COMMENT "Looking for mistakes with clang-tidy"
    USES_TERMINAL
    VERBATIM)
else()
  message(STATUS "clang-tidy not found, so there is no \"lint\" target")
endif()
