# Hardware-independent: this library must not depend on Windows APIs.
add_library(Switch2Protocol STATIC
    include/switch2/protocol/advertisement.h
    src/advertisement.cpp)
target_include_directories(Switch2Protocol PUBLIC include)
switch2_configure_target(Switch2Protocol)
