# horde ENGINE PREVIEW (B624): a throwaway plug-in around the clean-room engine, for playing it in Live. A project of
# its own on purpose: the main build, its gates and its plug-in identity don't change, and it configures only where the
# engine's export exists. Use build.sh, which exports the engine from a named commit, never the builder's working tree.
#   HORDE_ENGINE2_DIR   the exported engine2/ directory (required)
#   HORDE_LIBS_DIR      libs/ with clap, clap-wrapper and choc (default: this repo's)
#   HORDE_PREVIEW_WEBVIEW, HORDE_PREVIEW_PAGE   the window (below)
#   HORDE_PRODUCT       ON: the plug-in is horde, the product (ADR-439), not the preview: the identity block below
#   each hosted module's tree, read only, and HORDE_FOUNDATIONS_DIR: the variables tools/rack/modules.json names (below)
#   HORDE_PREVIEW_RTSAN   ON: B718's RealtimeSanitizer build alone (below; tools/rack_check.py part D configures it with
#                         the sanitizer compiler): no wrapper, no plug-in formats, no SDK download
#   HORDE_PREVIEW_BANK_INC  an already levelled bank_embedded.inc from this same engine commit, copied instead of levelled
#                         again (minutes); part D passes part C's
cmake_minimum_required(VERSION 3.20)
# 13.3, not 11.0 as before B710: a hosted module's core (B710's) writes numbers with std::to_chars for double (no locale,
# no allocation, any thread), which libc++ offers from macOS 13.3. Lowering only that module's target would leave a
# bundle claiming 11.0 that can't load there; this says what the bundle needs.
set(CMAKE_OSX_DEPLOYMENT_TARGET "13.3" CACHE STRING "")
project(horde_engine_preview VERSION 0.0.1 LANGUAGES C CXX OBJC OBJCXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)   # Debug is -O0, and its CPU figures would mean nothing
endif()
if(NOT HORDE_ENGINE2_DIR)
  message(FATAL_ERROR "set HORDE_ENGINE2_DIR to an exported engine2/ (see build.sh)")
endif()
set(HORDE_REPO_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../..)
set(HORDE_LIBS_DIR ${HORDE_REPO_ROOT}/libs CACHE PATH "libs/ with clap and clap-wrapper")

# ---- identity block (product_identity.h holds what the code reads; tools/product_identity_check.py holds the two together)
# The file name is mindlathe-horde because the legacy plug-in's bundles are already called horde.
option(HORDE_PRODUCT "build horde, the product (ADR-439), instead of the engine preview" OFF)
if(HORDE_PRODUCT)
  add_compile_definitions(HORDE_PRODUCT)
  set(PREVIEW_OUTPUT_NAME "mindlathe-horde")
  set(PREVIEW_BUNDLE_ID "com.mindlathe.horde")
  set(PREVIEW_AU_MANUFACTURER "Mndl")   # every new Mindlathe plug-in's (B398)
  set(PREVIEW_AU_SUBTYPE "Hord")
  set(PREVIEW_DISPLAY_NAME "horde (new)")
else()
  set(PREVIEW_OUTPUT_NAME "horde-engine-preview")
  set(PREVIEW_BUNDLE_ID "com.mindlathe.horde-engine-preview")
  set(PREVIEW_AU_MANUFACTURER "LfTk")
  set(PREVIEW_AU_SUBTYPE "HsEp")   # its own, so Live can't confuse it with any other horde AU
  set(PREVIEW_DISPLAY_NAME "horde ENGINE PREVIEW")
endif()
# ---- end identity block

option(HORDE_PREVIEW_RTSAN "B718: the RealtimeSanitizer build of the shell alone" OFF)
# The same pinned SDK commits as the main build's CMakeLists.txt, and for the same reason: clap-wrapper's own download
# names them by git tag, which its owner can move. Bumping one means bumping it there too. The RealtimeSanitizer build
# needs neither SDK nor the wrapper: it builds bare CLAPs.
if(NOT HORDE_PREVIEW_RTSAN)
include(FetchContent)
FetchContent_Declare(horde_vst3sdk
  GIT_REPOSITORY https://github.com/steinbergmedia/vst3sdk.git
  GIT_TAG 9fad9770f2ae8542ab1a548a68c1ad1ac690abe0   # v3.8.0_build_66
  GIT_SUBMODULES base public.sdk pluginterfaces cmake
  SOURCE_SUBDIR populate-only)
FetchContent_MakeAvailable(horde_vst3sdk)
set(VST3_SDK_ROOT ${horde_vst3sdk_SOURCE_DIR})
FetchContent_Declare(horde_audiounitsdk
  GIT_REPOSITORY https://github.com/apple/AudioUnitSDK.git
  GIT_TAG 53a9a2008aae7fb1b0a9f093dd523b9b12f6c0d9   # AudioUnitSDK-1.1.0
  SOURCE_SUBDIR populate-only)
FetchContent_MakeAvailable(horde_audiounitsdk)
set(AUDIOUNIT_SDK_ROOT ${horde_audiounitsdk_SOURCE_DIR})
set(CLAP_WRAPPER_DOWNLOAD_DEPENDENCIES OFF CACHE BOOL "" FORCE)
endif()
add_subdirectory(${HORDE_LIBS_DIR}/clap ${CMAKE_BINARY_DIR}/libs/clap EXCLUDE_FROM_ALL)
if(NOT HORDE_PREVIEW_RTSAN)
  # clap-wrapper as the main build compiles it: the vendored copy with libs/patches applied, never the bare submodule
  # (the root CMakeLists.txt's HS_CLAP_WRAPPER_PATCHES, in the same order; tools/clap_wrapper_patch_check.py guards
  # this list and the built trees). Its source-location cache variable is FORCEd to the copy, because the wrapper sets
  # it CACHE without FORCE and a tree configured before the patch would keep compiling the unpatched sources.
  set(PREVIEW_CLAP_WRAPPER_DIR ${CMAKE_BINARY_DIR}/clap-wrapper-patched)
  set(PREVIEW_CLAP_WRAPPER_PATCHES
      ${HORDE_REPO_ROOT}/libs/patches/clap-wrapper-vst3-rescan-null-handler.patch
      ${HORDE_REPO_ROOT}/libs/patches/clap-wrapper-auv2-state-uninitialized.patch
      ${HORDE_REPO_ROOT}/libs/patches/clap-wrapper-auv2-uninit-param-carry.patch
      ${HORDE_REPO_ROOT}/libs/patches/clap-wrapper-vst3-latency-inactive.patch)
  execute_process(COMMAND ${CMAKE_COMMAND} -DSRC=${HORDE_LIBS_DIR}/clap-wrapper -DOUT=${PREVIEW_CLAP_WRAPPER_DIR}
                          "-DPATCH=${PREVIEW_CLAP_WRAPPER_PATCHES}" -P ${HORDE_REPO_ROOT}/libs/patches/apply_patch.cmake
                  RESULT_VARIABLE PREVIEW_CLAP_WRAPPER_RC)
  if(NOT PREVIEW_CLAP_WRAPPER_RC EQUAL 0)
    message(FATAL_ERROR "clap-wrapper patch not applied (see the error above)")
  endif()
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${PREVIEW_CLAP_WRAPPER_PATCHES})
  set(CLAP_WRAPPER_CMAKE_CURRENT_SOURCE_DIR ${PREVIEW_CLAP_WRAPPER_DIR}/clap-wrapper CACHE STRING "Clap Wrapper Source Location" FORCE)
  add_subdirectory(${PREVIEW_CLAP_WRAPPER_DIR}/clap-wrapper ${CMAKE_BINARY_DIR}/libs/clap-wrapper EXCLUDE_FROM_ALL)
endif()

# GUI 3's page in a web view (B628) is the window; OFF builds the plain AppKit one instead, the fallback until the page
# has been tried in Live. HORDE_PREVIEW_PAGE names the one self-contained HTML file to embed: the stand-in by default,
# or what tools/gui3_inline.py writes from docs/design/gui3.
option(HORDE_PREVIEW_WEBVIEW "host GUI 3's page in a web view (OFF: the AppKit window)" ON)
set(HORDE_PREVIEW_PAGE ${CMAKE_CURRENT_SOURCE_DIR}/standin_page.html CACHE FILEPATH "the page the web view shows")

