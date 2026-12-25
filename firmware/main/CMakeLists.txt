file(SIZE "${CMAKE_CURRENT_LIST_DIR}/sleep-screen.bin" sleep_screen_size)
if(NOT sleep_screen_size EQUAL 15000)
    message(FATAL_ERROR "sleep-screen.bin must be a packed 400 by 300 monochrome frame")
endif()

idf_component_register(
    SRCS "app_main.cc" "player.cc" "deck.cc" "hop.cc" "speaker.cc" "clock_setup.cc"
    INCLUDE_DIRS "."
    EMBED_FILES "sleep-screen.bin"
    PRIV_REQUIRES esp_driver_gpio esp_driver_i2s esp_driver_usb_serial_jtag
                  esp_hw_support esp_partition esp_timer zectrix_board zectrix_epd
)
target_compile_features(${COMPONENT_LIB} PRIVATE cxx_std_17)
