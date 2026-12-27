set(sleep_screen "${CMAKE_CURRENT_LIST_DIR}/sleep-screen.bin")
if(MONICA_FAMILY_DECK)
    set(family_assets "${CMAKE_CURRENT_LIST_DIR}/../../deck/generated/family")
    set(sleep_screen "${family_assets}/sleep-screen.bin")
endif()
file(SIZE "${sleep_screen}" sleep_screen_size)
if(NOT sleep_screen_size EQUAL 15000)
    message(FATAL_ERROR "sleep-screen.bin must be a packed 400 by 300 monochrome frame")
endif()
get_filename_component(sleep_screen_dir "${sleep_screen}" DIRECTORY)
set(packed_sleep_screen "${sleep_screen_dir}/sleep-screen.rle")
foreach(screen IN ITEMS "${packed_sleep_screen}" "${CMAKE_CURRENT_LIST_DIR}/update-screen.rle" "${CMAKE_CURRENT_LIST_DIR}/update-failed-screen.rle")
    if(NOT EXISTS "${screen}")
        message(FATAL_ERROR "Missing ${screen}; regenerate the packed screen assets")
    endif()
endforeach()

idf_component_register(
    SRCS "app_main.cc" "player.cc" "deck.cc" "hop.cc" "speaker.cc" "clock_setup.cc"
         "sha256.cc" "update_manifest.cc" "wireless_update.cc" "packed_frame.cc" "update_http_url.cc" "status_overlay.cc" "published_screen.cc"
    INCLUDE_DIRS "."
    EMBED_FILES "${packed_sleep_screen}" "update-screen.rle" "update-failed-screen.rle"
    PRIV_REQUIRES app_update bootloader_support esp_driver_gpio esp_driver_i2s esp_driver_usb_serial_jtag
                  esp_event esp_hw_support esp_netif lwip esp_partition esp_timer esp_wifi
                  nvs_flash zectrix_board zectrix_epd
)
target_compile_features(${COMPONENT_LIB} PRIVATE cxx_std_17)
if(MONICA_FAMILY_DECK)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE MONICA_FAMILY_DECK)
    target_include_directories(${COMPONENT_LIB} PRIVATE "${family_assets}")
endif()
