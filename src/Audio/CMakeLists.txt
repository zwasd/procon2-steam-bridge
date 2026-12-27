# Sound from the PC, in the form that a controller's headphone jack needs.
add_library(Switch2Audio STATIC
    include/switch2/audio/headset_encoder.h
    include/switch2/audio/loopback_capture.h
    include/switch2/audio/sound_buffer.h
    include/switch2/audio/volume.h
    src/headset_encoder.cpp
    src/loopback_capture.cpp
    src/sound_buffer.cpp
    src/volume.cpp)
target_include_directories(Switch2Audio PUBLIC include)
target_link_libraries(Switch2Audio PUBLIC Switch2Protocol PRIVATE Opus::opus ole32 windowsapp)
switch2_configure_target(Switch2Audio)
