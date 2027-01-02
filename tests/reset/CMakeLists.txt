target_sources(app PRIVATE
  reset_test.c
  ../../src/display_sensor_settings.c
  ../../src/reset_right_half_check.c
)
target_include_directories(app PRIVATE ../../src)
zephyr_ld_options(-Wl,--wrap=zmk_split_central_send_relay_event)
