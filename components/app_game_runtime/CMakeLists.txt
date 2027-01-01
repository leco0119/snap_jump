idf_component_register(SRCS "app_game_runtime.c" "view.c"
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "private"
    REQUIRES examples_common
    PRIV_REQUIRES app_game raylib-lite-engine esp_wifi esp_event esp_netif esp_timer esp_hw_support)
target_compile_definitions(${COMPONENT_LIB} PRIVATE RAYLIB_LITE_GAME_NATIVE=1)

# Reconfigure on both creation and removal of the local pairing file.
# Public builds must not link a peer address or a shared radio key.
file(GLOB pair_config CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/../../radio_pair.local.h")
if(NOT pair_config)
    target_sources(${COMPONENT_LIB} PRIVATE "radio_off.c")
    message(STATUS "Snap & Jump: single board (public)")
    return()
endif()
message(STATUS "Snap & Jump: local wireless pair (private image)")
target_sources(${COMPONENT_LIB} PRIVATE "radio.c")

# Both devices install the same image. Keep the pair's ESP-NOW key out of
# source control and command lines, including across incremental rebuilds.
set(pair_header "${CMAKE_CURRENT_BINARY_DIR}/sj_radio_key.h")
if(NOT EXISTS "${pair_header}")
    execute_process(COMMAND "${PYTHON}" -c
        "import secrets; print(','.join(map(str, secrets.token_bytes(16))))"
        OUTPUT_VARIABLE pair_bytes OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE rc)
    if(NOT rc EQUAL 0 OR NOT pair_bytes)
        message(FATAL_ERROR "Cannot create ESP-NOW link key")
    endif()
    file(WRITE "${pair_header}" "static const uint8_t SJ_RADIO_LMK[16] = {${pair_bytes}};\n")
endif()
target_include_directories(${COMPONENT_LIB} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
