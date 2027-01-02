# Echo's adapter: Echo's header-only core/ as its own core/CMakeLists.txt declares it (EXCLUDE_FROM_ALL: none of its programs
# are built; its arithmetic pragma is scoped inside its header, so no flag is carried), and tools/admission/echo_adapter.cpp.
# Included once by horde_rack_module (see weir.cmake for its variables).
add_subdirectory(${RACK_MODULE_DIR}/core ${CMAKE_BINARY_DIR}/rack-echo EXCLUDE_FROM_ALL)
add_library(${RACK_ADAPTER_TARGET} STATIC ${HORDE_RACK_ROOT}/tools/admission/echo_adapter.cpp)
target_link_libraries(${RACK_ADAPTER_TARGET} PUBLIC echocore horde_rack_iface)
set_target_properties(${RACK_ADAPTER_TARGET} PROPERTIES POSITION_INDEPENDENT_CODE ON)