# The stand-in's heading names the preview; the product's window says its own name.
if(HORDE_PRODUCT AND HORDE_PREVIEW_PAGE STREQUAL "${CMAKE_CURRENT_SOURCE_DIR}/standin_page.html")
  file(READ ${HORDE_PREVIEW_PAGE} standin)
  string(REPLACE "horde ENGINE PREVIEW" "${PREVIEW_DISPLAY_NAME}" standin "${standin}")
  set(PREVIEW_PAGE ${CMAKE_BINARY_DIR}/generated/standin_page.html)
  file(CONFIGURE OUTPUT ${PREVIEW_PAGE} CONTENT "${standin}" @ONLY)   # rewritten only when it changed
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${HORDE_PREVIEW_PAGE})
else()
  set(PREVIEW_PAGE ${HORDE_PREVIEW_PAGE})
endif()

# choc as the main build compiles it: the vendored copy with libs/patches applied, never the bare submodule (the root
# CMakeLists.txt's HS_CHOC_PATCHES, in the same order; tools/choc_patch_check.py guards that list). The patches touch
# only the Windows backend, so on macOS they change nothing; using the same copy keeps one choc in the repo.
set(PREVIEW_CHOC_DIR ${CMAKE_BINARY_DIR}/choc-patched)
set(PREVIEW_CHOC_PATCHES
    ${HORDE_REPO_ROOT}/libs/patches/choc-webview2-navigation.patch
    ${HORDE_REPO_ROOT}/libs/patches/choc-webview2-permissions.patch
    ${HORDE_REPO_ROOT}/libs/patches/choc-webview2-external-drop.patch)
execute_process(COMMAND ${CMAKE_COMMAND} -DSRC=${HORDE_LIBS_DIR}/choc/choc -DOUT=${PREVIEW_CHOC_DIR} "-DPATCH=${PREVIEW_CHOC_PATCHES}"
                        -P ${HORDE_REPO_ROOT}/libs/patches/apply_patch.cmake
                RESULT_VARIABLE PREVIEW_CHOC_RC)
if(NOT PREVIEW_CHOC_RC EQUAL 0)
  message(FATAL_ERROR "choc patch not applied (see the error above)")
endif()

# The rack (B714): the generic module slot, tools/rack, and every module tools/rack/modules.json hands the default
# plug-in (its non-test entries), each from its pin: a tree at exactly its .pin's commit with its clean paths as that
# commit has them, or the configure stops (the module played is the module admitted), and FOUNDATIONS pinned by tree
# (tools/rack/pins/foundations.pin), its fx_operator.h byte-identical to every copy a module vendors. tools/rack/CMakeLists.txt says
# how. Nothing here names a module.
set(HORDE_RACK_CHOC_DIR ${PREVIEW_CHOC_DIR})
add_subdirectory(${HORDE_REPO_ROOT}/tools/rack ${CMAKE_BINARY_DIR}/rack)
set(PREVIEW_LEDGERS ${CMAKE_CURRENT_SOURCE_DIR}/host_ids.lock.json)
horde_rack_library(preview_rack)
horde_rack_registry(preview_rack_modules RACK preview_rack MODULES ${HORDE_RACK_DEFAULT_MODULES} LEDGERS ${PREVIEW_LEDGERS})
# The rack with no module at all: "the build as it was", the reference every off-is-bit-identical check is held to.
horde_rack_registry(preview_rack_none RACK preview_rack MODULES LEDGERS ${PREVIEW_LEDGERS})
# The rack that never sends a value (tools/rack/rack.cpp's no-values plant): each module plays its own defaults, the
# deaf control of smoke.cpp's "the values reach the module" checks through the plug-in.
horde_rack_library(preview_rack_novalues DEFINES HORDE_RACK_PLANT_NO_VALUES)
horde_rack_registry(preview_rack_modules_novalues RACK preview_rack_novalues MODULES ${HORDE_RACK_DEFAULT_MODULES} LEDGERS ${PREVIEW_LEDGERS})
# The rack whose patch load sets the Device keys too (tools/rack/chunk.cpp's load-drops-device plant): the control,
# through the plug-in, of smoke.cpp's checks that a preset change keeps them and a save after it carries them (B714 S2).
horde_rack_library(preview_rack_dropsdevice DEFINES HORDE_RACK_PLANT_LOAD_DROPS_DEVICE)
horde_rack_registry(preview_rack_modules_dropsdevice RACK preview_rack_dropsdevice MODULES ${HORDE_RACK_DEFAULT_MODULES} LEDGERS ${PREVIEW_LEDGERS})

# The page as a byte array, through the same tool the main build embeds its GUI with: it also gives the page a policy
# that runs only the page's own inline scripts and loads nothing from anywhere, and refuses a page that would break it.
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(PAGE_H ${CMAKE_BINARY_DIR}/generated/preview_page.h)
add_custom_command(OUTPUT ${PAGE_H}
  COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/generated
  COMMAND ${Python3_EXECUTABLE} ${HORDE_REPO_ROOT}/tools/embed_file.py ${PREVIEW_PAGE} ${PAGE_H} kPreviewPage
  DEPENDS ${PREVIEW_PAGE} ${HORDE_REPO_ROOT}/tools/embed_file.py
  COMMENT "Embedding the page")
add_custom_target(preview_page DEPENDS ${PAGE_H})

# EXCLUDE_FROM_ALL: the engine's suite and test builds stay unbuilt; only the two libraries below link here.
add_subdirectory(${HORDE_ENGINE2_DIR} ${CMAKE_BINARY_DIR}/engine2 EXCLUDE_FROM_ALL)

# The levelled bank, generated once per engine export (level_bank takes minutes, and a host can't wait for it), and
# B645's demo bank after it (demo_bank.json: four corners and the morph's settings per preset).
add_executable(gen_bank gen_bank.cpp demo_bank.cpp morph_core.cpp)
target_include_directories(gen_bank PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${PREVIEW_CHOC_DIR})
target_link_libraries(gen_bank PRIVATE horde_engine2_bank)
set(BANK_INC ${CMAKE_BINARY_DIR}/generated/bank_embedded.inc)
if(HORDE_PREVIEW_BANK_INC)
  add_custom_command(OUTPUT ${BANK_INC}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/generated
    COMMAND ${CMAKE_COMMAND} -E copy ${HORDE_PREVIEW_BANK_INC} ${BANK_INC}
    DEPENDS ${HORDE_PREVIEW_BANK_INC}
    COMMENT "Copying the bank already levelled on this engine commit")
else()
add_custom_command(OUTPUT ${BANK_INC}
  COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/generated
  COMMAND nice -n 10 $<TARGET_FILE:gen_bank> ${HORDE_ENGINE2_DIR}/data/bank/presets.json ${CMAKE_CURRENT_SOURCE_DIR}/demo_bank.json ${BANK_INC}
  DEPENDS gen_bank ${HORDE_ENGINE2_DIR}/data/bank/presets.json ${CMAKE_CURRENT_SOURCE_DIR}/demo_bank.json
  COMMENT "Levelling the bank")
