# Hardware-independent: this library must not depend on Windows APIs.
add_library(Switch2Protocol STATIC
    include/switch2/protocol/advertisement.h
    include/switch2/protocol/command.h
    include/switch2/protocol/input_report.h
    src/advertisement.cpp
    src/byte_reader.h
    src/command.cpp
    src/input_report.cpp)
target_include_directories(Switch2Protocol PUBLIC include)
switch2_configure_target(Switch2Protocol)
