add_executable(Switch2Tests
    address_test.cpp
    advertisement_test.cpp
    attach_schedule_test.cpp
    battery_warning_test.cpp
    capture_test.cpp
    command_test.cpp
    controller_commands_test.cpp
    controller_data_test.cpp
    controller_list_test.cpp
    demo_input_test.cpp
    errors_test.cpp
    fuzz_corpus_test.cpp
    headset_audio_test.cpp
    input_report_test.cpp
    latest_input_test.cpp
    link_monitor_test.cpp
    motion_calibration_test.cpp
    motion_test.cpp
    options_test.cpp
    pairing_test.cpp
    panel_layout_test.cpp
    raw_input_queue_test.cpp
    report_schedule_test.cpp
    report_statistics_test.cpp
    rumble_test.cpp
    saved_controllers_test.cpp
    saved_volume_test.cpp
    selection_test.cpp
    server_options_test.cpp
    session_input_test.cpp
    session_status_test.cpp
    sound_file_test.cpp
    sound_test.cpp
    startup_test.cpp
    stick_calibration_test.cpp
    stoppable_wait_test.cpp
    tray_menu_test.cpp
    usbip_client_test.cpp
    usbip_session_test.cpp
    virtual_controller_test.cpp
    wanted_controllers_test.cpp)
target_link_libraries(Switch2Tests PRIVATE
    Opus::opus Switch2Audio Switch2Protocol Switch2Bluetooth Switch2ControllerCore Switch2DiagnosticSupport
    Switch2Emulation Switch2FuzzTargets Switch2Common Switch2SessionSupport Switch2TraySupport
    Switch2VirtualControllerSupport GTest::gmock_main)
switch2_configure_target(Switch2Tests)
target_compile_definitions(Switch2Tests PRIVATE
    SWITCH2_FUZZ_CORPUS="${PROJECT_SOURCE_DIR}/fuzz/corpus")
# GoogleTest's own macros compare constants, which /analyze reports as C6326.
target_compile_options(Switch2Tests PRIVATE /wd6326)
gtest_discover_tests(Switch2Tests)