endif()
# The test patches (test_bank.json), which a wavetable build puts in front of the bank and opens on (ADR-439). Generated
# apart, from the levelled bank, so changing one never levels the bank again; empty where they are off.
# The modulation (ADR-439 A3): the mapping core and the shell's side of it, in every target with preview_plugin.cpp.
set(MOD_SRC mod_patch.cpp ${HORDE_REPO_ROOT}/tools/mapping/mapping.cpp)
option(HORDE_PREVIEW_TEST_PATCHES "Put test_bank.json's patches in front of the bank" OFF)
set(TEST_INC ${CMAKE_BINARY_DIR}/generated/test_embedded.inc)
if(HORDE_PREVIEW_TEST_PATCHES)
  if(EXISTS ${TEST_INC})   # the empty one an OFF configure of this tree wrote is newer than what the rule below reads
    file(STRINGS ${TEST_INC} none REGEX "kTestSize = 0;")
    if(none)
      file(REMOVE ${TEST_INC})
    endif()
  endif()
  add_executable(gen_tests gen_tests.cpp ${MOD_SRC} sound_document.cpp glide_voice.cpp demo_bank.cpp morph_core.cpp ${BANK_INC})
  target_include_directories(gen_tests PRIVATE ${CMAKE_BINARY_DIR}/generated ${CMAKE_CURRENT_SOURCE_DIR} ${HORDE_REPO_ROOT}/tools ${HORDE_REPO_ROOT}/src ${PREVIEW_CHOC_DIR})
  target_link_libraries(gen_tests PRIVATE horde_engine2_bank)
  add_custom_command(OUTPUT ${TEST_INC}
    COMMAND nice -n 10 $<TARGET_FILE:gen_tests> ${CMAKE_CURRENT_SOURCE_DIR}/test_bank.json ${TEST_INC}
    DEPENDS gen_tests ${CMAKE_CURRENT_SOURCE_DIR}/test_bank.json
    COMMENT "Levelling the test patches")
else()
  file(CONFIGURE OUTPUT ${TEST_INC} @ONLY
       CONTENT "static const EmbeddedPreset kTests[] = {{\"\", \"\", nullptr, 0, 0, false}};\nstruct TestGlide { int param; double units; };\nstatic const TestGlide* const kTestGlides[] = {nullptr};\nstatic const char* const kTestMods[] = {\"\"};\ninline constexpr int kTestSize = 0;\n")
endif()
add_custom_target(bank_embedded DEPENDS ${BANK_INC} ${TEST_INC})

if(HORDE_PREVIEW_WEBVIEW)
  set(PREVIEW_WINDOW preview_webview.mm table_page.cpp)
  set(PREVIEW_WINDOW_LIBS "-framework AppKit" "-framework WebKit")
else()
  set(PREVIEW_WINDOW preview_gui.mm)
  set(PREVIEW_WINDOW_LIBS "-framework AppKit")
endif()
# preview-testfx's one entry with FX, written as a chunk's `fx` section (tools/rack/chunk.h) from modules.json, so it
# names no module in code: every default module's slot on (corner A, as the rack reads a patch until S5), each key at
# its default. Its version field is "-": the load says so in the session log (keys load by address). The entry is one
# smoke.cpp names too (bank_fx_checks). `\\n`: the C string's escape, not a newline in the generated line.
set(PREVIEW_TEST_BANK_FX "fx 1\\n")
set(preview_slot 0)
string(JSON preview_n_default LENGTH "${HORDE_RACK_MODULES_JSON}" modules)
math(EXPR preview_last_default "${preview_n_default} - 1")
foreach(i RANGE ${preview_last_default})
  string(JSON only GET "${HORDE_RACK_MODULES_JSON}" modules ${i} test_only)
  if(NOT only)
    math(EXPR preview_slot "${preview_slot} + 1")
    string(JSON module GET "${HORDE_RACK_MODULES_JSON}" modules ${i} module)
    string(APPEND PREVIEW_TEST_BANK_FX "fx.slot ${preview_slot} ${module} - -\\nfx.on ${preview_slot} 0 1\\n")
  endif()
endforeach()
string(APPEND PREVIEW_TEST_BANK_FX "fx.end\\n")
file(WRITE ${CMAKE_BINARY_DIR}/generated/test_bank_fx.inc
     "// Generated by tools/engine-preview/CMakeLists.txt for preview-testfx (B714 S2 round 3). Do not edit.\n"
     "constexpr const char* kTestBankFxPreset = \"Glass horde pad\";\n"
     "constexpr const char* kTestBankFx = \"${PREVIEW_TEST_BANK_FX}\";\n")

# B718: the RealtimeSanitizer build (tools/rack_check.py part D configures it with the sanitizer compiler, so the engine
# above, the rack and every hosted module are compiled by it too). Bare CLAPs, never installed:
#   preview-rtsan                 the shell, with the test configuration's wet bank entry (preview-testfx's, the block
#                                 above), so a preset change adopts FX both dry and wet
#   preview-rtsan-plant-swap-alloc  the same with one allocation in the swap (HORDE_PREVIEW_PLANT_SWAP_ALLOC, where
#                                 adopt and retire happen): part D's must-fire, which must be reported before a clean
#                                 run counts
#   preview-rtsan-smoke           smoke.cpp's --rtsan modes (HORDE_PREVIEW_SMOKE_RTSAN): the realtime scope and the
#                                 schedule that drives a build under it
if(HORDE_PREVIEW_RTSAN)
  foreach(t preview-rtsan preview-rtsan-plant-swap-alloc)
    add_library(${t} MODULE preview_plugin.cpp ${MOD_SRC} glide_voice.cpp sound_document.cpp sound_rows.cpp preset_library.cpp preset_session.cpp bridge_core.cpp morph_core.cpp preview_gui.mm preview_entry.cpp)
    add_dependencies(${t} bank_embedded)
    target_compile_definitions(${t} PRIVATE "HORDE_PREVIEW_BUILD_LABEL=\"${HORDE_PREVIEW_BUILD_LABEL}, RealtimeSanitizer\"" HORDE_PREVIEW_TEST_BANK_FX)
    target_include_directories(${t} PRIVATE ${CMAKE_BINARY_DIR}/generated ${CMAKE_CURRENT_SOURCE_DIR} ${HORDE_REPO_ROOT}/tools ${HORDE_REPO_ROOT}/shared ${HORDE_REPO_ROOT}/src ${PREVIEW_CHOC_DIR})
    target_link_libraries(${t} PRIVATE clap horde_engine2 preview_rack_modules "-framework AppKit")
    target_compile_options(${t} PRIVATE -fsanitize=realtime -g -fno-omit-frame-pointer)
    # Homebrew LLVM emits Objective-C selector stubs (objc_msgSendClass$...) the Command Line Tools' linker cannot
    # resolve; the window is never opened here, so the plain objc_msgSend calls it compiles to instead change nothing.
    target_compile_options(${t} PRIVATE $<$<COMPILE_LANGUAGE:OBJCXX>:-fno-objc-msgsend-selector-stubs -fno-objc-msgsend-class-selector-stubs>)
    target_link_options(${t} PRIVATE -fsanitize=realtime)
    set_target_properties(${t} PROPERTIES PREFIX "" SUFFIX ".clap")
  endforeach()
  target_compile_definitions(preview-rtsan-plant-swap-alloc PRIVATE HORDE_PREVIEW_PLANT_SWAP_ALLOC)
  add_executable(preview-rtsan-smoke smoke.cpp morph_core.cpp glide_voice.cpp)
  add_dependencies(preview-rtsan-smoke bank_embedded)
  target_include_directories(preview-rtsan-smoke PRIVATE ${CMAKE_BINARY_DIR}/generated ${CMAKE_CURRENT_SOURCE_DIR} ${HORDE_REPO_ROOT}/tools ${HORDE_REPO_ROOT}/shared ${HORDE_REPO_ROOT}/src ${PREVIEW_CHOC_DIR})
  target_link_libraries(preview-rtsan-smoke PRIVATE clap horde_engine2_bank)
  target_compile_definitions(preview-rtsan-smoke PRIVATE HORDE_PREVIEW_SMOKE_RTSAN)
  target_compile_options(preview-rtsan-smoke PRIVATE -fsanitize=realtime -g -fno-omit-frame-pointer)
  target_link_options(preview-rtsan-smoke PRIVATE -fsanitize=realtime)
  return()
endif()

