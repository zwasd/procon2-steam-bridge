# Everything that can be tested without a window.
add_library(Switch2TraySupport STATIC
    controller_text.cpp
    controller_text.h
    panel_layout.cpp
    panel_layout.h
    startup.cpp
    startup.h
    tray_menu.cpp
    tray_menu.h
    tray_picture.cpp
    tray_picture.h)
target_include_directories(Switch2TraySupport PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(Switch2TraySupport PUBLIC Switch2SessionSupport PRIVATE advapi32)
switch2_configure_target(Switch2TraySupport)

# Without a console window.
configure_file(program.rc.in program.rc @ONLY)
add_executable(ProCon2SteamBridge WIN32
    "${CMAKE_CURRENT_BINARY_DIR}/program.rc"
    notification.cpp
    notification.h
    panel_theme.cpp
    panel_theme.h
    single_instance.cpp
    single_instance.h
    tray.cpp
    tray.h
    tray_main.cpp
    tray_panel.cpp
    tray_panel.h
    tray_panel_drawing.cpp
    tray_panel_impl.h
    tray_panel_input.cpp)
target_link_libraries(ProCon2SteamBridge PRIVATE
    Switch2Sessions Switch2TraySupport comctl32 d2d1 dwmapi dwrite gdi32 shell32 user32)
switch2_configure_target(ProCon2SteamBridge)
