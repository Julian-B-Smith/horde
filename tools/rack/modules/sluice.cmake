# Sluice's adapter, for a build that names its tree (HORDE_SLUICE_DIR; modules.json `optional`: without it horde builds
# and runs with no Sluice slot). Sluice is private, so nothing of it is copied into this repo: its headers are included
# from that tree, and its factory patches and their names go from it into the BUILD folder, as text the adapter and the
# slot's manifest read. Included once by horde_rack_module (see weir.cmake for its variables).
set(sluice_out "${CMAKE_BINARY_DIR}/rack-sluice")
set(sluice_presets "${RACK_MODULE_DIR}/plugin/presets")
file(READ "${sluice_presets}/factory-patches.json" sluice_patches)
file(READ "${sluice_presets}/ORDER" sluice_order)
file(WRITE "${sluice_out}/sluice_factory.inc.tmp"
     "static const char* const kSluicePatches = R\"SLUICEJSON(${sluice_patches})SLUICEJSON\";\nstatic const char* const kSluiceOrder = R\"SLUICEORDER(${sluice_order})SLUICEORDER\";\n")
configure_file("${sluice_out}/sluice_factory.inc.tmp" "${sluice_out}/sluice_factory.inc" COPYONLY)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${sluice_presets}/factory-patches.json" "${sluice_presets}/ORDER"
             "${HORDE_RACK_ROOT}/tools/rack/manifests/sluice.json")

# The manifest, with the patch key's options: the lines of ORDER that are neither blank nor a comment.
file(READ "${HORDE_RACK_ROOT}/tools/rack/manifests/sluice.json" sluice_manifest)
file(STRINGS "${sluice_presets}/ORDER" sluice_lines REGEX "^[^#]")
set(sluice_names "")
set(sluice_n 0)
foreach(line IN LISTS sluice_lines)
  string(REPLACE "\\" "\\\\" line "${line}")
  string(REPLACE "\"" "\\\"" line "${line}")
  string(APPEND sluice_names "${sluice_names_comma}\"${line}\"")
  set(sluice_names_comma ", ")
  math(EXPR sluice_n "${sluice_n} + 1")
endforeach()
string(JSON sluice_params LENGTH "${sluice_manifest}" params)
math(EXPR sluice_last "${sluice_params} - 1")
math(EXPR sluice_top "${sluice_n} - 1")
foreach(i RANGE ${sluice_last})
  string(JSON address GET "${sluice_manifest}" params ${i} address)
  if(address STREQUAL "sluice.patch")
    string(JSON sluice_manifest SET "${sluice_manifest}" params ${i} values "[${sluice_names}]")
    string(JSON sluice_manifest SET "${sluice_manifest}" params ${i} steps ${sluice_n})
    string(JSON sluice_manifest SET "${sluice_manifest}" params ${i} max ${sluice_top})
  endif()
endforeach()
file(WRITE "${sluice_out}/manifest.json" "${sluice_manifest}")
set_property(GLOBAL PROPERTY RACK_MANIFEST_${RACK_MODULE_KEY} "${sluice_out}/manifest.json")

add_library(${RACK_ADAPTER_TARGET} STATIC ${HORDE_RACK_ROOT}/tools/rack/modules/sluice_adapter.cpp)
# SYSTEM: its warnings are Sluice's own to judge. -ffp-contract=off is the flag Sluice's parity is measured with.
target_include_directories(${RACK_ADAPTER_TARGET} SYSTEM PRIVATE "${RACK_MODULE_DIR}/netcore/include" "${RACK_MODULE_DIR}/plugin/src")
target_include_directories(${RACK_ADAPTER_TARGET} PRIVATE "${sluice_out}")
target_compile_options(${RACK_ADAPTER_TARGET} PRIVATE -ffp-contract=off)
target_link_libraries(${RACK_ADAPTER_TARGET} PUBLIC horde_rack_iface)
set_target_properties(${RACK_ADAPTER_TARGET} PROPERTIES POSITION_INDEPENDENT_CODE ON)
