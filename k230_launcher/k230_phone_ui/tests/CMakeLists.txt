cmake_minimum_required(VERSION 3.16)
project(ha_ui_test C CXX)
set(CMAKE_C_STANDARD 99)
if(NOT IS_DIRECTORY "${LVGL_SOURCE_DIR}/src")
    message(FATAL_ERROR "Set LVGL_SOURCE_DIR to the Launcher SDK LVGL source directory")
endif()
set(LV_BUILD_CONF_PATH "${CMAKE_CURRENT_SOURCE_DIR}/lv_conf.h" CACHE PATH "" FORCE)
set(CONFIG_LV_BUILD_DEMOS OFF CACHE BOOL "" FORCE)
set(CONFIG_LV_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(CONFIG_LV_USE_THORVG_INTERNAL OFF CACHE BOOL "" FORCE)
file(GLOB_RECURSE LVGL_SOURCES "${LVGL_SOURCE_DIR}/src/*.c" "${LVGL_SOURCE_DIR}/src/*.cpp")
add_library(lvgl OBJECT ${LVGL_SOURCES})
add_library(lvgl::lvgl ALIAS lvgl)
target_compile_definitions(lvgl PUBLIC LV_CONF_PATH="${CMAKE_CURRENT_SOURCE_DIR}/lv_conf.h" LV_KCONFIG_IGNORE)
target_include_directories(lvgl PUBLIC "${LVGL_SOURCE_DIR}")
set(SRC "${CMAKE_CURRENT_SOURCE_DIR}/../src")
add_executable(ha_ui_test ha_ui_test.c ${SRC}/ui_ha_backend.c ${SRC}/ui_ha_mock.c ${SRC}/ui_ha_assets.c
    ${SRC}/ui_common.c ${SRC}/ui_input.c ${SRC}/ui_i18n.c ${SRC}/ui_theme.c ${SRC}/ui_theme_config.c)
get_filename_component(LVGL_PARENT "${LVGL_SOURCE_DIR}" DIRECTORY)
target_include_directories(ha_ui_test PRIVATE ${SRC} ${LVGL_PARENT})
target_compile_definitions(ha_ui_test PRIVATE K230_HA_ENABLED=1 K230_HA_MOCK=1 UI_HA_TESTING=1
    UI_HA_METADATA_PATH="/tmp/k230-ha-ui-test-cards.bin")
target_compile_options(ha_ui_test PRIVATE -ffunction-sections -fdata-sections -Wall -Wextra)
target_link_options(ha_ui_test PRIVATE -Wl,--gc-sections)
target_link_libraries(ha_ui_test PRIVATE lvgl::lvgl pthread m)
enable_testing()
add_test(NAME ha_ui_flows COMMAND ha_ui_test)

add_executable(minecraft_test minecraft_test.c ${SRC}/ui_theme.c ${SRC}/ui_theme_config.c)
target_include_directories(minecraft_test PRIVATE ${SRC} ${LVGL_PARENT})
target_compile_options(minecraft_test PRIVATE -Wall -Wextra)
target_link_libraries(minecraft_test PRIVATE lvgl::lvgl m)
add_test(NAME minecraft_chase_lifecycle COMMAND minecraft_test)

option(UI_TEST_FREETYPE "Render local CJK evidence using host FreeType" OFF)
if(UI_TEST_FREETYPE)
    find_package(Freetype REQUIRED)
    target_compile_definitions(lvgl PUBLIC LV_USE_FREETYPE=1)
    target_link_libraries(lvgl PUBLIC Freetype::Freetype)
    set(TEST_FONT_DEFINITIONS
        UI_CJK_FONT_PATH="${SRC}/fonts/ALIBABA-PUHUITI-MEDIUM.TTF"
        UI_SC_FONT_PATH="${SRC}/fonts/NotoSansSC-Regular.otf"
        UI_JA_FONT_PATH="${SRC}/fonts/NotoSansJP-Regular.otf"
        UI_EMOJI_FONT_PATH="${SRC}/fonts/NotoColorEmoji.ttf")
    target_compile_definitions(ha_ui_test PRIVATE ${TEST_FONT_DEFINITIONS})
endif()
add_executable(status_shade_test status_shade_test.c ${SRC}/ui_common.c
    ${SRC}/ui_i18n.c ${SRC}/ui_theme.c ${SRC}/ui_theme_config.c
    ${SRC}/ui_skin_picker.c ${SRC}/ui_status_model.c ${SRC}/ui_shade_skins.c ${SRC}/ui_retro_theme.c ${SRC}/ui_minecraft.c
    ${SRC}/ui_iphone_glass.c ${SRC}/ui_christmas.c)
target_include_directories(status_shade_test PRIVATE ${SRC} ${LVGL_PARENT})
target_compile_definitions(status_shade_test PRIVATE ${TEST_FONT_DEFINITIONS})
target_compile_options(status_shade_test PRIVATE -ffunction-sections -fdata-sections -Wall -Wextra)
target_link_options(status_shade_test PRIVATE -Wl,--gc-sections)
target_link_libraries(status_shade_test PRIVATE lvgl::lvgl pthread m)
add_test(NAME status_shade_skins COMMAND status_shade_test)

add_executable(skin_picker_test skin_picker_test.c ${SRC}/ui_common.c
    ${SRC}/ui_i18n.c ${SRC}/ui_theme.c ${SRC}/ui_theme_config.c ${SRC}/ui_prefs.c
    ${SRC}/ui_skin_picker.c ${SRC}/ui_status_model.c ${SRC}/ui_shade_skins.c
    ${SRC}/ui_retro_theme.c ${SRC}/ui_minecraft.c ${SRC}/ui_iphone_glass.c ${SRC}/ui_christmas.c)
target_include_directories(skin_picker_test PRIVATE ${SRC} ${LVGL_PARENT})
target_compile_definitions(skin_picker_test PRIVATE ${TEST_FONT_DEFINITIONS})
target_compile_options(skin_picker_test PRIVATE -ffunction-sections -fdata-sections -Wall -Wextra)
target_link_options(skin_picker_test PRIVATE -Wl,--gc-sections)
target_link_libraries(skin_picker_test PRIVATE lvgl::lvgl pthread m)
add_test(NAME skin_picker_transaction COMMAND skin_picker_test)

add_executable(music_ui_test music_ui_test.c ${SRC}/ui_music_assets.c
    ${SRC}/ui_common.c ${SRC}/ui_i18n.c ${SRC}/ui_theme.c ${SRC}/ui_theme_config.c)
target_include_directories(music_ui_test PRIVATE ${SRC} ${LVGL_PARENT})
target_compile_definitions(music_ui_test PRIVATE ${TEST_FONT_DEFINITIONS})
target_compile_options(music_ui_test PRIVATE -ffunction-sections -fdata-sections -Wall -Wextra)
target_link_options(music_ui_test PRIVATE -Wl,--gc-sections)
target_link_libraries(music_ui_test PRIVATE lvgl::lvgl pthread m)
add_test(NAME music_ui_flows COMMAND music_ui_test)

add_executable(network_route_test network_route_test.c)
target_include_directories(network_route_test PRIVATE ${SRC} ${LVGL_PARENT})
target_compile_options(network_route_test PRIVATE -ffunction-sections -fdata-sections -Wall -Wextra)
target_link_options(network_route_test PRIVATE -Wl,--gc-sections)
target_link_libraries(network_route_test PRIVATE lvgl::lvgl pthread m)
add_test(NAME active_network_route COMMAND network_route_test)

option(MUSIC_COVER_FLOW_TEST "Exercise real cover HTTP/decode with LVGL" OFF)
if(MUSIC_COVER_FLOW_TEST)
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    add_subdirectory(music music-protocol)
    add_executable(music_cover_flow_test music_cover_flow_test.c ${SRC}/ui_music_assets.c
        ${SRC}/ui_common.c ${SRC}/ui_i18n.c ${SRC}/ui_theme.c ${SRC}/ui_theme_config.c)
    target_include_directories(music_cover_flow_test PRIVATE ${SRC} ${LVGL_PARENT} ${CURL_INCLUDE_DIR})
    if(COVER_BASELINE_DIR)
        target_compile_definitions(music_cover_flow_test PRIVATE
            COVER_BACKEND_SOURCE="${COVER_BASELINE_DIR}/instrumented_backend.c"
            COVER_UI_SOURCE="${COVER_BASELINE_DIR}/ui_online_music.c")
    else()
        target_compile_definitions(music_cover_flow_test PRIVATE COVER_EXPECT_FIXED=1)
    endif()
    target_compile_options(music_cover_flow_test PRIVATE -ffunction-sections -fdata-sections -Wall -Wextra)
    target_link_options(music_cover_flow_test PRIVATE -Wl,--gc-sections)
    target_link_libraries(music_cover_flow_test PRIVATE lvgl::lvgl music_subsonic pthread m)
    add_test(NAME music_cover_flow COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/music/cover_fixture.py $<TARGET_FILE:music_cover_flow_test> 4)
    add_test(NAME music_cover_full_page COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/music/cover_fixture.py $<TARGET_FILE:music_cover_flow_test> 60)
    add_test(NAME music_cover_eviction COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/music/cover_fixture.py $<TARGET_FILE:music_cover_flow_test> 68)
    set_tests_properties(music_cover_flow music_cover_full_page music_cover_eviction PROPERTIES RUN_SERIAL TRUE)
endif()
