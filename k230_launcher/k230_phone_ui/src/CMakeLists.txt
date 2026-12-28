cmake_minimum_required(VERSION 3.10)
project(k230_phone_ui C CXX)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(K230_PHONE_UI_VERSION "unknown")
set(K230_PHONE_UI_GIT_DESCRIBE "unknown")
set(K230_PHONE_UI_GIT_COMMIT "unknown")
set(K230_PHONE_UI_SOURCE_STATE "unknown")
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/ui_build_info_override.cmake")
    include("${CMAKE_CURRENT_SOURCE_DIR}/ui_build_info_override.cmake")
else()
    execute_process(
        COMMAND git describe --tags --abbrev=0
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        OUTPUT_VARIABLE K230_PHONE_UI_VERSION
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET
    )
    execute_process(
        COMMAND git describe --tags --always --dirty
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        OUTPUT_VARIABLE K230_PHONE_UI_GIT_DESCRIBE
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET
    )
    execute_process(
        COMMAND git rev-parse --short=12 HEAD
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        OUTPUT_VARIABLE K230_PHONE_UI_GIT_COMMIT
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET
    )
    execute_process(
        COMMAND git diff --quiet
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        RESULT_VARIABLE K230_PHONE_UI_GIT_DIRTY
        ERROR_QUIET
    )
    if(K230_PHONE_UI_GIT_DIRTY EQUAL 0)
        set(K230_PHONE_UI_SOURCE_STATE "clean")
    else()
        set(K230_PHONE_UI_SOURCE_STATE "dirty")
    endif()
endif()
foreach(build_info_var
        K230_PHONE_UI_VERSION
        K230_PHONE_UI_GIT_DESCRIBE
        K230_PHONE_UI_GIT_COMMIT
        K230_PHONE_UI_SOURCE_STATE)
    if(NOT DEFINED ${build_info_var} OR "${${build_info_var}}" STREQUAL "")
        set(${build_info_var} "unknown")
    endif()
endforeach()
string(TIMESTAMP K230_PHONE_UI_BUILD_TIME "%Y-%m-%d %H:%M:%S UTC" UTC)
configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/ui_build_info.h.in"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/ui_build_info.h"
    @ONLY
)
message(STATUS "k230_phone_ui version: ${K230_PHONE_UI_VERSION} (${K230_PHONE_UI_GIT_DESCRIBE})")

option(K230_ENABLE_DEV_APPS "Install unreleased engineering apps such as WiFi iperf, LoRa FLRC, and Halow" OFF)
option(K230_INSTALL_DEBUG_PROBES "Install low-level display/debug probe utilities" OFF)
option(K230_BUILD_XDFU_HOST_TEST "Build the nRF9151 XDFU simulation test" OFF)
option(K230_BUILD_DUAL_CHANNEL_HOST_TEST
       "Build the dual-channel updater host contract fixture" OFF)

set(RADIOLIB_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/RadioLib/src)
set(NOFRENDO_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/nofrendo/src)
set(SAMEBOY_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/sameboy)
set(LIBTMT_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/libtmt)
set(QRCODEGEN_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/qrcodegen)
set(QUIRC_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/quirc)
set(FACE_DETECT_SRC_DIR "")
set(FACE_DETECT_SRC_CANDIDATES
    ${CMAKE_CURRENT_SOURCE_DIR}/../face_detect/src
    ${CMAKE_CURRENT_SOURCE_DIR}/../../face_detect/src
)
foreach(face_detect_candidate ${FACE_DETECT_SRC_CANDIDATES})
    if(EXISTS ${face_detect_candidate}/face_detection.cc)
        set(FACE_DETECT_SRC_DIR ${face_detect_candidate})
        break()
    endif()
endforeach()
set(K230_PHONE_UI_FACE_DETECT_ENABLED 0)
set(HAND_GESTURE_SRC_DIR "")
set(HAND_GESTURE_COMMON_DIR "")
set(HAND_GESTURE_SRC_CANDIDATES
    ${CMAKE_CURRENT_SOURCE_DIR}/../../ai_demo/sq_handkp_class
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../buildroot-2025.02.1/package/ai_demo/sq_handkp_class
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../k230_linux_sdk/buildroot-overlay/package/ai_demo/sq_handkp_class
)
set(HAND_GESTURE_COMMON_CANDIDATES
    ${CMAKE_CURRENT_SOURCE_DIR}/../../ai_demo/common
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../buildroot-2025.02.1/package/ai_demo/common
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../k230_linux_sdk/buildroot-overlay/package/ai_demo/common
)
foreach(hand_gesture_candidate ${HAND_GESTURE_SRC_CANDIDATES})
    if(EXISTS ${hand_gesture_candidate}/hand_detection.cc AND
       EXISTS ${hand_gesture_candidate}/hand_keypoint.cc)
        set(HAND_GESTURE_SRC_DIR ${hand_gesture_candidate})
        break()
    endif()
