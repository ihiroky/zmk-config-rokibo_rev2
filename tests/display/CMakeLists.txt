target_sources(app PRIVATE display_test.c)
target_include_directories(app PRIVATE ../../src/dongle_ui)
include(../../src/dongle_ui/settings.cmake)
