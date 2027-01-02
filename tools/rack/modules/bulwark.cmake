# Bulwark's adapter, for either face (its limiter, its compressor): Bulwark's header-only core/ as ITS OWN core/CMakeLists.txt
# declares it (EXCLUDE_FROM_ALL: nothing of its own is built), so its arithmetic flag is Bulwark's (-ffp-contract=off,
# its SPEC 9), and tools/admission/bulwark_adapter.cpp. Included by horde_rack_module once per face (see weir.cmake for its
# variables); both entries share one adapter object, built the first time.
if(NOT TARGET rack_bulwark)
  add_subdirectory(${RACK_MODULE_DIR}/core ${CMAKE_BINARY_DIR}/rack-bulwark EXCLUDE_FROM_ALL)
  get_target_property(rack_bulwark_opts bulwarkcore INTERFACE_COMPILE_OPTIONS)
  string(FIND "${rack_bulwark_opts}" "-ffp-contract=off" rack_bulwark_fp)
  if(rack_bulwark_fp EQUAL -1)
    message(FATAL_ERROR "bulwarkcore is not built with Bulwark's own -ffp-contract=off: the module played would not be the module admitted")
  endif()
  add_library(rack_bulwark STATIC ${HORDE_RACK_ROOT}/tools/admission/bulwark_adapter.cpp)
  # BEFORE, and PRIVATE: Bulwark's own copy of foundations/registry.h must win in this file and reach no other.
  get_target_property(rack_bulwark_inc bulwarkcore INTERFACE_INCLUDE_DIRECTORIES)
  target_include_directories(rack_bulwark BEFORE PRIVATE ${rack_bulwark_inc})
  target_compile_options(rack_bulwark PRIVATE ${rack_bulwark_opts})
  target_link_libraries(rack_bulwark PRIVATE horde_rack_iface)
  set_target_properties(rack_bulwark PROPERTIES POSITION_INDEPENDENT_CODE ON)
endif()
add_library(${RACK_ADAPTER_TARGET} INTERFACE)
target_link_libraries(${RACK_ADAPTER_TARGET} INTERFACE rack_bulwark)