add_library(preview-impl STATIC preview_plugin.cpp ${MOD_SRC} glide_voice.cpp sound_document.cpp sound_rows.cpp preset_library.cpp preset_session.cpp bridge_core.cpp morph_core.cpp ${PREVIEW_WINDOW})
# build.sh passes which engine commit and which build this is; the window, the log and the description show it.
set(HORDE_PREVIEW_BUILD_LABEL "engine unknown, build 0" CACHE STRING "")
# In a file, not a flag: build.sh counts every build, and a changed flag would recompile every source.
file(CONFIGURE OUTPUT ${CMAKE_BINARY_DIR}/generated/build_label.h CONTENT "#define HORDE_PREVIEW_BUILD_LABEL \"${HORDE_PREVIEW_BUILD_LABEL}\"\n")
target_compile_definitions(preview-impl PRIVATE HORDE_PREVIEW_LABEL_FILE)
add_dependencies(preview-impl bank_embedded preview_page)
target_include_directories(preview-impl PUBLIC ${CMAKE_BINARY_DIR}/generated ${CMAKE_CURRENT_SOURCE_DIR} ${HORDE_REPO_ROOT}/tools ${HORDE_REPO_ROOT}/shared ${HORDE_REPO_ROOT}/src ${PREVIEW_CHOC_DIR})
target_link_libraries(preview-impl PUBLIC clap clap-wrapper-extensions horde_engine2 preview_rack_modules ${PREVIEW_WINDOW_LIBS})

make_clapfirst_plugins(
  TARGET_NAME horde-engine-preview
  IMPL_TARGET preview-impl
  OUTPUT_NAME "${PREVIEW_OUTPUT_NAME}"
  ENTRY_SOURCE "preview_entry.cpp"
  BUNDLE_IDENTIFIER "${PREVIEW_BUNDLE_ID}"
  BUNDLE_VERSION ${PROJECT_VERSION}
  COPY_AFTER_BUILD FALSE
  PLUGIN_FORMATS CLAP VST3 AUV2
  ASSET_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/assets
  AUV2_MANUFACTURER_NAME "Mindlathe"
  AUV2_MANUFACTURER_CODE "${PREVIEW_AU_MANUFACTURER}"
  AUV2_SUBTYPE_CODE "${PREVIEW_AU_SUBTYPE}"
  AUV2_INSTRUMENT_TYPE "aumu")

# macOS: the wrapper leaves a signature that doesn't verify, and Live's scanner skips such a bundle without a log line.
foreach(fmt clap vst3 auv2)
  add_custom_command(TARGET horde-engine-preview_${fmt} POST_BUILD
    COMMAND codesign --force -s - "$<TARGET_BUNDLE_DIR:horde-engine-preview_${fmt}>" VERBATIM)
endforeach()

