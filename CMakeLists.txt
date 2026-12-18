if(CONFIG_SHIELD_ROKIBO_REV2_RIGHT OR CONFIG_SHIELD_ROKIBO_REV2_DONGLE)
  zephyr_library()
  zephyr_library_include_directories(${APPLICATION_SOURCE_DIR}/include)
  zephyr_library_sources(src/trackball_processor.c)
  zephyr_library_sources_ifdef(CONFIG_SHIELD_ROKIBO_REV2_DONGLE
                               src/dongle_battery_hid.c
                               src/dongle_usb_preference.c)
endif()
