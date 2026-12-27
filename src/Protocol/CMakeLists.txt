# Hardware-independent: this library must not depend on Windows APIs.
add_library(Switch2Protocol STATIC
    include/switch2/protocol/advertisement.h
    include/switch2/protocol/command.h
    include/switch2/protocol/controller_data.h
    include/switch2/protocol/format_bytes.h
    include/switch2/protocol/headset_audio.h
    include/switch2/protocol/input_report.h
    include/switch2/protocol/memory_map.h
    include/switch2/protocol/motion_calibration.h
    include/switch2/protocol/pairing.h
    include/switch2/protocol/rumble.h
    include/switch2/protocol/stick_calibration.h
    src/advertisement.cpp
    src/byte_reader.h
    src/command.cpp
    src/controller_data.cpp
    src/format_bytes.cpp
    src/headset_audio.cpp
    src/input_report.cpp
    src/memory_read.cpp
    src/memory_read.h
    src/motion_calibration.cpp
    src/pairing.cpp
    src/rumble.cpp
    src/stick_calibration.cpp)
target_include_directories(Switch2Protocol PUBLIC include)
switch2_configure_target(Switch2Protocol)