endforeach()
foreach(hand_gesture_common_candidate ${HAND_GESTURE_COMMON_CANDIDATES})
    if(EXISTS ${hand_gesture_common_candidate}/ai_base.cc AND
       EXISTS ${hand_gesture_common_candidate}/utils.cc)
        set(HAND_GESTURE_COMMON_DIR ${hand_gesture_common_candidate})
        break()
    endif()
endforeach()
set(K230_GESTURE_RECOGNIZER_ENABLED 0)
set(HAND_GESTURE_MODEL_DIR "")
file(GLOB HAND_GESTURE_MODEL_CANDIDATES
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../../output/*/build/common/kmodel/ai_poc/kmodel
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../k230_linux_sdk/output/*/build/common/kmodel/ai_poc/kmodel
)
foreach(hand_gesture_model_candidate ${HAND_GESTURE_MODEL_CANDIDATES})
    if(EXISTS ${hand_gesture_model_candidate}/hand_det.kmodel AND
       EXISTS ${hand_gesture_model_candidate}/handkp_det.kmodel)
        set(HAND_GESTURE_MODEL_DIR ${hand_gesture_model_candidate})
        break()
    endif()
endforeach()
set(AI_DEMO_KWS_SRC_DIR "")
set(AI_DEMO_COMMON_SRC_DIR "")
set(AI_DEMO_KWS_CANDIDATES
    ${CMAKE_CURRENT_SOURCE_DIR}/../ai_demo/kws
    ${CMAKE_CURRENT_SOURCE_DIR}/../../ai_demo/kws
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../buildroot-2025.02.1/package/ai_demo/kws
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../../buildroot-overlay/package/ai_demo/kws
)
set(AI_DEMO_COMMON_CANDIDATES
    ${CMAKE_CURRENT_SOURCE_DIR}/../ai_demo/common
    ${CMAKE_CURRENT_SOURCE_DIR}/../../ai_demo/common
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../buildroot-2025.02.1/package/ai_demo/common
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../../buildroot-overlay/package/ai_demo/common
)
foreach(ai_demo_kws_candidate ${AI_DEMO_KWS_CANDIDATES})
    if(EXISTS ${ai_demo_kws_candidate}/kws.cc)
        set(AI_DEMO_KWS_SRC_DIR ${ai_demo_kws_candidate})
        break()
    endif()
endforeach()
foreach(ai_demo_common_candidate ${AI_DEMO_COMMON_CANDIDATES})
    if(EXISTS ${ai_demo_common_candidate}/ai_base.cc)
        set(AI_DEMO_COMMON_SRC_DIR ${ai_demo_common_candidate})
        break()
    endif()
