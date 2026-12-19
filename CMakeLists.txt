cmake_minimum_required(VERSION 3.16)

project(lvgl_two C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

option(CARMW_BUILD_TESTS "Build the carmw unit tests" ON)
option(CARMW_BUILD_UI "Build the LVGL dashboard UI" ON)

# 平台切换：PC = SDL2 模拟器；BOARD = 板上 Linux framebuffer(/dev/fb0)
set(CARMW_PLATFORM "PC" CACHE STRING "UI target platform: PC or BOARD")
set_property(CACHE CARMW_PLATFORM PROPERTY STRINGS PC BOARD)
if(NOT CARMW_PLATFORM MATCHES "^(PC|BOARD)$")
    message(FATAL_ERROR "CARMW_PLATFORM 只能是 PC 或 BOARD，当前值为: ${CARMW_PLATFORM}")
endif()
if(CARMW_PLATFORM STREQUAL "BOARD" AND NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    message(FATAL_ERROR "BOARD 平台使用 Linux framebuffer，目标系统必须是 Linux")
endif()

# Zig 0.13 omits ARM's xstatver.h. Its glibc wrappers pass version 0 instead
# of 3, so the dashboard can run while lstat rejects every upgrade package.
if(CARMW_PLATFORM STREQUAL "BOARD" AND CMAKE_C_COMPILER MATCHES "(^|/)zig(\\.exe)?$" AND
   CMAKE_C_COMPILER_ARG1 MATCHES "arm(v[0-9]+[a-z]*)?-linux-gnu")
    execute_process(COMMAND "${CMAKE_C_COMPILER}" version OUTPUT_VARIABLE zig_version
        OUTPUT_STRIP_TRAILING_WHITESPACE)
    if(zig_version MATCHES "^0\\.13\\.")
        message(FATAL_ERROR "ARM glibc 文件检测需要正确的 stat ABI，请使用 Zig 0.14.1 或板端 GCC 工具链")
    endif()
endif()

#在目标 CPU 上，未做优化的软件渲染速度过慢。
#保留明确的 Debug/RelWithDebInfo 选项；未指定 BOARD 的构建采用默认配置
if(CARMW_PLATFORM STREQUAL "BOARD" AND NOT CMAKE_CONFIGURATION_TYPES AND NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    set(CARMW_WARN_FLAGS -Wall -Wextra -Wpedantic -Wshadow -Wstrict-prototypes)
else()
    set(CARMW_WARN_FLAGS)
endif()

# ---------------------------------------------------------------------------
# 核心库：与平台无关（parser / decode / registry / state / command / session）
# ---------------------------------------------------------------------------
add_library(carmw STATIC
    src/car_protocol.c
    src/car_parser.c
    src/car_decode.c
    src/car_registry.c
    src/car_state.c
    src/car_color.c
    src/car_command.c
    src/car_session.c
    src/car_link.c
    src/car_port.c
    src/car_md5.c
    src/car_ymodem.c
    src/car_upgrade_files.c
    src/car_settings.c
    src/port/car_port_memory.c
)

target_include_directories(carmw PUBLIC include PRIVATE src)
target_compile_options(carmw PRIVATE ${CARMW_WARN_FLAGS})

# ---------------------------------------------------------------------------
# POSIX 串口实现 + 线程支持（板子和 Linux PC 用；MCU 移植时可以不编译这一段）
# ---------------------------------------------------------------------------
if(UNIX)
    target_sources(carmw PRIVATE src/car_upgrade.c
                                src/car_boot_logo.c
                                src/port/car_port_posix.c
                                src/car_settings_saver.c
                                src/car_log_cleanup.c)
    find_package(Threads REQUIRED)
    target_link_libraries(carmw PUBLIC Threads::Threads)
endif()

# ---------------------------------------------------------------------------
# 测试与演示（交叉编译时不构建，避免把测试带上板子）
# ---------------------------------------------------------------------------
if(CARMW_BUILD_TESTS AND NOT CMAKE_CROSSCOMPILING)
    enable_testing()

    add_executable(carmw_tests
        tests/main.c
        tests/test_parser.c
        tests/test_registry.c
        tests/test_decode.c
        tests/test_state.c
        tests/test_session.c
        tests/test_command.c
        tests/test_link.c
    )

    # src 用于白盒测试（car_decode_internal.h）
    target_include_directories(carmw_tests PRIVATE src tests)
    target_link_libraries(carmw_tests PRIVATE carmw)
    target_compile_options(carmw_tests PRIVATE ${CARMW_WARN_FLAGS})

    add_test(NAME carmw COMMAND carmw_tests)

    add_executable(carmw_settings_tests tests/test_settings.c)
    target_link_libraries(carmw_settings_tests PRIVATE carmw)
    target_compile_options(carmw_settings_tests PRIVATE ${CARMW_WARN_FLAGS})
    add_test(NAME carmw_settings COMMAND carmw_settings_tests)

    add_executable(carmw_ymodem_tests tests/test_ymodem.c)
    target_link_libraries(carmw_ymodem_tests PRIVATE carmw)
    target_compile_options(carmw_ymodem_tests PRIVATE ${CARMW_WARN_FLAGS})
    add_test(NAME carmw_ymodem COMMAND carmw_ymodem_tests)

    add_executable(carmw_upgrade_files_tests tests/test_upgrade_files.c)
    target_link_libraries(carmw_upgrade_files_tests PRIVATE carmw)
    target_compile_options(carmw_upgrade_files_tests PRIVATE ${CARMW_WARN_FLAGS})
    # Fixture directories are created by the test; each run starts in a new directory.
    add_test(NAME carmw_upgrade_files COMMAND ${CMAKE_COMMAND}
        -DTEST_EXE=$<TARGET_FILE:carmw_upgrade_files_tests>
        -DTEST_ROOT=${CMAKE_CURRENT_BINARY_DIR}/upgrade-files-test
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_upgrade_files.cmake)

    if(UNIX)
        add_executable(carmw_boot_logo_tests tests/test_boot_logo.c)
        target_link_libraries(carmw_boot_logo_tests PRIVATE carmw)
        target_compile_options(carmw_boot_logo_tests PRIVATE ${CARMW_WARN_FLAGS})
        add_test(NAME carmw_boot_logo COMMAND carmw_boot_logo_tests)
        add_test(NAME carmw_boot_logo_script COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_update_bootlogo.sh
            ${CMAKE_CURRENT_BINARY_DIR})
        set_tests_properties(carmw_boot_logo_script PROPERTIES WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

        # PC builds normally use external assets. Also exercise the board's two-file layout.
        add_executable(carmw_embedded_upgrade_tests tests/test_upgrade_files.c src/car_upgrade_files.c src/car_md5.c)
        target_include_directories(carmw_embedded_upgrade_tests PRIVATE include)
        target_compile_definitions(carmw_embedded_upgrade_tests PRIVATE CARMW_EMBED_ASSETS=1)
        target_compile_options(carmw_embedded_upgrade_tests PRIVATE ${CARMW_WARN_FLAGS})
        add_test(NAME carmw_embedded_upgrade COMMAND ${CMAKE_COMMAND}
            -DTEST_EXE=$<TARGET_FILE:carmw_embedded_upgrade_tests>
            -DTEST_ROOT=${CMAKE_CURRENT_BINARY_DIR}/upgrade-embedded-test
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_upgrade_files.cmake)

        add_test(NAME carmw_watchdog COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_watchdog.sh
            ${CMAKE_CURRENT_BINARY_DIR}/watchdog-test)
        set_tests_properties(carmw_watchdog PROPERTIES WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
        add_executable(carmw_log_cleanup_tests tests/test_log_cleanup.c)
        target_link_libraries(carmw_log_cleanup_tests PRIVATE carmw)
        target_compile_options(carmw_log_cleanup_tests PRIVATE ${CARMW_WARN_FLAGS})
        add_test(NAME carmw_log_cleanup COMMAND carmw_log_cleanup_tests)

        add_executable(carmw_demo examples/demo.c)
        target_link_libraries(carmw_demo PRIVATE carmw)
    endif()
endif()

# ---------------------------------------------------------------------------
# 可选：LVGL 9.5 仪表 UI
#   CARMW_PLATFORM=PC    -> SDL2 窗口（桌面调试）
#   CARMW_PLATFORM=BOARD -> /dev/fb0（板上运行，可交叉编译）
# PC 从磁盘读图，BOARD 将图片链接到只读段，两端共用 A:/src/ 路径。
# ---------------------------------------------------------------------------
if(CARMW_BUILD_UI)
    if(CARMW_PLATFORM STREQUAL "PC")
        find_package(PkgConfig REQUIRED)
        pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2)
        set(CARMW_LV_CONF "${CMAKE_CURRENT_SOURCE_DIR}/config/lv_conf.h")
    else()
        set(CARMW_LV_CONF "${CMAKE_CURRENT_SOURCE_DIR}/config/lv_conf_board.h")
    endif()

    set(LV_BUILD_CONF_PATH "${CARMW_LV_CONF}" CACHE PATH "" FORCE)
    set(LV_BUILD_CONF_DIR "" CACHE PATH "" FORCE)
    set(LV_BUILD_SET_CONFIG_OPTS OFF CACHE BOOL "" FORCE)
    set(CONFIG_LV_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(CONFIG_LV_BUILD_DEMOS OFF CACHE BOOL "" FORCE)
    set(CONFIG_LV_USE_THORVG_INTERNAL OFF CACHE BOOL "" FORCE)
    set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)

    add_subdirectory(third_party/lvgl "${CMAKE_BINARY_DIR}/lvgl" EXCLUDE_FROM_ALL)

    if(CARMW_PLATFORM STREQUAL "PC")
        # lv_fs_stdio.c 使用 dirent 的 DT_DIR，严格 C11 下需要 glibc 的 _DEFAULT_SOURCE
        target_compile_definitions(lvgl PRIVATE _POSIX_C_SOURCE=200809L _DEFAULT_SOURCE)
        target_link_libraries(lvgl PUBLIC PkgConfig::SDL2 m)
    else()
        # fbdev 驱动用到 clock_gettime/CLOCK_MONOTONIC，要求 POSIX 2008 声明
        target_compile_definitions(lvgl PRIVATE _POSIX_C_SOURCE=200809L _DEFAULT_SOURCE)
        target_link_libraries(lvgl PUBLIC m)
    endif()
    
    include(src/ui/fonts/fonts.cmake)
    add_library(carmw_ui STATIC
        ${CARMW_QT_FONT_SOURCES}
        src/ui/ui_fonts.c
        src/ui/ui_common.c
        src/ui/ui_display.c
        src/ui/ui_assets.c
        src/ui/ui_app.c
        src/ui/ui_boot.c
        src/ui/ui_i18n.c
        src/ui/car_ui_key.c
        src/ui/ui_session.c
        src/ui/ui_style_registry.c
        src/ui/widgets/ui_lamp.c
        src/ui/widgets/ui_dial_band_forester.c
        src/ui/widgets/ui_dial.c
        src/ui/ComControl/ui_gear.c
        src/ui/ComControl/ui_mileage.c
        src/ui/ComControl/ui_range.c
        src/ui/ComControl/ui_info_row.c
        src/ui/ComControl/ui_clock.c
        src/ui/ComControl/ui_outside_temp.c
        src/ui/ComControl/ui_turn_signal.c
        src/ui/ComControl/ui_cruise.c
        src/ui/ComControl/ui_small_door.c
        src/ui/ComControl/ui_lamp_row.c
        src/ui/ComControl/ui_lamp_group.c
        src/ui/PageModel/page_violet_twin.c
        src/ui/PageModel/page_itinerary.c
        src/ui/PageModel/page_tire.c
        src/ui/PageModel/page_chassis.c
        src/ui/PageModel/page_4i.c
        src/ui/PageModel/page_short_term.c
        src/ui/PageModel/page_instant_fuel.c
        src/ui/PageModel/page_instant_fuel.c
        src/ui/PageModel/page_eco.c
        src/ui/PageModel/page_music.c
        src/ui/PageModel/page_connect.c
        src/ui/PageModel/page_general12.c
        src/ui/PageModel/general_cluster.c
        src/ui/PageModel/page_general13.c
        src/ui/PageModel/page_general1.c
        src/ui/overlays/ov_door.c
        src/ui/overlays/ov_tire.c
        src/ui/overlays/ov_radar.c
        src/ui/overlays/ov_cruise.c
        src/ui/overlays/ov_tips.c
        src/ui/overlays/ui_upgrade_popup.c
        src/ui/settings/ui_settings_page.c
        src/ui/settings/ui_settings_language.c
        src/ui/settings/ui_settings_menu.c
        src/ui/settings/ui_settings_text.c
    )
    target_include_directories(carmw_ui PUBLIC src)
    target_link_libraries(carmw_ui PUBLIC carmw lvgl::lvgl)
    target_compile_options(carmw_ui PRIVATE ${CARMW_WARN_FLAGS})
    target_compile_definitions(carmw_ui PUBLIC "CARMW_PLATFORM_${CARMW_PLATFORM}=1")

    if(CARMW_PLATFORM STREQUAL "BOARD")
        enable_language(ASM)
        include(tools/embed_assets.cmake)
        target_compile_definitions(carmw PUBLIC CARMW_EMBED_ASSETS=1)
    endif()

    # PC 专用离屏截图（ui_png 写 PNG + ui_snapshot 重绘屏幕），用于 D1 视觉对比
    if(CARMW_PLATFORM STREQUAL "PC")
        find_package(ZLIB REQUIRED)
        target_sources(carmw_ui PRIVATE src/ui/ui_png.c src/ui/ui_snapshot.c)
        target_link_libraries(carmw_ui PUBLIC ZLIB::ZLIB)
    endif()

    if(CARMW_BUILD_TESTS AND NOT CMAKE_CROSSCOMPILING)
        # Older component tests exercise the retired Forester dial widgets directly.
        target_sources(carmw_ui PRIVATE
            src/ui/SpeedDial/speed_forester1.c
            src/ui/RotationDial/rotate_forester1.c
            src/ui/widgets/ui_tick.c
            src/ui/FuelTank/fuel_forester1.c
        )

        add_executable(carmw_assets_tests tests/test_assets.c)
        target_link_libraries(carmw_assets_tests PRIVATE carmw_ui)
        target_compile_options(carmw_assets_tests PRIVATE ${CARMW_WARN_FLAGS})
        add_test(NAME carmw_assets COMMAND carmw_assets_tests)
        if(CARMW_PLATFORM STREQUAL "PC")
            set_tests_properties(carmw_assets PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
        endif()

        add_executable(carmw_display_tests tests/test_display.c)
        target_link_libraries(carmw_display_tests PRIVATE carmw_ui)
        target_compile_options(carmw_display_tests PRIVATE ${CARMW_WARN_FLAGS})
        add_test(NAME carmw_display COMMAND carmw_display_tests)

        add_executable(carmw_upgrade_ui_tests tests/test_upgrade_ui.c)
        target_link_libraries(carmw_upgrade_ui_tests PRIVATE carmw_ui)
        target_compile_options(carmw_upgrade_ui_tests PRIVATE ${CARMW_WARN_FLAGS})
        add_test(NAME carmw_upgrade_ui COMMAND carmw_upgrade_ui_tests)
        set_tests_properties(carmw_upgrade_ui PROPERTIES
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")

        add_executable(carmw_i18n_tests tests/test_i18n.c)
        target_link_libraries(carmw_i18n_tests PRIVATE carmw_ui)
        target_compile_options(carmw_i18n_tests PRIVATE ${CARMW_WARN_FLAGS})
        add_test(NAME carmw_i18n COMMAND carmw_i18n_tests)

        add_executable(carmw_boot_logo_ui_tests tests/test_boot_logo_ui.c)
        target_link_libraries(carmw_boot_logo_ui_tests PRIVATE carmw_ui)
        target_compile_options(carmw_boot_logo_ui_tests PRIVATE ${CARMW_WARN_FLAGS})
        add_test(NAME carmw_boot_logo_ui COMMAND carmw_boot_logo_ui_tests)
        set_tests_properties(carmw_boot_logo_ui PROPERTIES
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")

        add_executable(carmw_font_tests tests/test_fonts.c)
        target_link_libraries(carmw_font_tests PRIVATE carmw_ui)
        target_compile_options(carmw_font_tests PRIVATE ${CARMW_WARN_FLAGS})
        add_test(NAME carmw_fonts COMMAND carmw_font_tests)
        set_tests_properties(carmw_fonts PROPERTIES
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")

        add_executable(carmw_settings_perf_tests tests/test_settings_perf.c)
        target_link_libraries(carmw_settings_perf_tests PRIVATE carmw_ui)
        target_compile_options(carmw_settings_perf_tests PRIVATE ${CARMW_WARN_FLAGS})
        add_test(NAME carmw_settings_perf COMMAND carmw_settings_perf_tests)
        set_tests_properties(carmw_settings_perf PROPERTIES
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")

        add_executable(carmw_overlay_tests tests/test_overlays.c)
        target_link_libraries(carmw_overlay_tests PRIVATE carmw_ui)
        target_compile_options(carmw_overlay_tests PRIVATE ${CARMW_WARN_FLAGS})
        add_test(NAME carmw_overlays COMMAND carmw_overlay_tests)
        set_tests_properties(carmw_overlays PROPERTIES
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")

        add_executable(carmw_turn_signal_tests tests/test_turn_signal.c)
        target_link_libraries(carmw_turn_signal_tests PRIVATE carmw_ui)
        target_compile_options(carmw_turn_signal_tests PRIVATE ${CARMW_WARN_FLAGS})
        add_test(NAME carmw_turn_signal COMMAND carmw_turn_signal_tests)
        set_tests_properties(carmw_turn_signal PROPERTIES
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")

        add_executable(carmw_general13_tests tests/test_general13.c)
        target_link_libraries(carmw_general13_tests PRIVATE carmw_ui)
        target_compile_options(carmw_general13_tests PRIVATE ${CARMW_WARN_FLAGS})
        add_test(NAME carmw_general13 COMMAND carmw_general13_tests)
        set_tests_properties(carmw_general13 PROPERTIES
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")

        add_executable(carmw_dial_tests tests/test_dial.c)
        target_link_libraries(carmw_dial_tests PRIVATE carmw_ui)
        target_compile_options(carmw_dial_tests PRIVATE ${CARMW_WARN_FLAGS})
        add_test(NAME carmw_dial COMMAND carmw_dial_tests)
        set_tests_properties(carmw_dial PROPERTIES
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")

        add_executable(carmw_steering_key_tests tests/test_steering_key.c)
        target_link_libraries(carmw_steering_key_tests PRIVATE carmw_ui)
        target_compile_options(carmw_steering_key_tests PRIVATE ${CARMW_WARN_FLAGS})
        add_test(NAME carmw_steering_key COMMAND carmw_steering_key_tests)
        set_tests_properties(carmw_steering_key PROPERTIES
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")

        # ctest -L cluster 可单独验证三套仪表的显示、切换、按键和遮挡。
        add_test(NAME carmw_cluster_overlays COMMAND carmw_overlay_tests --cluster)
        add_test(NAME carmw_cluster_keys COMMAND carmw_steering_key_tests --cluster)
        set_tests_properties(carmw_cluster_overlays carmw_cluster_keys PROPERTIES
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
        set_tests_properties(carmw_cluster_overlays carmw_cluster_keys carmw_general13
            carmw_turn_signal carmw_dial PROPERTIES LABELS cluster)
    endif()

    add_executable(carmw_ui_demo main.c src/demo_controls.c)
    target_include_directories(carmw_ui_demo PRIVATE src)
    target_link_libraries(carmw_ui_demo PRIVATE carmw_ui)
    target_compile_options(carmw_ui_demo PRIVATE ${CARMW_WARN_FLAGS})
    set_target_properties(carmw_ui_demo PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
endif()
