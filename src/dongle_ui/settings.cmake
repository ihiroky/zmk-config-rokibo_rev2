# The display settings. Also used by tests/display.
set(rokibo_root ${CMAKE_CURRENT_LIST_DIR}/../..)
target_sources(app PRIVATE ${CMAKE_CURRENT_LIST_DIR}/settings.c)

list(APPEND CMAKE_MODULE_PATH ${ZEPHYR_BASE}/modules/nanopb)
include(nanopb)
set(NANOPB_GENERATE_CPP_APPEND_PATH TRUE)
set(NANOPB_GENERATE_CPP_STANDALONE OFF)

# Adding the generated sources to app directly causes build issues; use a library.
zephyr_library_named(rokibo_display_proto)
nanopb_generate_cpp(proto_srcs proto_hdrs RELPATH ${rokibo_root}
  ${rokibo_root}/proto/rokibo/display/display.proto)
target_include_directories(rokibo_display_proto PUBLIC ${CMAKE_CURRENT_BINARY_DIR})
target_sources(rokibo_display_proto PRIVATE ${proto_srcs} ${proto_hdrs})
target_include_directories(app PUBLIC ${CMAKE_CURRENT_BINARY_DIR}/proto)
add_dependencies(app rokibo_display_proto)