# The smoke test's must-fail builds, bare CLAPs never installed. They keep the AppKit window whatever
# HORDE_PREVIEW_WEBVIEW says, so every build compiles the fallback and it can't rot unseen.
#   preview-plant        the routes removed, the retired Voices limit of 4 put back, pitch bends dropped, the output tap
#                        frozen after its first block, a state chunk that forgets the morph (B636), and the
#                        resolver's morph levels dropped, so no source fades (B639), and overruns counted but never
#                        recorded as lines in the session log (B642), and a demo's corners B to D never loaded (B645)
#   preview-plant-map    the bridge's key map shifted one row (the engine's keys and, since B711, the test rows' too), the
#                        output tap hearing silence, and a load filling corner A only, so a factory preset after a demo
#                        keeps the demo's other corners (B645)
#   preview-plant-morph  the pad's position dropped, from the host or the page (B636, B639), alone: every other plant here changes something
#                        the morph's checks also read, which would let its control fail for the wrong reason
#   preview-plant-norack  the rack with no module at all, alone: "the build as it was", the reference every preset must
#                        match bit for bit with every slot off (B714; it stands in for B660's and B710's no-module builds)
#   preview-plant-rack-idle  the idle engine's skip (OU-4) cuts every slot's tail, alone: the control of the tail checks
#                        (B714; B710's reverb-idle plant, generic)
#   preview-plant-silent-refusal  a refused chunk says nothing (no log line, no `load` member), alone: the control of the
#                        loud refusal (B714, acceptance (6))
#   preview-plant-droptest  the page's sets of the test rows (B711) dropped, alone: their descriptors, gestures and host
#                        parameters are all there, so the checks that a page set reaches the host fail for that reason only
#   preview-plant-rack-noftz  the rack called outside the engine's flush-to-zero scope, alone: the control of the slot
#                        meters' unflushed count (B714)
#   preview-plant-rack-novalues  the rack that never sends a value, alone: the deaf control of the Scape checks (B714;
#                        B710's deaf build, generic)
#   preview-plant-preset-keeps-fx  a preset change keeps the FX (S1's behaviour), alone: the control of the S2 checks that
#                        a patch load replaces them (B714 S2, RS-6.15)
#   preview-plant-stale-fx  a preset's engine waiting for the audio thread at a state restore adopts its own (older,
#                        dry) FX at its swap, over the chunk's (S2 round 2), alone: the control of the restore-while-waiting check
#   preview-plant-shadow-wins  a preset chosen after a state restore (before its build) keeps the restore's shadow and
#                        loads none of its own FX (S2 round 3), alone (since round 6 it plants that one fault only)
#   preview-plant-inactive-flush-keeps  while inactive, a preset change a flush makes (the host's Preset event, or the
#                        window's edit it drains) is no load: the old FX and the old engine values stay (S2 round 6), alone
#   preview-plant-save-reads-rack  a save while a built preset's FX wait for their swap writes the rack as it is (the old
#                        patch's FX under the new preset), alone (S2 round 6)
#   preview-plant-late-set-dropped  a rack value the host sets after a preset change, before its swap, is lost at the
#                        swap (no replay), alone: the control of the later-event-wins checks (S2 round 6)
#   preview-plant-late-set-any  the swap replays rack sets made BEFORE the change too, alone: the control of the
#                        other order (a set before the change is replaced by the patch)
#   preview-plant-replay-outside  the late sets replayed after the rack's adoption returns, outside the one-writer rule,
#                        so a restore that begins then writes first (S2 round 7), alone
#   preview-plant-resend-counts  a same-value re-send of Preset counts as a change, so a value set after the real change
#                        looks earlier than it and is replaced (S2 round 7), alone
#   preview-plant-reload-no-count  the page's reload of the preset playing counts as no change, so a value set before
#                        it survives it (S2 round 7), alone
#   preview-plant-save-ignores-due  a save writes the waiting slot's patch, not a later change's still due (S2 round 7),
#                        alone
#   preview-plant-deactivate-leaves-due  a deactivation leaves a change still due to the activation, which loads it with
#                        no late sets (S2 round 7), alone
#   preview-plant-page-loads-twice  the frame that completes the page's preset load while inactive loads it again, over
#                        every rack value set since its edit drained (S2 round 8), alone
#   preview-plant-first-activation-loads  the first activation loads its preset's FX even when the build keeps the
#                        shadow an inactive flush marked, over the rack values that flush set (S2 round 8), alone
#   preview-plant-forget-own-count  a swap forgets the late sets made at its own slot's count too, so a second change
#                        between the build's two reads loses the values set after it, unreported (S2 round 8), alone
#   preview-plant-inactive-no-rescan  a preset load while inactive never asks the host to rescan (S2 round 3), alone
#   preview-plant-load-drops-device  a patch load sets the Device keys too (the rack's load-drops-device plant), alone
#   preview-plant-deactivate-drops-fx  a deactivation throws away a preset's slot still waiting for the audio thread,
#                        its FX with it, so the next activation plays the old patch's FX (S2 round 4), alone
#   preview-testfx       NOT a plant: the plug-in with one bank entry carrying FX (test_bank_fx.inc below), so the bank's
#                        fx text, staged and adopted, is exercised; every product entry is dry today (S2 round 3)
#   preview-plant-bank-fx-dropped  preview-testfx with the entry's fx text never read, alone: its control
# S2 round 9 (ADR-417 r3 and r4, and the round's review findings):
#   preview-plant-page-load-beats-restore  a page preset load that arrived before a host state restore and drains after
#                        it wins over it (the drain's order, round 8's), alone
#   preview-testfx-default  NOT a plant: preview-testfx whose DEFAULT preset is the entry carrying FX, so the first
#                        activation's load of the default preset's FX (r4) is visible (every product entry is dry)
#   preview-plant-first-flush-unloaded  preview-testfx-default created holding the manifest's defaults (round 8's: the
#                        shadow at the manifest's defaults, no FX; since ADR-418 r4, no default preset at creation and none
#                        loaded by a flush), alone
#   preview-plant-late-unindexed  the late-set record has no entry for the first slot's switch, so a late set of it is
#                        counted lost (late_lost moves), alone: the control of every "none lost" check
#   preview-plant-save-reads-twice  preview-testfx whose save reads the wanted preset again for its FX, so a change between
#                        the reads writes one preset's index with another's FX (round 8's), alone
#   preview-plant-reload-at-arrival  the page's reload marks itself at its arrival, so a deactivation before its drain
#                        loads it and the drain loads it again (round 8's), alone
#   preview-plant-reload-keeps-restore  the page's reload of the preset a state restore named, drained after it, keeps the
#                        restore's shadow and FX, so nobody loads it (round 8's), alone
# S2 round 10 (the round's review findings on ADR-417 r3):
#   preview-plant-page-load-no-wait  a host state restore that begins while a page preset load's drain is past its check
#                        never waits for it, so the drain's write lands over the restore, alone
#   preview-plant-page-load-tells-host  a drain whose load a restore begun during it writes over still reports it applied,
#                        so the host hears the page's preset the restore replaces, alone
# S2 round 12 (the round's review finding on ADR-417 r4's guard):
#   preview-plant-first-flush-reloads  preview-testfx-default whose flush before the first activation loads the wanted
#                        preset even when the shadow already holds a state restore or an earlier flush (the guard without
#                        !apply_shadow; since ADR-418 r4 retired the guard, this plant's alone), so that load lands over the
#                        restore's rack and over the earlier flush's values
# S2 round 13 (the round's review finding: the guard's first no-load case had no plant):
#   preview-plant-first-flush-empty-loads  preview-testfx-default whose flush before the first activation loads the
#                        default preset even when the flush carries nothing (the guard without (n > 0 || edits_waiting)),
#                        so the activation keeps the shadow and builds no corners. Since ADR-418 r4 retired the guard it
#                        plants the retired mechanism whole: no default at creation, and the pre-ADR-418 inactive load
#                        (values and FX, no corners), which is the only way an empty flush can still leave a mark
# ADR-418 stage A (the human 2026-11-28: "whatever was being worked on is what loads"):
#   preview-plant-reactivation-resets  a deactivation and activation on the preset already built loads it again (the
#                        activation's build keeps the shadow only after a restore or an inactive load, as before ADR-418
#                        H1), so every engine and corner edit resets to the bank's, alone
#   preview-plant-inactive-load-no-morph  a preset load while inactive sets the shadow and the FX alone (S2 round 13's),
#                        keeping the previous corners, texts and demo morph (ADR-418 H2's hole), alone
# ADR-418 stage A review round 2 (the reviewer: a reactivation with the morph off reset the sound's ratios texts):
#   preview-plant-reactivation-resets-texts  a kept build with the morph off gives the audible corner the preset's own
#                        ratios texts (stage A's first build), so a reactivation plays the preset's texts over a sound whose
#                        corner held others, alone
# ADR-418 stage A review round 4 (pluginval: the wrapped VST3's values "not restored on setStateInformation"):
#   preview-plant-restore-no-rescan  a host state restore asks the host to rescan its values only later, from
#                        on_main_thread (before this round), so a wrapper's cached values stay the ones the host set, alone
# ADR-418 stage A review round 13 (r3 for every window and page edit; r2, the save holds what was sent). The AU and VST3
# order checks plant the same two defines into their control tree's copy of preview-impl, so all three formats fail:
#   preview-plant-edit-beats-restore  the drain applies a window or page edit whatever restore it arrived before (only a
#                        page preset load stamped, as before this round), alone
#   preview-plant-save-no-drain  an inactive save leaves the window's and the page's queued edits unapplied (before this
#                        round), alone
# ADR-418 stage A review round 14 (r3: an edit after a preset change lands on that preset; the page sees what a restore kept):
#   preview-plant-edits-before-swap  an active drain applies the edits queued after a preset change to the engine the
#                        change's swap replaces, so its build loses them (before this round), alone
#   preview-plant-restore-no-resync  a restore that drops a page edit sends the page nothing again, so it keeps showing
#                        the dropped edit (before this round), alone
# ADR-418 stage A review round 15 (load_on_its_way's reload half had no test that failed without it):
#   preview-plant-reload-passes-drain  the drain stops only at a preset change on its way, not at a page reload of the
#                        preset playing, so edits after the reload land on the engine its build replaces, alone
# glide_probe.cpp's (2026-12-29), for a note the engine refuses, which the product's engine never does:
#   preview-plant-capped  the retired Voices limit of 4 put back, alone: no fault, only what makes the engine refuse notes
#   preview-plant-refused-rings  the same limit, and a refused note never told to the glide, which then hears it ring for good
foreach(plant preview-plant preview-plant-map preview-plant-morph preview-plant-norack preview-plant-rack-idle
              preview-plant-silent-refusal preview-plant-droptest preview-plant-rack-noftz preview-plant-rack-novalues
              preview-plant-preset-keeps-fx preview-plant-stale-fx preview-plant-shadow-wins preview-plant-inactive-no-rescan
              preview-plant-load-drops-device preview-testfx preview-plant-bank-fx-dropped preview-plant-deactivate-drops-fx
              preview-plant-inactive-flush-keeps preview-plant-save-reads-rack preview-plant-late-set-dropped preview-plant-late-set-any
              preview-plant-replay-outside preview-plant-resend-counts preview-plant-reload-no-count preview-plant-save-ignores-due
              preview-plant-deactivate-leaves-due preview-plant-page-loads-twice preview-plant-first-activation-loads
              preview-plant-forget-own-count preview-plant-page-load-beats-restore preview-testfx-default
              preview-plant-first-flush-unloaded preview-plant-late-unindexed preview-plant-save-reads-twice
              preview-plant-reload-at-arrival preview-plant-reload-keeps-restore preview-plant-page-load-no-wait
              preview-plant-page-load-tells-host preview-plant-first-flush-reloads
              preview-plant-first-flush-empty-loads preview-plant-reactivation-resets preview-plant-inactive-load-no-morph
              preview-plant-reactivation-resets-texts preview-plant-restore-no-rescan preview-plant-edit-beats-restore
              preview-plant-save-no-drain preview-plant-edits-before-swap preview-plant-restore-no-resync
              preview-plant-reload-passes-drain preview-plant-bank-velocity preview-plant-bank-routes
              preview-plant-bank-glide preview-plant-drop-unknown-fx preview-plant-drop-tables preview-plant-reset-leaves-morph preview-plant-capped preview-plant-refused-rings
              preview-plant-mod-block preview-plant-fx-block preview-plant-fx-stays preview-plant-fx-host-early preview-plant-start-glides preview-plant-idle-early preview-plant-one-clock)
  add_library(${plant} MODULE preview_plugin.cpp ${MOD_SRC} glide_voice.cpp sound_document.cpp sound_rows.cpp preset_library.cpp preset_session.cpp bridge_core.cpp morph_core.cpp preview_gui.mm preview_entry.cpp)
  add_dependencies(${plant} bank_embedded)
  target_compile_definitions(${plant} PRIVATE "HORDE_PREVIEW_BUILD_LABEL=\"${HORDE_PREVIEW_BUILD_LABEL}\"")
  target_include_directories(${plant} PRIVATE ${CMAKE_BINARY_DIR}/generated ${CMAKE_CURRENT_SOURCE_DIR} ${HORDE_REPO_ROOT}/tools ${HORDE_REPO_ROOT}/shared ${HORDE_REPO_ROOT}/src ${PREVIEW_CHOC_DIR})
  target_link_libraries(${plant} PRIVATE clap horde_engine2 "-framework AppKit")
  if(plant STREQUAL "preview-plant-norack")
    target_link_libraries(${plant} PRIVATE preview_rack_none)
  elseif(plant STREQUAL "preview-plant-rack-novalues")
    target_link_libraries(${plant} PRIVATE preview_rack_modules_novalues)
  elseif(plant STREQUAL "preview-plant-load-drops-device")
    target_link_libraries(${plant} PRIVATE preview_rack_modules_dropsdevice)
  else()
    target_link_libraries(${plant} PRIVATE preview_rack_modules)
  endif()
  set_target_properties(${plant} PROPERTIES PREFIX "" SUFFIX ".clap")
