# Applies the project's warnings, hardening and analysis settings to one of our targets.
# Dependencies are deliberately left out.
function(switch2_configure_target target)
    target_compile_definitions(${target} PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_compile_options(${target} PRIVATE
        "$<$<COMPILE_LANGUAGE:CXX>:/W4;/WX;/permissive-;/sdl;/utf-8;/EHsc>"
        "$<$<COMPILE_LANGUAGE:CXX>:/Zc:__cplusplus;/Zc:preprocessor>"
        "$<$<COMPILE_LANGUAGE:CXX>:/external:anglebrackets;/external:W0>")

    # Windows normally looks for DLLs in the program's own folder first. Someone could put a harmful
    # one there, for example in Downloads, so take them only from System32. The sanitizer's own DLL
    # is not in System32.
    get_target_property(type ${target} TYPE)
    if(type STREQUAL "EXECUTABLE" AND NOT SWITCH2_ENABLE_ASAN)
        target_link_options(${target} PRIVATE /DEPENDENTLOADFLAG:0x800)
    endif()

    if(SWITCH2_ENABLE_ANALYZE)
        target_compile_options(${target} PRIVATE
            "$<$<COMPILE_LANGUAGE:CXX>:/analyze;/analyze:external->")
    endif()

    if(SWITCH2_CLANG_TIDY)
        # clang-tidy 22 does not know /std:c++23, so state the standard in clang's own form.
        # It also loses the exception setting from the command line unless /EHsc is repeated.
        set_target_properties(${target} PROPERTIES CXX_CLANG_TIDY
            "${SWITCH2_CLANG_TIDY};--quiet;--extra-arg=/clang:-std=c++23;--extra-arg=/EHsc")

        # Check a file again when the rules change, not only when the code does.
        file(GLOB_RECURSE rules CONFIGURE_DEPENDS
            "${PROJECT_SOURCE_DIR}/src/.clang-tidy"
            "${PROJECT_SOURCE_DIR}/tests/.clang-tidy"
            "${PROJECT_SOURCE_DIR}/tools/.clang-tidy")
        get_target_property(sources ${target} SOURCES)
        set_property(SOURCE ${sources} APPEND PROPERTY
            OBJECT_DEPENDS "${PROJECT_SOURCE_DIR}/.clang-tidy;${rules}")
    endif()
endfunction()
