# The functions under test are part of every build, so that the unit tests can replay the corpus.
add_library(Switch2FuzzTargets STATIC
    bluetooth_replies.cpp
    bluetooth_reports.cpp
    saved_controllers.cpp
    require.h
    targets.h
    usbip_client.cpp)
target_include_directories(Switch2FuzzTargets PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(Switch2FuzzTargets PRIVATE Switch2Emulation Switch2VirtualControllerSupport)
switch2_configure_target(Switch2FuzzTargets)

if(SWITCH2_BUILD_FUZZERS)
    foreach(target BluetoothReplies BluetoothReports SavedControllers UsbipClient)
        add_executable(Fuzz${target} main.cpp)
        target_compile_definitions(Fuzz${target} PRIVATE SWITCH2_FUZZ_TARGET=${target})
        target_link_libraries(Fuzz${target} PRIVATE Switch2FuzzTargets)
        switch2_configure_target(Fuzz${target})
    endforeach()
endif()