endforeach()
set(K230_XIAOZHI_KWS_ENABLED 0)
file(GLOB NOFRENDO_SOURCES
    ${NOFRENDO_DIR}/*.c
    ${NOFRENDO_DIR}/cpu/*.c
    ${NOFRENDO_DIR}/libsnss/*.c
    ${NOFRENDO_DIR}/mappers/*.c
    ${NOFRENDO_DIR}/nes/*.c
    ${NOFRENDO_DIR}/sndhrdw/*.c
)
set(SAMEBOY_SOURCES
    ${SAMEBOY_DIR}/Core/gb.c
    ${SAMEBOY_DIR}/Core/sgb.c
    ${SAMEBOY_DIR}/Core/apu.c
    ${SAMEBOY_DIR}/Core/memory.c
    ${SAMEBOY_DIR}/Core/mbc.c
    ${SAMEBOY_DIR}/Core/timing.c
    ${SAMEBOY_DIR}/Core/display.c
    ${SAMEBOY_DIR}/Core/camera.c
    ${SAMEBOY_DIR}/Core/sm83_cpu.c
    ${SAMEBOY_DIR}/Core/joypad.c
    ${SAMEBOY_DIR}/Core/save_state.c
    ${SAMEBOY_DIR}/Core/random.c
    ${SAMEBOY_DIR}/Core/rumble.c
    ${SAMEBOY_DIR}/dmg_boot.c
    ${SAMEBOY_DIR}/cgb_boot.c
)
set_source_files_properties(${SAMEBOY_SOURCES} PROPERTIES
    COMPILE_DEFINITIONS "GB_INTERNAL;_GNU_SOURCE;GB_VERSION=\"1.0.5\""
)
set(RADIOLIB_REQUIRED_SOURCES
    ${RADIOLIB_DIR}/Hal.cpp
    ${RADIOLIB_DIR}/Module.cpp
    ${RADIOLIB_DIR}/modules/SX126x/SX1262.cpp
    ${RADIOLIB_DIR}/modules/SX126x/SX126x.cpp
    ${RADIOLIB_DIR}/modules/SX126x/SX126x_commands.cpp
    ${RADIOLIB_DIR}/modules/SX126x/SX126x_config.cpp
    ${RADIOLIB_DIR}/modules/SX126x/SX126x_LR_FHSS.cpp
    ${RADIOLIB_DIR}/modules/LR11x0/LR_common.cpp
    ${RADIOLIB_DIR}/modules/LR2021/LR2021.cpp
    ${RADIOLIB_DIR}/modules/LR2021/LR2021_config.cpp
    ${RADIOLIB_DIR}/modules/LR2021/LR2021_cmds_chip_control.cpp
    ${RADIOLIB_DIR}/modules/LR2021/LR2021_cmds_flrc.cpp
    ${RADIOLIB_DIR}/modules/LR2021/LR2021_cmds_gfsk.cpp
    ${RADIOLIB_DIR}/modules/LR2021/LR2021_cmds_lora.cpp
    ${RADIOLIB_DIR}/modules/LR2021/LR2021_cmds_misc.cpp
    ${RADIOLIB_DIR}/modules/LR2021/LR2021_cmds_ook.cpp
    ${RADIOLIB_DIR}/modules/LR2021/LR2021_cmds_oqpsk.cpp
    ${RADIOLIB_DIR}/modules/LR2021/LR2021_cmds_radio.cpp
    ${RADIOLIB_DIR}/modules/LR2021/LR2021_cmds_ranging.cpp
    ${RADIOLIB_DIR}/protocols/PhysicalLayer/PhysicalLayer.cpp
    ${RADIOLIB_DIR}/protocols/LoRaWAN/LoRaWAN.cpp
    ${RADIOLIB_DIR}/protocols/LoRaWAN/LoRaWANBands.cpp
    ${RADIOLIB_DIR}/protocols/LoRaWAN/LoRaWANPackageTS003.cpp
    ${RADIOLIB_DIR}/protocols/LoRaWAN/LoRaWANPackageTS009.cpp
    ${RADIOLIB_DIR}/protocols/LoRaWAN/LoRaWANPacMan.cpp
    ${RADIOLIB_DIR}/utils/BCH.cpp
    ${RADIOLIB_DIR}/utils/CRC.cpp
    ${RADIOLIB_DIR}/utils/ConvCode.cpp
    ${RADIOLIB_DIR}/utils/Cryptography.cpp
    ${RADIOLIB_DIR}/utils/Utils.cpp
)

set(K230_PHONE_UI_SOURCES
    ui_retro_theme.c
    ui_minecraft.c
    ui_iphone_glass.c
    ui_christmas.c
    ui_theme.c
    ui_theme_config.c
    ui_status_model.c
    ui_skin_picker.c
    ui_status_shade.c
    ui_shade_skins.c
    main.c
    ui_common.c
    ui_icons.c
    ui_icon_assets.c
    ui_prefs.c
    ui_weather.c
    ui_i18n.c
    ui_input.c
    ui_power_manager.c
    fonts/lv_font_lock_clock_180.c
    fonts/lv_font_lock_clock_240.c
    ui_nrf52840_manager.c
    ui_nrf9151_manager.c
    ui_nrf9151_version_parser.c
    ui_multitouch.c
    ui_hardware.c
    ui_haptic.c
    ui_display_test.c
    ui_hdmi_test.c
    ui_i2c_scan.c
    ui_i2s_test.c
    ui_settings.c
    app_backup.c
    ui_backup.c
    ui_language.c
    ui_time_settings.c
    ui_terminal.c
    ui_wifi.c
    ui_wifi_iperf.c
    ui_ethernet.c
    ui_halow.c
    ui_ble.c
    ui_nrf52840_dfu.c
    ui_nrf9151_mtp_upgrade.cpp
    k230_dual_channel_updater.cpp
    k230_nrf9151_xdfu.cpp
    ui_cellular.c
    ui_usb_modem.c
    ui_ai_demo.c
    ui_ai_apps.c
    ui_rtsp.c
    ui_video_player.c
    ui_audio.c
    ui_music_assets.c
    ui_online_music.c
    ui_aquarium.c
    ui_network_proxy.c
    ui_file_manager.c
    file_manager_387_assets.c
    ui_online_music_backend.c
    music_subsonic.c
    ui_mic_spectrum.c
    ui_usb_storage.c
    ui_meshtastic.c
    ui_xiaozhi.c
    ui_home_assistant.c
    ui_ha_assets.c
    ui_ha_backend.c
    ui_picoclaw.c
    ui_qr_scanner.c
    adsb_decoder.cpp
    ui_lora.cpp
    ui_nes.cpp
    ui_gameboy.cpp
    ${LIBTMT_DIR}/tmt.c
    ${QRCODEGEN_DIR}/qrcodegen.c
    ${NOFRENDO_SOURCES}
    ${SAMEBOY_SOURCES}
    ${RADIOLIB_REQUIRED_SOURCES}
)

if(FACE_DETECT_SRC_DIR AND EXISTS ${FACE_DETECT_SRC_DIR}/face_detection.cc)
    set(K230_PHONE_UI_FACE_DETECT_ENABLED 1)
    list(APPEND K230_PHONE_UI_SOURCES
        camera_face_detect.cpp
        ${FACE_DETECT_SRC_DIR}/ai_base.cc
        ${FACE_DETECT_SRC_DIR}/anchors_320.cc
        ${FACE_DETECT_SRC_DIR}/anchors_640.cc
        ${FACE_DETECT_SRC_DIR}/face_detection.cc
        ${FACE_DETECT_SRC_DIR}/utils.cc
    )
endif()

# HA core is supplied by the integration branch. The default remains offline;
# demo fixtures must be explicitly enabled and never contact a real server.
option(K230_HA_MOCK "Enable the Home Assistant demo backend" OFF)
set(K230_HA_CORE_DIR "" CACHE PATH "Directory containing ha_client.h and ha_client.c")
if(NOT K230_HA_MOCK AND NOT K230_HA_CORE_DIR AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/ha_client.c")
    set(K230_HA_CORE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
endif()
if(K230_HA_MOCK AND K230_HA_CORE_DIR)
    message(FATAL_ERROR "Choose either HA core or mock")
endif()
if(K230_HA_MOCK)
    list(APPEND K230_PHONE_UI_SOURCES ui_ha_mock.c)
elseif(K230_HA_CORE_DIR)
    list(APPEND K230_PHONE_UI_SOURCES "${K230_HA_CORE_DIR}/ha_client.c")
endif()

add_executable(k230_phone_ui ${K230_PHONE_UI_SOURCES})
add_executable(k230_phone_ui_fullswitch_test ${K230_PHONE_UI_SOURCES})
add_executable(k230_camera_capture camera_capture.c)
add_executable(k230_lora_flrc_bench lora_flrc_bench.cpp ${RADIOLIB_REQUIRED_SOURCES})
add_executable(k230_lora_flrc_video lora_flrc_bench.cpp ${RADIOLIB_REQUIRED_SOURCES})
add_executable(k230_lora_flrc_tile_stream lora_flrc_bench.cpp ${RADIOLIB_REQUIRED_SOURCES})
add_executable(k230_lorawan_test lorawan_test.cpp ${RADIOLIB_REQUIRED_SOURCES})
add_executable(k230_halow_udp_stream halow_udp_stream.c)
add_executable(k230_meshtastic_probe
    k230_meshtastic_probe.cpp
    ui_nrf9151_manager.c
    ui_nrf9151_version_parser.c
    ${RADIOLIB_REQUIRED_SOURCES}
)
add_executable(k230_qr_scan
    qr_scan.c
    ${QUIRC_DIR}/quirc.c
    ${QUIRC_DIR}/identify.c
    ${QUIRC_DIR}/decode.c
    ${QUIRC_DIR}/version_db.c
)
add_executable(k230_pcm_volume pcm_volume.c)
add_executable(k230_nrf52840_dfu k230_nrf52840_dfu.cpp)
add_executable(k230_nrf9151_xdfu
    k230_nrf9151_xdfu_main.cpp
    k230_nrf9151_xdfu.cpp
    ui_nrf9151_manager.c
    ui_nrf9151_version_parser.c
    ui_prefs.c
)
if(K230_BUILD_XDFU_HOST_TEST)
    add_executable(k230_nrf9151_xdfu_host_test
        k230_nrf9151_xdfu.cpp
        ../tests/nrf9151_xdfu_host_test.cpp
    )
    target_include_directories(k230_nrf9151_xdfu_host_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
    )
    target_link_libraries(k230_nrf9151_xdfu_host_test PRIVATE crypto)
endif()
if(K230_BUILD_DUAL_CHANNEL_HOST_TEST)
    add_executable(k230_dual_channel_updater_host_test
        k230_dual_channel_updater.cpp
        ../tests/dual_channel_updater_host_test.cpp
    )
    target_compile_features(k230_dual_channel_updater_host_test PRIVATE cxx_std_17)
    target_include_directories(k230_dual_channel_updater_host_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
    )
    target_link_libraries(k230_dual_channel_updater_host_test PRIVATE crypto)
endif()
add_executable(k230_xiaozhi_probe k230_xiaozhi_probe.c)
add_executable(k230_map_tile_downloader k230_map_tile_downloader.c)
add_executable(k230_camera_focus_probe camera_focus_probe.c)
if(HAND_GESTURE_SRC_DIR AND HAND_GESTURE_COMMON_DIR)
    set(K230_GESTURE_RECOGNIZER_ENABLED 1)
    add_executable(k230_gesture_recognizer
        k230_gesture_recognizer.cpp
        ${HAND_GESTURE_SRC_DIR}/hand_detection.cc
        ${HAND_GESTURE_SRC_DIR}/hand_keypoint.cc
        ${HAND_GESTURE_COMMON_DIR}/ai_base.cc
        ${HAND_GESTURE_COMMON_DIR}/sensor_buf_manager.cc
        ${HAND_GESTURE_COMMON_DIR}/utils.cc
    )
    target_include_directories(k230_gesture_recognizer PRIVATE
        ${CMAKE_SYSROOT}/usr/include
        ${CMAKE_SYSROOT}/usr/include/libdrm
        ${CMAKE_SYSROOT}/usr/include/opencv4
        ${HAND_GESTURE_SRC_DIR}
        ${HAND_GESTURE_COMMON_DIR}
    )
    target_link_directories(k230_gesture_recognizer PRIVATE
        ${CMAKE_SYSROOT}/usr/lib
    )
    target_link_libraries(k230_gesture_recognizer PRIVATE
        -Wl,--start-group
        Nncase.Runtime.Native
        nncase.rt_modules.k230
        functional_k230
        opencv_imgcodecs
        opencv_imgproc
        opencv_core
        sharpyuv
        jpeg
        webp
        png
        z
        v4l2-drm
        drm
        display
        mmz
        pthread
        -Wl,--end-group
    )
endif()
if(AI_DEMO_KWS_SRC_DIR AND AI_DEMO_COMMON_SRC_DIR)
    set(K230_XIAOZHI_KWS_ENABLED 1)
    add_executable(k230_xiaozhi_kws
        k230_xiaozhi_kws.cpp
        ${AI_DEMO_COMMON_SRC_DIR}/ai_base.cc
        ${AI_DEMO_KWS_SRC_DIR}/kws.cc
        ${AI_DEMO_KWS_SRC_DIR}/feature_pipeline.cc
        ${AI_DEMO_KWS_SRC_DIR}/fft.cc
    )
endif()
add_executable(drm_motion_probe drm_motion_probe.c)
add_executable(drm_motion_probe_rgb565 drm_motion_probe.c)
add_executable(lvgl_scroll_probe lvgl_scroll_probe.c)

foreach(ui_target k230_phone_ui k230_phone_ui_fullswitch_test)
if(K230_HA_MOCK)
    target_compile_definitions(${ui_target} PRIVATE K230_HA_ENABLED=1 K230_HA_MOCK=1)
elseif(K230_HA_CORE_DIR)
    target_compile_definitions(${ui_target} PRIVATE K230_HA_ENABLED=1)
    target_include_directories(${ui_target} PRIVATE "${K230_HA_CORE_DIR}")
    target_link_libraries(${ui_target} PRIVATE curl cjson)
endif()

target_include_directories(${ui_target} PRIVATE
    ${CMAKE_CURRENT_BINARY_DIR}/generated
    ${CMAKE_SYSROOT}/usr/include
    ${CMAKE_SYSROOT}/usr/include/libdrm
    ${CMAKE_SYSROOT}/usr/include/libevdev-1.0
    ${RADIOLIB_DIR}
    ${NOFRENDO_DIR}
    ${LIBTMT_DIR}
    ${QRCODEGEN_DIR}
    ${CMAKE_SYSROOT}/usr/include/opencv4
)
if(K230_PHONE_UI_FACE_DETECT_ENABLED)
    target_include_directories(${ui_target} PRIVATE
        ${FACE_DETECT_SRC_DIR}
        ${CMAKE_SYSROOT}/usr/include/ai_demo_common
    )
endif()
endforeach()

target_include_directories(drm_motion_probe PRIVATE
    ${CMAKE_SYSROOT}/usr/include
    ${CMAKE_SYSROOT}/usr/include/libdrm
)

target_include_directories(drm_motion_probe_rgb565 PRIVATE
    ${CMAKE_SYSROOT}/usr/include
    ${CMAKE_SYSROOT}/usr/include/libdrm
)

target_include_directories(lvgl_scroll_probe PRIVATE
    ${CMAKE_SYSROOT}/usr/include
    ${CMAKE_SYSROOT}/usr/include/libdrm
    ${CMAKE_SYSROOT}/usr/include/libevdev-1.0
)

target_include_directories(k230_camera_capture PRIVATE
    ${CMAKE_SYSROOT}/usr/include
    ${CMAKE_SYSROOT}/usr/include/libdrm
)

target_include_directories(k230_lora_flrc_bench PRIVATE
    ${CMAKE_SYSROOT}/usr/include
    ${RADIOLIB_DIR}
)

target_include_directories(k230_lora_flrc_video PRIVATE
    ${CMAKE_SYSROOT}/usr/include
    ${RADIOLIB_DIR}
)

target_include_directories(k230_lora_flrc_tile_stream PRIVATE
    ${CMAKE_SYSROOT}/usr/include
    ${RADIOLIB_DIR}
)

target_include_directories(k230_lorawan_test PRIVATE
    ${CMAKE_SYSROOT}/usr/include
    ${RADIOLIB_DIR}
)

target_include_directories(k230_meshtastic_probe PRIVATE
    ${CMAKE_SYSROOT}/usr/include
    ${CMAKE_SYSROOT}/usr/include/codec2
    ${RADIOLIB_DIR}
)

target_include_directories(k230_qr_scan PRIVATE
    ${CMAKE_SYSROOT}/usr/include
    ${CMAKE_SYSROOT}/usr/include/libdrm
    ${QUIRC_DIR}
)

target_include_directories(k230_xiaozhi_probe PRIVATE
    ${CMAKE_SYSROOT}/usr/include
    ${CMAKE_SYSROOT}/usr/include/opus
)

target_include_directories(k230_map_tile_downloader PRIVATE
    ${CMAKE_SYSROOT}/usr/include
)

if(K230_XIAOZHI_KWS_ENABLED)
target_include_directories(k230_xiaozhi_kws PRIVATE
    ${CMAKE_SYSROOT}/usr/include
    ${CMAKE_SYSROOT}/usr/include/opencv4
    ${CMAKE_SYSROOT}/usr/include/libdrm
    ${AI_DEMO_COMMON_SRC_DIR}
    ${AI_DEMO_KWS_SRC_DIR}
)
endif()

target_compile_definitions(k230_meshtastic_probe PRIVATE
    RADIOLIB_GODMODE=1
)

target_compile_definitions(k230_phone_ui PRIVATE
    LV_CONF_PATH="${CMAKE_SYSROOT}/usr/include/lvgl/lv_conf.h"
    K230_R58_COMPACT_SWITCH_TEST=0
    K230_R59_PERSISTENT_PANEL_UI=0
    K230_PAGE_SMOKE_TEST=0
    K230_ENABLE_DEV_APPS=$<BOOL:${K230_ENABLE_DEV_APPS}>
    K230_CAMERA_FACE_KPU=${K230_PHONE_UI_FACE_DETECT_ENABLED}
    RETRO_GO=1
    GB_DISABLE_REWIND=1
    GB_DISABLE_DEBUGGER=1
    GB_DISABLE_CHEATS=1
)

target_compile_definitions(k230_phone_ui_fullswitch_test PRIVATE
    LV_CONF_PATH="${CMAKE_SYSROOT}/usr/include/lvgl/lv_conf.h"
    K230_R58_COMPACT_SWITCH_TEST=0
    K230_R59_PERSISTENT_PANEL_UI=0
    K230_PAGE_SMOKE_TEST=1
    K230_ENABLE_DEV_APPS=$<BOOL:${K230_ENABLE_DEV_APPS}>
    K230_CAMERA_FACE_KPU=${K230_PHONE_UI_FACE_DETECT_ENABLED}
    RETRO_GO=1
    GB_DISABLE_REWIND=1
    GB_DISABLE_DEBUGGER=1
    GB_DISABLE_CHEATS=1
)

foreach(ui_target k230_phone_ui k230_phone_ui_fullswitch_test)

target_link_directories(${ui_target} PRIVATE
    ${CMAKE_SYSROOT}/usr/lib
)

target_link_libraries(${ui_target} PRIVATE
    lvgl_linux
    lvgl
    lvgl_linux
    drm
    evdev
    v4l2-drm
    display
    gpiod
    avformat
    avcodec
    avutil
    swscale
    curl
    cjson
    crypto
    jpeg
    png
    z
    crypto
    m
    pthread
)
if(K230_PHONE_UI_FACE_DETECT_ENABLED)
    target_link_libraries(${ui_target} PRIVATE
        -Wl,--start-group
        Nncase.Runtime.Native
        nncase.rt_modules.k230
        functional_k230
        opencv_imgcodecs
        opencv_imgproc
        opencv_core
        sharpyuv
        jpeg
        webp
        png
        z
        mmz
        -Wl,--end-group
    )
endif()
endforeach()

target_link_directories(drm_motion_probe PRIVATE
    ${CMAKE_SYSROOT}/usr/lib
)

target_link_directories(drm_motion_probe_rgb565 PRIVATE
    ${CMAKE_SYSROOT}/usr/lib
)

target_compile_definitions(drm_motion_probe_rgb565 PRIVATE
    K230_DRM_PROBE_RGB565=1
)

target_compile_definitions(lvgl_scroll_probe PRIVATE
    LV_CONF_PATH="${CMAKE_SYSROOT}/usr/include/lvgl/lv_conf.h"
)

target_link_libraries(drm_motion_probe PRIVATE
    drm
)

target_link_libraries(drm_motion_probe_rgb565 PRIVATE
    drm
)

target_link_libraries(lvgl_scroll_probe PRIVATE
    lvgl_linux
    lvgl
    lvgl_linux
    drm
    evdev
    m
    pthread
)

target_link_directories(k230_camera_capture PRIVATE
    ${CMAKE_SYSROOT}/usr/lib
)

target_link_libraries(k230_camera_capture PRIVATE
    v4l2-drm
    display
    jpeg
)

target_link_libraries(k230_lora_flrc_bench PRIVATE
    gpiod
    m
    pthread
)

target_link_libraries(k230_lora_flrc_video PRIVATE
    gpiod
    m
    pthread
)

target_compile_definitions(k230_lora_flrc_tile_stream PRIVATE
    K230_FLRC_TILE_STREAM=1
)

target_link_libraries(k230_lora_flrc_tile_stream PRIVATE
    gpiod
    m
    pthread
)

target_link_libraries(k230_lorawan_test PRIVATE
    gpiod
    m
    pthread
)

target_include_directories(k230_halow_udp_stream PRIVATE
    ${CMAKE_SYSROOT}/usr/include
)

target_link_directories(k230_halow_udp_stream PRIVATE
    ${CMAKE_SYSROOT}/usr/lib
)

target_link_libraries(k230_halow_udp_stream PRIVATE
    jpeg
)

target_link_directories(k230_meshtastic_probe PRIVATE
    ${CMAKE_SYSROOT}/usr/lib
)

target_link_libraries(k230_meshtastic_probe PRIVATE
    gpiod
    crypto
    jpeg
    opus
    codec2
    m
    pthread
)

target_include_directories(k230_nrf9151_xdfu PRIVATE
    ${CMAKE_SYSROOT}/usr/include
)

target_link_directories(k230_nrf9151_xdfu PRIVATE
    ${CMAKE_SYSROOT}/usr/lib
)

target_link_libraries(k230_nrf9151_xdfu PRIVATE
    gpiod
    crypto
    pthread
)

target_link_directories(k230_qr_scan PRIVATE
    ${CMAKE_SYSROOT}/usr/lib
)

target_link_libraries(k230_qr_scan PRIVATE
    v4l2-drm
    display
    drm
    m
)

target_link_directories(k230_xiaozhi_probe PRIVATE
    ${CMAKE_SYSROOT}/usr/lib
)

target_link_libraries(k230_xiaozhi_probe PRIVATE
    ssl
    crypto
    asound
    opus
    pthread
)

target_link_directories(k230_map_tile_downloader PRIVATE
    ${CMAKE_SYSROOT}/usr/lib
)

target_link_libraries(k230_map_tile_downloader PRIVATE
    curl
    m
)

if(K230_XIAOZHI_KWS_ENABLED)
target_link_directories(k230_xiaozhi_kws PRIVATE
    ${CMAKE_SYSROOT}/usr/lib
)

target_link_libraries(k230_xiaozhi_kws PRIVATE
    -Wl,--start-group
    Nncase.Runtime.Native
    nncase.rt_modules.k230
    functional_k230
    opencv_imgcodecs
    opencv_imgproc
    opencv_core
    sharpyuv
    libjpeg.so.9
    webp
    png
    z
    v4l2-drm
    drm
    display
    mmz
    alure2
    asound
    libopenal.so
    pthread
    m
    -Wl,--end-group
)
endif()

set(K230_PHONE_UI_INSTALL_TARGETS
    k230_phone_ui
    k230_phone_ui_fullswitch_test
    k230_camera_capture
    k230_lorawan_test
    k230_meshtastic_probe
    k230_qr_scan
    k230_pcm_volume
    k230_nrf52840_dfu
    k230_nrf9151_xdfu
    k230_xiaozhi_probe
    k230_map_tile_downloader
    k230_camera_focus_probe
)

if(K230_GESTURE_RECOGNIZER_ENABLED)
    list(APPEND K230_PHONE_UI_INSTALL_TARGETS
        k230_gesture_recognizer
    )
endif()

if(K230_XIAOZHI_KWS_ENABLED)
    list(APPEND K230_PHONE_UI_INSTALL_TARGETS
        k230_xiaozhi_kws
    )
endif()

if(K230_ENABLE_DEV_APPS)
    list(APPEND K230_PHONE_UI_INSTALL_TARGETS
        k230_lora_flrc_bench
        k230_lora_flrc_video
        k230_lora_flrc_tile_stream
        k230_halow_udp_stream
    )
endif()

if(K230_INSTALL_DEBUG_PROBES)
    list(APPEND K230_PHONE_UI_INSTALL_TARGETS
        drm_motion_probe
        drm_motion_probe_rgb565
        lvgl_scroll_probe
    )
endif()

install(TARGETS ${K230_PHONE_UI_INSTALL_TARGETS}
        RUNTIME DESTINATION /root/app/k230_phone_ui)

if(K230_ENABLE_DEV_APPS)
    install(PROGRAMS ${CMAKE_CURRENT_SOURCE_DIR}/k230_flrc_camera_stream.sh
            ${CMAKE_CURRENT_SOURCE_DIR}/k230_halow_camera_stream.sh
            DESTINATION /root/app/k230_phone_ui)
endif()
install(PROGRAMS ${CMAKE_CURRENT_SOURCE_DIR}/k230_storage_expand.sh
        ${CMAKE_CURRENT_SOURCE_DIR}/k230_picoclaw_ctl.sh
        ${CMAKE_CURRENT_SOURCE_DIR}/vision_lab_gesture.sh
        DESTINATION /root/app/k230_phone_ui)
install(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/fonts DESTINATION /root/app/k230_phone_ui)
install(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/data DESTINATION /root/app/k230_phone_ui)
install(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/icons DESTINATION /root/app/k230_phone_ui)
install(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/themes DESTINATION /root/app/k230_phone_ui)
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/models/face_detection_320.kmodel)
    install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/models/face_detection_320.kmodel
            DESTINATION /root/app/face_detect)
endif()
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/models/xiaozhi_kws.kmodel)
    install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/models/xiaozhi_kws.kmodel
            DESTINATION /root/app/k230_phone_ui/models)
endif()
if(HAND_GESTURE_MODEL_DIR)
    install(FILES
            ${HAND_GESTURE_MODEL_DIR}/hand_det.kmodel
            ${HAND_GESTURE_MODEL_DIR}/handkp_det.kmodel
            DESTINATION /root/app/k230_phone_ui/models)
endif()
install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/models/GESTURE_MODELS.md
        DESTINATION /root/app/k230_phone_ui/models)
