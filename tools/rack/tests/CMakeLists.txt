# The slot library's own test build (ROADMAP B714): rack_test against every module modules.json names (the test-only
# ones included), clean and once per plant. Configured and run by tools/rack_check.py in ./verify full; it needs the
# sibling trees at their pins and FOUNDATIONS, and no engine.
#   HORDE_RACK_CHOC_DIR       a directory holding choc/ (rack_check.py passes the repo's libs/choc)
#   HORDE_RACK_LEDGERS        the ledger files (rack_check.py passes the test plug-in's and the test module's)
#   HORDE_RACK_TEST_MODULES   the modules.json keys to host (default: all of them)
#   HORDE_RACK_RTSAN          ON: the real-time build (rack_rtsan_probe under -fsanitize=realtime), nothing else
cmake_minimum_required(VERSION 3.20)
project(horde_rack_tests CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()
# 13.3: Scape writes numbers with std::to_chars for double (see tools/engine-preview/CMakeLists.txt).
set(CMAKE_OSX_DEPLOYMENT_TARGET "13.3" CACHE STRING "")

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/.. ${CMAKE_BINARY_DIR}/rack)
if(NOT HORDE_RACK_TEST_MODULES)
  string(JSON n LENGTH "${HORDE_RACK_MODULES_JSON}" modules)
  math(EXPR last "${n} - 1")
  foreach(i RANGE ${last})
    string(JSON k GET "${HORDE_RACK_MODULES_JSON}" modules ${i} key)
    horde_rack_wanted(wanted ${i})
    if(wanted)
      list(APPEND HORDE_RACK_TEST_MODULES ${k})
    endif()
  endforeach()
endif()

option(HORDE_RACK_RTSAN "the RealtimeSanitizer build of the rack's audio path" OFF)
if(HORDE_RACK_RTSAN)
  # Every module's DSP is compiled by this compiler too, so a call it makes on the audio thread is seen, not assumed.
  horde_rack_library(rack_rt)
  horde_rack_registry(reg_rt RACK rack_rt MODULES ${HORDE_RACK_TEST_MODULES} LEDGERS ${HORDE_RACK_LEDGERS})
  # rack_rtsan_probe_alloc: the same probe on a rack whose process() allocates (HORDE_RACK_PLANT_ALLOC), the must-fail.
  horde_rack_library(rack_rt_alloc DEFINES HORDE_RACK_PLANT_ALLOC)
  horde_rack_registry(reg_rt_alloc RACK rack_rt_alloc MODULES ${HORDE_RACK_TEST_MODULES} LEDGERS ${HORDE_RACK_LEDGERS})
  foreach(probe rack_rtsan_probe rack_rtsan_probe_alloc)
    add_executable(${probe} rack_rtsan_probe.cpp)
    target_compile_options(${probe} PRIVATE -fsanitize=realtime -O1 -g -fno-omit-frame-pointer)
    target_link_options(${probe} PRIVATE -fsanitize=realtime)
  endforeach()
  target_link_libraries(rack_rtsan_probe PRIVATE reg_rt)
  target_link_libraries(rack_rtsan_probe_alloc PRIVATE reg_rt_alloc)
  return()
endif()

horde_rack_library(rack_clean)
horde_rack_registry(reg_clean RACK rack_clean MODULES ${HORDE_RACK_TEST_MODULES} LEDGERS ${HORDE_RACK_LEDGERS})
add_executable(rack_test rack_test.cpp)
target_link_libraries(rack_test PRIVATE reg_clean)
target_include_directories(rack_test PRIVATE ${HORDE_RACK_ROOT}/shared)
# A slot that keeps its module's own whole patch (patch_host.h).
add_executable(patch_test patch_test.cpp)
target_link_libraries(patch_test PRIVATE reg_clean)
target_include_directories(patch_test PRIVATE ${HORDE_RACK_ROOT}/shared)

# The must-fail builds, one fault each (rack.cpp, chunk.cpp):
#   off-keeps-gains  an off slot keeps its I/O gains in the path (RS-4.8 as it stood; the +-6 dB checks)
#   deaf             the slot passes its input and never runs its module
#   no-values        the host's values never reach the module (it plays its defaults; the old reverb-deaf plant's fault)
#   idle-cut         the idle path cuts every slot, tails and all (the old reverb-idle plant's fault)
#   level-cut        a slot stops once its output is quiet (under 1e-7), whatever tail its module declares
#   never-cut        no slot is ever skipped for its tail: an idle instance runs every module forever
#   drop-slot-state  a save forgets the first slot's record (the round trip)
#   ignore-legacy    the legacy reader consumes version 5 and 6 lines and drops what they say (the migration)
#   guard-no-latch   the non-finite guard zeroes a sample and counts nothing (RS-7.9: latch and report)
#   infinite-as-finite  kInfiniteTail read as 2^32 - 1 samples
#   apply-via-dry    a load passes through the dry state (the first S1 build), so a slot it keeps on restarts
#   no-const-cap     the table takes more constant keys than kMaxKeys (slot_table.cpp's refusal removed)
#   adopt-no-restart a patch load's adoption keeps a slot it leaves on running from before (its tail, a gliding gain)
#   load-drops-device  a patch load sets the Device keys too, to the patch's or their defaults (RS-4.5)
#   adopt-stale      a patch load staged before a state restore still lands over it (its epoch never checked)
#   restore-no-wait  a state restore writes while an adoption it raced is still storing (the one-writer rule's wait gone)
#   after-outside    a load's caller's part (adopt's after: the test plug-in's late sets) runs after the adoption's mark
#                    is cleared, so a restore that races it does not wait and the caller's stores land over the restore
#   hard-switch      a slot's switch steps between its input and its output, no fade (RC-5.2)
#   no-mod           a route's (add, keep) never reaches the module
foreach(plant OFF_KEEPS_GAINS DEAF NO_VALUES IDLE_CUT LEVEL_CUT NEVER_CUT DROP_SLOT_STATE IGNORE_LEGACY GUARD_NO_LATCH INFINITE_AS_FINITE APPLY_VIA_DRY
              NO_CONST_CAP ADOPT_NO_RESTART LOAD_DROPS_DEVICE ADOPT_STALE RESTORE_NO_WAIT
              AFTER_OUTSIDE HARD_SWITCH NO_MOD)
  string(TOLOWER ${plant} name)
  string(REPLACE "_" "-" name ${name})
  horde_rack_library(rack_${name} DEFINES HORDE_RACK_PLANT_${plant})
  horde_rack_registry(reg_${name} RACK rack_${name} MODULES ${HORDE_RACK_TEST_MODULES} LEDGERS ${HORDE_RACK_LEDGERS})
  add_executable(rack_test_${name} rack_test.cpp)
  target_link_libraries(rack_test_${name} PRIVATE reg_${name})
  target_include_directories(rack_test_${name} PRIVATE ${HORDE_RACK_ROOT}/shared)
endforeach()
# patch_test's: a patch load leaves a slot the module and the text of the patch before. Its toy sees it in every build.
horde_rack_library(rack_patch-stays DEFINES HORDE_RACK_PLANT_PATCH_STAYS)
horde_rack_registry(reg_patch-stays RACK rack_patch-stays MODULES ${HORDE_RACK_TEST_MODULES} LEDGERS ${HORDE_RACK_LEDGERS})
add_executable(patch_test_patch-stays patch_test.cpp)
target_link_libraries(patch_test_patch-stays PRIVATE reg_patch-stays)
target_include_directories(patch_test_patch-stays PRIVATE ${HORDE_RACK_ROOT}/shared)
