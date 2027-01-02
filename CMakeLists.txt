if(CONFIG_SHIELD_ROKIBO_REV2_DONGLE)
  zephyr_library()
  zephyr_library_include_directories(${APPLICATION_SOURCE_DIR}/include)
  zephyr_library_sources(src/dongle_usb_preference.c)
  zephyr_library_sources_ifdef(CONFIG_ROKIBO_HOST_BATTERY_REPORT src/dongle_battery_hid.c)
  zephyr_library_sources_ifdef(CONFIG_SHIELD_ROKIBO_REV2_XIAO_IPS
    src/dongle_ui/ui.c
    src/dongle_ui/key_display.c
    src/dongle_ui/logo.c
    src/dongle_ui/motion.c
    src/dongle_ui/status_page.c
    src/dongle_ui/trackball_page.c
    src/ips/backlight.c
    src/ips/board_sensors.c
    src/ips/display.c
    src/ips/metrics.c
    src/ips/sensor_page.c
    src/ips/split_link.c
    src/ips/widgets.c
  )
endif()

if(CONFIG_SHIELD_ROKIBO_REV2_DONGLE OR CONFIG_SHIELD_ROKIBO_REV2_TRACKBALL_SPLIT)
  target_sources(app PRIVATE src/display_sensor_settings.c)
endif()

if(CONFIG_SHIELD_ROKIBO_REV2_DONGLE AND CONFIG_ZMK_STUDIO)
  target_sources(app PRIVATE src/reset_right_half_check.c)
endif()

if(CONFIG_ZMK_STUDIO_RPC AND CONFIG_SETTINGS_NVS)
  target_sources(app PRIVATE src/reset_release_ids.c)
endif()

target_sources_ifdef(CONFIG_ZMK_RUNTIME_COMBO_STUDIO_RPC app PRIVATE src/runtime_combo_reset.c)

if(CONFIG_DT_HAS_ROKIBO_BEHAVIOR_DISPLAY_ENABLED AND (NOT CONFIG_ZMK_SPLIT OR CONFIG_ZMK_SPLIT_ROLE_CENTRAL))
  zephyr_include_directories(include)
  target_sources(app PRIVATE src/ips/behavior.c)
endif()

if(CONFIG_DT_HAS_ROKIBO_BEHAVIOR_CENTRAL_RESET_ENABLED AND (NOT CONFIG_ZMK_SPLIT OR CONFIG_ZMK_SPLIT_ROLE_CENTRAL))
  target_sources(app PRIVATE src/behavior_central_reset.c)
endif()

if(CONFIG_SHIELD_ROKIBO_REV2_XIAO_IPS)
  include(src/dongle_ui/settings.cmake)
endif()

# The halves run on batteries. The dongle is powered over USB.
if(CONFIG_SHIELD_ROKIBO_REV2_LEFT OR CONFIG_SHIELD_ROKIBO_REV2_RIGHT)
  target_sources(app PRIVATE src/ext_flash_suspend.c)
endif()
