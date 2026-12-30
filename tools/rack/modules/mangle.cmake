# Mangle's adapter: Mangle's own core/ built by its own core/CMakeLists.txt (EXCLUDE_FROM_ALL: only mangle_core, whose
# -ffp-contract=off is Mangle's), and tools/admission/mangle_adapter.cpp, the one the admission harness runs. Included once
# by horde_rack_module (see weir.cmake for its variables).
add_subdirectory(${RACK_MODULE_DIR}/core ${CMAKE_BINARY_DIR}/rack-mangle EXCLUDE_FROM_ALL)
get_target_property(rack_mangle_opts mangle_core COMPILE_OPTIONS)
string(FIND "${rack_mangle_opts}" "-ffp-contract=off" rack_mangle_fp)
if(rack_mangle_fp EQUAL -1)
  message(FATAL_ERROR "mangle_core is not built with Mangle's own -ffp-contract=off: the module played would not be the module admitted")
endif()
add_library(${RACK_ADAPTER_TARGET} STATIC ${HORDE_RACK_ROOT}/tools/admission/mangle_adapter.cpp)
target_link_libraries(${RACK_ADAPTER_TARGET} PUBLIC mangle_core horde_rack_iface)
set_target_properties(${RACK_ADAPTER_TARGET} mangle_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