endforeach()
target_compile_definitions(preview-plant PRIVATE HORDE_PREVIEW_PLANT_NO_ROUTES HORDE_PREVIEW_PLANT_VOICE_CAP
                           HORDE_PREVIEW_PLANT_DROP_BEND HORDE_PREVIEW_PLANT_FROZEN_TAP HORDE_PREVIEW_PLANT_STATE_NO_MORPH
                           HORDE_PREVIEW_PLANT_DROP_LEVEL HORDE_PREVIEW_PLANT_NO_OVERRUN_LINES HORDE_PREVIEW_PLANT_DEMO_ONE_CORNER)
target_compile_definitions(preview-plant-map PRIVATE HORDE_PREVIEW_PLANT_KEYMAP_SHIFT HORDE_PREVIEW_PLANT_SILENT_TAP
                           HORDE_PREVIEW_PLANT_DEMO_KEEPS_CORNERS)
target_compile_definitions(preview-plant-morph PRIVATE HORDE_PREVIEW_PLANT_DROP_POSITION)
target_compile_definitions(preview-plant-rack-idle PRIVATE HORDE_PREVIEW_PLANT_RACK_IDLE_CUT)
target_compile_definitions(preview-plant-silent-refusal PRIVATE HORDE_PREVIEW_PLANT_SILENT_REFUSAL)
target_compile_definitions(preview-plant-droptest PRIVATE HORDE_PREVIEW_PLANT_DROP_TEST_SETS)
target_compile_definitions(preview-plant-rack-noftz PRIVATE HORDE_PREVIEW_PLANT_RACK_NO_FTZ)
target_compile_definitions(preview-plant-preset-keeps-fx PRIVATE HORDE_PREVIEW_PLANT_PRESET_KEEPS_FX)
target_compile_definitions(preview-plant-stale-fx PRIVATE HORDE_PREVIEW_PLANT_STALE_FX)
target_compile_definitions(preview-plant-shadow-wins PRIVATE HORDE_PREVIEW_PLANT_SHADOW_WINS)
target_compile_definitions(preview-plant-inactive-no-rescan PRIVATE HORDE_PREVIEW_PLANT_INACTIVE_NO_RESCAN)
target_compile_definitions(preview-plant-deactivate-drops-fx PRIVATE HORDE_PREVIEW_PLANT_DEACTIVATE_DROPS_FX)
target_compile_definitions(preview-plant-inactive-flush-keeps PRIVATE HORDE_PREVIEW_PLANT_INACTIVE_FLUSH_KEEPS)
target_compile_definitions(preview-plant-save-reads-rack PRIVATE HORDE_PREVIEW_PLANT_SAVE_READS_RACK)
target_compile_definitions(preview-plant-late-set-dropped PRIVATE HORDE_PREVIEW_PLANT_LATE_SET_DROPPED)
target_compile_definitions(preview-plant-late-set-any PRIVATE HORDE_PREVIEW_PLANT_LATE_SET_ANY)
target_compile_definitions(preview-plant-replay-outside PRIVATE HORDE_PREVIEW_PLANT_REPLAY_OUTSIDE)
target_compile_definitions(preview-plant-resend-counts PRIVATE HORDE_PREVIEW_PLANT_RESEND_COUNTS)
target_compile_definitions(preview-plant-reload-no-count PRIVATE HORDE_PREVIEW_PLANT_RELOAD_NO_COUNT)
target_compile_definitions(preview-plant-save-ignores-due PRIVATE HORDE_PREVIEW_PLANT_SAVE_IGNORES_DUE)
target_compile_definitions(preview-plant-deactivate-leaves-due PRIVATE HORDE_PREVIEW_PLANT_DEACTIVATE_LEAVES_DUE)
target_compile_definitions(preview-plant-page-loads-twice PRIVATE HORDE_PREVIEW_PLANT_PAGE_LOADS_TWICE)
target_compile_definitions(preview-plant-first-activation-loads PRIVATE HORDE_PREVIEW_PLANT_FIRST_ACTIVATION_LOADS)
target_compile_definitions(preview-plant-forget-own-count PRIVATE HORDE_PREVIEW_PLANT_FORGET_OWN_COUNT)
target_compile_definitions(preview-testfx PRIVATE HORDE_PREVIEW_TEST_BANK_FX)
target_compile_definitions(preview-plant-bank-fx-dropped PRIVATE HORDE_PREVIEW_TEST_BANK_FX HORDE_PREVIEW_PLANT_BANK_FX_DROPPED)
target_compile_definitions(preview-plant-page-load-beats-restore PRIVATE HORDE_PREVIEW_PLANT_PAGE_LOAD_BEATS_RESTORE)
target_compile_definitions(preview-testfx-default PRIVATE HORDE_PREVIEW_TEST_BANK_FX HORDE_PREVIEW_TEST_DEFAULT_FX)
target_compile_definitions(preview-plant-first-flush-unloaded PRIVATE HORDE_PREVIEW_TEST_BANK_FX HORDE_PREVIEW_TEST_DEFAULT_FX
                           HORDE_PREVIEW_PLANT_FIRST_FLUSH_UNLOADED)
target_compile_definitions(preview-plant-late-unindexed PRIVATE HORDE_PREVIEW_PLANT_LATE_UNINDEXED)
target_compile_definitions(preview-plant-save-reads-twice PRIVATE HORDE_PREVIEW_TEST_BANK_FX HORDE_PREVIEW_PLANT_SAVE_READS_TWICE)
target_compile_definitions(preview-plant-reload-at-arrival PRIVATE HORDE_PREVIEW_PLANT_RELOAD_AT_ARRIVAL)
target_compile_definitions(preview-plant-reload-keeps-restore PRIVATE HORDE_PREVIEW_PLANT_RELOAD_KEEPS_RESTORE)
target_compile_definitions(preview-plant-page-load-no-wait PRIVATE HORDE_PREVIEW_PLANT_PAGE_LOAD_NO_WAIT)
target_compile_definitions(preview-plant-page-load-tells-host PRIVATE HORDE_PREVIEW_PLANT_PAGE_LOAD_TELLS_HOST)
target_compile_definitions(preview-plant-first-flush-reloads PRIVATE HORDE_PREVIEW_TEST_BANK_FX HORDE_PREVIEW_TEST_DEFAULT_FX
                           HORDE_PREVIEW_PLANT_FIRST_FLUSH_RELOADS)
target_compile_definitions(preview-plant-first-flush-empty-loads PRIVATE HORDE_PREVIEW_TEST_BANK_FX HORDE_PREVIEW_TEST_DEFAULT_FX
                           HORDE_PREVIEW_PLANT_FIRST_FLUSH_EMPTY_LOADS)
