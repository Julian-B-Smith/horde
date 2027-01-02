# The hosted-module admission harness (ROADMAP B561, ADR-295). Configured and built by
# tools/admission_check.py into horde's build-admission/ directory, never by the root
# CMakeLists.txt: a module's sources live in a sibling tree that CI and most clones do not have.
#
# THE MODULE IS BUILT BY ITS OWN BUILD. Scape's core/CMakeLists.txt is added as a subdirectory
# (EXCLUDE_FROM_ALL: only its scape_core library is built, because the harness links it), so its
# arithmetic flags are Scape's own (-ffp-contract=fast since its Q-026): the module admitted is
# the module that ships. Kiln's is added the same way, and its kiln_core carries Kiln's own
# PRIVATE -ffp-contract=off (Kiln D-007 item 4), and so is Mangle's, whose mangle_core carries
# Mangle's own PRIVATE -ffp-contract=off (B726; Mangle seq 8 asks that core/src is never compiled
# into the harness target). Each binary directory is under this build's, so nothing is written
# into a sibling tree.
#
# ONE BINARY, ANY OF THREE TREES. HORDE_SCAPE_DIR builds the Scape adapter, HORDE_KILN_DIR the
# Kiln adapter (the EQ and the drive, one file, one build), HORDE_MANGLE_DIR the Mangle adapter;
# at least one is required.
#
# The harness itself carries no flags of its own beyond CMake's Release defaults. The one
# exception is ADMISSION_RTSAN (row A10): the sanitizer build, configured with a RealtimeSanitizer
# compiler, adds -fsanitize=realtime to the harness and its link.
cmake_minimum_required(VERSION 3.20)
project(horde_admission CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

if(NOT DEFINED HORDE_SCAPE_DIR AND NOT DEFINED HORDE_KILN_DIR AND NOT DEFINED HORDE_MANGLE_DIR
   AND NOT DEFINED HORDE_BULWARK_DIR AND NOT DEFINED HORDE_ECHO_DIR)
  message(FATAL_ERROR "set HORDE_SCAPE_DIR, HORDE_KILN_DIR, HORDE_MANGLE_DIR, HORDE_BULWARK_DIR and/or HORDE_ECHO_DIR to a module tree (tools/admission_check.py does)")
endif()

add_executable(admission_harness harness.cpp)

if(DEFINED HORDE_SCAPE_DIR)
  add_subdirectory(${HORDE_SCAPE_DIR}/core ${CMAKE_BINARY_DIR}/scape EXCLUDE_FROM_ALL)
  target_sources(admission_harness PRIVATE scape_adapter.cpp)
  target_link_libraries(admission_harness PRIVATE scape_core)
  target_compile_definitions(admission_harness PRIVATE ADMISSION_SCAPE=1)
endif()

if(DEFINED HORDE_KILN_DIR)
  # module.h includes foundations/fx_operator.h. Scape's build supplies it through scape_core's
  # PUBLIC include (a copy Scape vendors); Kiln vendors none, and FOUNDATIONS is private, so its
  # headers are never copied into horde's tracked tree (the human's ruling of 2026-08-15, see the
  # root CMakeLists.txt). The driver locates a FOUNDATIONS tree and passes its include directory.
  if(NOT DEFINED HORDE_FOUNDATIONS_INCLUDE)
    message(FATAL_ERROR "the Kiln adapter needs foundations/fx_operator.h: set HORDE_FOUNDATIONS_INCLUDE (tools/admission_check.py does)")
  endif()
  add_subdirectory(${HORDE_KILN_DIR}/core ${CMAKE_BINARY_DIR}/kiln EXCLUDE_FROM_ALL)
  # The module admitted is the module that ships: if Kiln's own build stopped applying its
  # contraction flag, the DSP would be judged with a rounding it does not ship with. Kiln's flag
  # is PRIVATE and only on kiln_core (core/src), so this asserts it is there.
  get_target_property(kiln_opts kiln_core COMPILE_OPTIONS)
  string(FIND "${kiln_opts}" "-ffp-contract=off" kiln_fp)
  if(kiln_fp EQUAL -1)
    message(FATAL_ERROR "kiln_core is not built with Kiln's own -ffp-contract=off (Kiln D-007): the module admitted would not be the module that ships")
  endif()
  target_sources(admission_harness PRIVATE kiln_adapter.cpp)
  target_link_libraries(admission_harness PRIVATE kiln_core)
  target_include_directories(admission_harness PRIVATE ${HORDE_FOUNDATIONS_INCLUDE})
  target_compile_definitions(admission_harness PRIVATE ADMISSION_KILN=1)
endif()

if(DEFINED HORDE_MANGLE_DIR)
  # Mangle vendors no foundations/fx_operator.h either (its own mirror is mangle/fx_decl.h, which
  # module.h does not read), so the same FOUNDATIONS include as Kiln's (Mangle seq 8 §2).
  if(NOT DEFINED HORDE_FOUNDATIONS_INCLUDE)
    message(FATAL_ERROR "the Mangle adapter needs foundations/fx_operator.h: set HORDE_FOUNDATIONS_INCLUDE (tools/admission_check.py does)")
  endif()
  add_subdirectory(${HORDE_MANGLE_DIR}/core ${CMAKE_BINARY_DIR}/mangle EXCLUDE_FROM_ALL)
  # The module admitted is the module that ships, as for Kiln: Mangle's flag is PRIVATE and only on
  # mangle_core (core/src, a compiler-id generator expression whose text holds the flag).
  get_target_property(mangle_opts mangle_core COMPILE_OPTIONS)
  string(FIND "${mangle_opts}" "-ffp-contract=off" mangle_fp)
  if(mangle_fp EQUAL -1)
    message(FATAL_ERROR "mangle_core is not built with Mangle's own -ffp-contract=off: the module admitted would not be the module that ships")
  endif()
  target_sources(admission_harness PRIVATE mangle_adapter.cpp)
  target_link_libraries(admission_harness PRIVATE mangle_core)
  target_include_directories(admission_harness PRIVATE ${HORDE_FOUNDATIONS_INCLUDE})
  target_compile_definitions(admission_harness PRIVATE ADMISSION_MANGLE=1)
endif()

if(DEFINED HORDE_BULWARK_DIR AND DEFINED HORDE_ECHO_DIR)
  # Each vendors its own foundations headers, and Bulwark's registry.h is not the others': one build, one of them.
  message(FATAL_ERROR "build Bulwark's harness and Echo's apart")
endif()

if(DEFINED HORDE_BULWARK_DIR)
  # Header-only: its fp flag is an INTERFACE option, so it reaches this program with the link.
  add_subdirectory(${HORDE_BULWARK_DIR}/core ${CMAKE_BINARY_DIR}/bulwark EXCLUDE_FROM_ALL)
  get_target_property(bulwark_opts bulwarkcore INTERFACE_COMPILE_OPTIONS)
  string(FIND "${bulwark_opts}" "-ffp-contract=off" bulwark_fp)
  if(bulwark_fp EQUAL -1)
    message(FATAL_ERROR "bulwarkcore is not built with Bulwark's own -ffp-contract=off: the module admitted would not be the module that ships")
  endif()
  target_sources(admission_harness PRIVATE bulwark_adapter.cpp)
  target_link_libraries(admission_harness PRIVATE bulwarkcore)
  target_compile_definitions(admission_harness PRIVATE ADMISSION_BULWARK=1)
endif()

if(DEFINED HORDE_ECHO_DIR)
  add_subdirectory(${HORDE_ECHO_DIR}/core ${CMAKE_BINARY_DIR}/echo EXCLUDE_FROM_ALL)
  target_sources(admission_harness PRIVATE echo_adapter.cpp)
  target_link_libraries(admission_harness PRIVATE echocore)
  target_compile_definitions(admission_harness PRIVATE ADMISSION_ECHO=1)
endif()
target_compile_definitions(admission_harness PRIVATE ADMISSION_MANIFEST_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../rack/manifests")

option(ADMISSION_RTSAN "Build the harness under RealtimeSanitizer (row A10)" OFF)
if(ADMISSION_RTSAN)
  target_compile_definitions(admission_harness PRIVATE ADMISSION_RTSAN=1)
  # -O1 -g and frame pointers: the reported stacks name the module's source lines
  target_compile_options(admission_harness PRIVATE -fsanitize=realtime -O1 -g -fno-omit-frame-pointer)
  target_link_options(admission_harness PRIVATE -fsanitize=realtime)
endif()
