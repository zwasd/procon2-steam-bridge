add_library(Switch2Bluetooth STATIC
    include/switch2/bluetooth/connection.h
    include/switch2/bluetooth/controller_commands.h
    include/switch2/bluetooth/gatt_info.h
    include/switch2/bluetooth/link_monitor.h
    include/switch2/bluetooth/pairing_crypto.h
    include/switch2/bluetooth/scanner.h
    include/switch2/bluetooth/types.h
    src/command_channel.cpp
    src/command_channel.h
    src/connection.cpp
    src/controller_commands.cpp
    src/gatt_listing.cpp
    src/gatt_listing.h
    src/gatt_support.cpp
    src/gatt_support.h
    src/link_monitor.cpp
    src/pairing_crypto.cpp
    src/pro_report.cpp
    src/pro_report.h
    src/scanner.cpp
    src/sound_output.cpp
    src/sound_output.h
    src/types.cpp
    src/winrt_support.h)
target_include_directories(Switch2Bluetooth PUBLIC include)
target_link_libraries(Switch2Bluetooth PUBLIC Switch2Protocol PRIVATE bcrypt windowsapp)
switch2_configure_target(Switch2Bluetooth)