target_compile_definitions(preview-plant-reactivation-resets PRIVATE HORDE_PREVIEW_PLANT_REACTIVATION_RESETS)
target_compile_definitions(preview-plant-inactive-load-no-morph PRIVATE HORDE_PREVIEW_PLANT_INACTIVE_LOAD_NO_MORPH)
target_compile_definitions(preview-plant-reactivation-resets-texts PRIVATE HORDE_PREVIEW_PLANT_REACTIVATION_RESETS_TEXTS)
target_compile_definitions(preview-plant-restore-no-rescan PRIVATE HORDE_PREVIEW_PLANT_RESTORE_NO_RESCAN)
target_compile_definitions(preview-plant-edit-beats-restore PRIVATE HORDE_PREVIEW_PLANT_EDIT_BEATS_RESTORE)
target_compile_definitions(preview-plant-save-no-drain PRIVATE HORDE_PREVIEW_PLANT_SAVE_NO_DRAIN)
target_compile_definitions(preview-plant-edits-before-swap PRIVATE HORDE_PREVIEW_PLANT_EDITS_BEFORE_SWAP)
target_compile_definitions(preview-plant-restore-no-resync PRIVATE HORDE_PREVIEW_PLANT_RESTORE_NO_RESYNC)
target_compile_definitions(preview-plant-reload-passes-drain PRIVATE HORDE_PREVIEW_PLANT_RELOAD_PASSES_DRAIN)
# sound_probe.cpp's: part of a restored sound taken from the bank entry it runs over, and a save that forgets an effect
# this build lacks; a pad that never blends its corners' tables, a host's reset that leaves the morph behind, a start that
# glides from the first corner to the pad, an engine skipped before the morph rests, and the
# morph's events placed on the engine's clock when a reset has set the two apart.
target_compile_definitions(preview-plant-bank-velocity PRIVATE HORDE_PREVIEW_PLANT_BANK_VELOCITY)
target_compile_definitions(preview-plant-bank-routes PRIVATE HORDE_PREVIEW_PLANT_BANK_ROUTES)
target_compile_definitions(preview-plant-bank-glide PRIVATE HORDE_PREVIEW_PLANT_BANK_GLIDE)
target_compile_definitions(preview-plant-drop-unknown-fx PRIVATE HORDE_PREVIEW_PLANT_DROP_UNKNOWN_FX)
target_compile_definitions(preview-plant-drop-tables PRIVATE HORDE_PREVIEW_PLANT_DROP_TABLES)
target_compile_definitions(preview-plant-reset-leaves-morph PRIVATE HORDE_PREVIEW_PLANT_RESET_LEAVES_MORPH)
target_compile_definitions(preview-plant-start-glides PRIVATE HORDE_PREVIEW_PLANT_START_GLIDES)
target_compile_definitions(preview-plant-idle-early PRIVATE HORDE_PREVIEW_PLANT_IDLE_EARLY)
target_compile_definitions(preview-plant-one-clock PRIVATE HORDE_PREVIEW_PLANT_ONE_CLOCK)
target_compile_definitions(preview-plant-mod-block PRIVATE HORDE_PREVIEW_PLANT_MOD_BLOCK)   # mod_probe.cpp's
target_compile_definitions(preview-plant-fx-block PRIVATE HORDE_PREVIEW_PLANT_FX_BLOCK)
target_compile_definitions(preview-plant-fx-stays PRIVATE HORDE_PREVIEW_PLANT_FX_STAYS)
target_compile_definitions(preview-plant-fx-host-early PRIVATE HORDE_PREVIEW_PLANT_FX_HOST_EARLY)
target_compile_definitions(preview-plant-capped PRIVATE HORDE_PREVIEW_PLANT_VOICE_CAP)
target_compile_definitions(preview-plant-refused-rings PRIVATE HORDE_PREVIEW_PLANT_VOICE_CAP HORDE_PREVIEW_PLANT_REFUSED_RINGS)
# B714, acceptance (1): the TEST CONFIGURATION. The same preview_plugin.cpp and bridge_core.cpp, with the registry of
# every modules.json entry (its test-only ones too: a module added by data alone) and the test module's own ledger block
# beside the plug-in's. Never installed, never the plug-in. preview-plant-module-branch is the same build with one
# `if (module == ...)` planted in state_save; the module it names is the first test-only entry's, read here from
# modules.json, never written in the source. smoke runs the generated rack checks on both: the first passes, the
# second must fail.
file(GLOB PREVIEW_TEST_LEDGER_FILES ${HORDE_REPO_ROOT}/tools/rack/test/host_ids*.json)   # a test module's own id block
set(PREVIEW_TEST_LEDGERS ${PREVIEW_LEDGERS} ${PREVIEW_TEST_LEDGER_FILES})
set(PREVIEW_ALL_MODULES "")
set(PREVIEW_BRANCH_MODULE "")
string(JSON preview_n LENGTH "${HORDE_RACK_MODULES_JSON}" modules)
math(EXPR preview_last "${preview_n} - 1")
foreach(i RANGE ${preview_last})
  string(JSON k GET "${HORDE_RACK_MODULES_JSON}" modules ${i} key)
  string(JSON only GET "${HORDE_RACK_MODULES_JSON}" modules ${i} test_only)
  horde_rack_wanted(wanted ${i})   # an optional module whose tree was not named is absent here too
  if(wanted)
    list(APPEND PREVIEW_ALL_MODULES ${k})
  endif()
  if(only AND PREVIEW_BRANCH_MODULE STREQUAL "")
    string(JSON PREVIEW_BRANCH_MODULE GET "${HORDE_RACK_MODULES_JSON}" modules ${i} module)
  endif()
endforeach()
horde_rack_registry(preview_rack_testmods RACK preview_rack MODULES ${PREVIEW_ALL_MODULES} LEDGERS ${PREVIEW_TEST_LEDGERS})
foreach(plant preview-testmods preview-plant-module-branch)
  add_library(${plant} MODULE preview_plugin.cpp ${MOD_SRC} glide_voice.cpp sound_document.cpp sound_rows.cpp preset_library.cpp preset_session.cpp bridge_core.cpp morph_core.cpp preview_gui.mm preview_entry.cpp)
  add_dependencies(${plant} bank_embedded)
  target_compile_definitions(${plant} PRIVATE "HORDE_PREVIEW_BUILD_LABEL=\"${HORDE_PREVIEW_BUILD_LABEL}, test configuration\"")
  target_include_directories(${plant} PRIVATE ${CMAKE_BINARY_DIR}/generated ${CMAKE_CURRENT_SOURCE_DIR} ${HORDE_REPO_ROOT}/tools ${HORDE_REPO_ROOT}/shared ${HORDE_REPO_ROOT}/src ${PREVIEW_CHOC_DIR})
  target_link_libraries(${plant} PRIVATE clap horde_engine2 preview_rack_testmods "-framework AppKit")
  set_target_properties(${plant} PROPERTIES PREFIX "" SUFFIX ".clap")
endforeach()
target_compile_definitions(preview-plant-module-branch PRIVATE "HORDE_PREVIEW_PLANT_MODULE_BRANCH=\"${PREVIEW_BRANCH_MODULE}\"")

add_executable(preview-smoke smoke.cpp morph_core.cpp glide_voice.cpp)
add_dependencies(preview-smoke bank_embedded)
# choc for its JSON reader alone (B711): the hello reply's test-row descriptors are read as JSON, not by string search.
target_include_directories(preview-smoke PRIVATE ${CMAKE_BINARY_DIR}/generated ${CMAKE_CURRENT_SOURCE_DIR} ${HORDE_REPO_ROOT}/tools ${HORDE_REPO_ROOT}/shared ${HORDE_REPO_ROOT}/src ${PREVIEW_CHOC_DIR})
target_link_libraries(preview-smoke PRIVATE clap horde_engine2_bank)

