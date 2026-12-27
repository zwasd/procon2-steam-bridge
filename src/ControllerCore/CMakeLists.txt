# Hardware-independent: the controller state shared between its source and its users.
add_library(Switch2ControllerCore STATIC
    include/switch2/core/controller_state.h
    include/switch2/core/latest_input.h
    include/switch2/core/latest_rumble.h
    include/switch2/core/motion_tracker.h
    include/switch2/core/raw_input_queue.h
    src/latest_input.cpp
    src/latest_rumble.cpp
    src/motion_tracker.cpp
    src/raw_input_queue.cpp)
target_include_directories(Switch2ControllerCore PUBLIC include)
target_link_libraries(Switch2ControllerCore PUBLIC Switch2Protocol)
switch2_configure_target(Switch2ControllerCore)
