# What the programs and Switch2Sessions share.
add_library(Switch2Common STATIC
    include/switch2/common/console.h
    include/switch2/common/errors.h
    include/switch2/common/fine_timer.h
    include/switch2/common/selection.h
    include/switch2/common/stoppable_wait.h
    src/console.cpp
    src/errors.cpp
    src/fine_timer.cpp
    src/selection.cpp
    src/stoppable_wait.cpp)
target_include_directories(Switch2Common PUBLIC include)
target_link_libraries(Switch2Common PUBLIC Switch2Bluetooth PRIVATE winmm)
switch2_configure_target(Switch2Common)