# What tools/short_check.py drives (ADR-439): only the plug-in's own interface, so it links nothing of the engine.
add_executable(preview-short-probe short_probe.cpp)
target_include_directories(preview-short-probe PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(preview-short-probe PRIVATE clap)
# The test patches' own measurements (test_bank.json), run by hand on a wavetable build.
add_executable(preview-test-patch-probe EXCLUDE_FROM_ALL test_patch_probe.cpp)
target_include_directories(preview-test-patch-probe PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(preview-test-patch-probe PRIVATE clap)

# The glide through the built plug-in (glide_probe.cpp), run by hand with preview-plant-capped and preview-plant-refused-rings
# after a change to it or to the shell's note path.
add_executable(preview-glide-probe EXCLUDE_FROM_ALL glide_probe.cpp)
target_include_directories(preview-glide-probe PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(preview-glide-probe PRIVATE clap)

# The saved sound through the built plug-in (sound_probe.cpp), run by hand with its must-fail builds after a change to a save,
# a load or a build of the engine.
add_executable(preview-sound-probe EXCLUDE_FROM_ALL sound_probe.cpp sound_document.cpp)
target_include_directories(preview-sound-probe PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(preview-sound-probe PRIVATE clap)

# The user's presets and the undo history through the built plug-in (preset_probe.cpp), run by hand after a change to them.
add_executable(preview-preset-probe EXCLUDE_FROM_ALL preset_probe.cpp sound_document.cpp)
target_include_directories(preview-preset-probe PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(preview-preset-probe PRIVATE clap)

# A slot that keeps its module's own patch, with and without that module (patch_probe.cpp), run by hand.
add_executable(preview-patch-probe EXCLUDE_FROM_ALL patch_probe.cpp sound_document.cpp)
target_include_directories(preview-patch-probe PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(preview-patch-probe PRIVATE clap)

# The modulation through the built plug-in (mod_probe.cpp), run by hand with preview-plant-bank-routes, -mod-block,
# -fx-block, -fx-stays and -fx-host-early after a change to its wiring, its save or the mapping core.
add_executable(preview-mod-probe EXCLUDE_FROM_ALL mod_probe.cpp sound_document.cpp)
target_include_directories(preview-mod-probe PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(preview-mod-probe PRIVATE clap)

# The AU as a host makes it, and the plug-in destroyed under its open window; build.sh --play runs both.
add_executable(preview-host-probe EXCLUDE_FROM_ALL host_probe.mm)
target_link_libraries(preview-host-probe PRIVATE clap "-framework AppKit" "-framework AudioToolbox")

# Opens the real window and moves its real controls: nothing else can read a window before the human opens it.
add_executable(preview-gui-shot gui_shot.mm)
target_include_directories(preview-gui-shot PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(preview-gui-shot PRIVATE clap "-framework AppKit" "-framework WebKit")
add_executable(preview-table-window EXCLUDE_FROM_ALL table_window.mm)   # the page's table controls, run by hand
target_include_directories(preview-table-window PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(preview-table-window PRIVATE clap "-framework AppKit" "-framework WebKit")

# The bridge's pure half, headless (section 7's rows). It links the engine only for its manifest, and the rack's registry
# for its slot table (the rack's keys on the page, the chunk's fx section and its migration).
add_executable(preview-bridge-test bridge_test.cpp bridge_core.cpp morph_core.cpp)
target_include_directories(preview-bridge-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${HORDE_REPO_ROOT}/shared ${PREVIEW_CHOC_DIR})
target_link_libraries(preview-bridge-test PRIVATE horde_engine2 preview_rack_modules)
target_compile_definitions(preview-bridge-test PRIVATE "HORDE_PREVIEW_FIXTURES=\"${CMAKE_CURRENT_SOURCE_DIR}/fixtures\"")

# The recorded frames GUI 3's ReplayTransport plays (section 7): a fixed chord through the built plug-in's bridge.
add_executable(preview-frames-dump frames_dump.cpp)
add_dependencies(preview-frames-dump bank_embedded)
target_include_directories(preview-frames-dump PRIVATE ${CMAKE_BINARY_DIR}/generated ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(preview-frames-dump PRIVATE clap horde_engine2_bank)

# B642's drop-out probe: holds a chord while the pad moves over four corners, times every block and looks for gaps.
# preview-morph-wholespan is its measurement build: the morph's events ride in the host's whole span (not cut at every
# control interval), so the probe's --pair can time the two side by side and hold their outputs bit for bit (DT-2).
add_executable(preview-morph-probe morph_probe.cpp)
add_library(preview-morph-wholespan MODULE preview_plugin.cpp ${MOD_SRC} glide_voice.cpp sound_document.cpp sound_rows.cpp preset_library.cpp preset_session.cpp bridge_core.cpp morph_core.cpp preview_gui.mm preview_entry.cpp)
add_dependencies(preview-morph-wholespan bank_embedded)
target_compile_definitions(preview-morph-wholespan PRIVATE "HORDE_PREVIEW_BUILD_LABEL=\"${HORDE_PREVIEW_BUILD_LABEL}\"" HORDE_PREVIEW_PROBE_WHOLE_SPANS)
target_include_directories(preview-morph-wholespan PRIVATE ${CMAKE_BINARY_DIR}/generated ${CMAKE_CURRENT_SOURCE_DIR} ${HORDE_REPO_ROOT}/tools ${HORDE_REPO_ROOT}/shared ${HORDE_REPO_ROOT}/src ${PREVIEW_CHOC_DIR})
target_link_libraries(preview-morph-wholespan PRIVATE clap horde_engine2 preview_rack_modules "-framework AppKit")
set_target_properties(preview-morph-wholespan PROPERTIES PREFIX "" SUFFIX ".clap")
target_include_directories(preview-morph-probe PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(preview-morph-probe PRIVATE clap horde_engine2)
# B642's minimal reproduction of the silent class: Quantum's per-switch picks leave no source on (the resolver alone).
add_executable(preview-morph-hole morph_hole.cpp)
target_link_libraries(preview-morph-hole PRIVATE horde_engine2)

# B645's measurement of the demo bank, built on demand: renders every corner and a pad sweep through the engine and the
# clean room's resolver, writes WAVs and a listening page, and reports level, silence, DC, CPU and how far the corners
# differ. It reads demo_bank.json through the same reader as gen_bank, so it measures what the plug-in embeds.
add_executable(preview-demo-render demo_render.cpp demo_bank.cpp morph_core.cpp)
target_include_directories(preview-demo-render PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${HORDE_REPO_ROOT}/shared ${PREVIEW_CHOC_DIR})
target_link_libraries(preview-demo-render PRIVATE horde_engine2_bank)

# The root build's VST3 host drive (tools/vst3_save_bench.cpp: CFBundle, bundleEntry, the factory, initialize, setState
# with no component handler or, --handler-first, after one, then every value read through the controller), built here on demand, against this tree's own VST3 SDK, so tools/vst3_restore_order_check.py
# can run it on this tree's wrapped VST3 and on its unpatched control in a worktree that has no build-release (B714 S2,
# ADR-418 r7). A --play build also runs it as
# --sound: save, reload and duplicate.
if(APPLE AND TARGET base-sdk-vst3)
  add_executable(vst3_save_bench ${HORDE_REPO_ROOT}/tools/vst3_save_bench.cpp)
  target_link_libraries(vst3_save_bench PRIVATE base-sdk-vst3 clap "-framework CoreFoundation")
  # Stage A review round 13: the window legs reach the preview's bridge extension (bridge_ext.h), headers only; the
  # root build's copy has neither, and prints NO BRIDGE there.
  target_include_directories(vst3_save_bench PRIVATE ${HORDE_REPO_ROOT}/tools/engine-preview)
endif()
# Its two siblings, on demand the same way (B714 S2, ADR-418 stage A review round 8): tools/clap_state_bench.cpp, the
# CLAP-level read of a restore and the save that moves every value (the chunk both restore-order checks set), and
# tools/au_restore_bench.cpp, the host-free AU drive (the built .component's factory, registered for its own process
# only, then SetProperty(ClassInfo) with property listeners) that tools/au_restore_order_check.py runs.
if(APPLE)
  add_executable(clap_state_bench ${HORDE_REPO_ROOT}/tools/clap_state_bench.cpp)
  target_link_libraries(clap_state_bench PRIVATE clap)
  add_executable(au_restore_bench ${HORDE_REPO_ROOT}/tools/au_restore_bench.cpp)
  target_link_libraries(au_restore_bench PRIVATE clap "-framework AudioToolbox" "-framework CoreFoundation")
  # Stage A review round 12: the window legs reach horde's window edit call through the wrapper's own UI connection
  # property (the struct its Cocoa view reads, detail/auv2/auv2_shared.h) and the preview's bridge extension
  # (bridge_ext.h). Headers only; the patches touch none of them, so a tree without the patched copy (an RTSan tree)
  # reads the submodule's.
  if(DEFINED PREVIEW_CLAP_WRAPPER_DIR)
    set(AU_BENCH_WRAPPER ${PREVIEW_CLAP_WRAPPER_DIR}/clap-wrapper)
  else()
    set(AU_BENCH_WRAPPER ${HORDE_LIBS_DIR}/clap-wrapper)
  endif()
  target_include_directories(au_restore_bench PRIVATE ${AU_BENCH_WRAPPER}/src ${AU_BENCH_WRAPPER}/include
                                                      ${HORDE_REPO_ROOT}/tools/engine-preview)
endif()
