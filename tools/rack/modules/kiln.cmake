# Kiln's adapter, for its EQ and its drive: Kiln's own core/ built by its own core/CMakeLists.txt (EXCLUDE_FROM_ALL: only
# kiln_core, whose -ffp-contract=off is Kiln's, D-007), and tools/admission/kiln_adapter.cpp, which holds both faces.
# Included by horde_rack_module once per face (see weir.cmake for its variables); both entries share one adapter object.
if(NOT TARGET rack_kiln)
  add_subdirectory(${RACK_MODULE_DIR}/core ${CMAKE_BINARY_DIR}/rack-kiln EXCLUDE_FROM_ALL)
  get_target_property(rack_kiln_opts kiln_core COMPILE_OPTIONS)
  string(FIND "${rack_kiln_opts}" "-ffp-contract=off" rack_kiln_fp)
  if(rack_kiln_fp EQUAL -1)
    message(FATAL_ERROR "kiln_core is not built with Kiln's own -ffp-contract=off (Kiln D-007): the module played would not be the module admitted")
  endif()
  add_library(rack_kiln STATIC ${HORDE_RACK_ROOT}/tools/admission/kiln_adapter.cpp)
  target_link_libraries(rack_kiln PUBLIC kiln_core horde_rack_iface)
  set_target_properties(rack_kiln kiln_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
endif()
add_library(${RACK_ADAPTER_TARGET} INTERFACE)
target_link_libraries(${RACK_ADAPTER_TARGET} INTERFACE rack_kiln)
