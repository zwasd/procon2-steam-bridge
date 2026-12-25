# Applies the project's warnings, hardening and analysis settings to one of our targets.
# Dependencies are deliberately left out.
function(switch2_configure_target target)
    target_compile_definitions(${target} PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_compile_options(${target} PRIVATE
        /W4 /WX /permissive- /sdl /utf-8 /EHsc /guard:cf
        /Zc:__cplusplus /Zc:preprocessor
        /external:anglebrackets /external:W0)
    target_link_options(${target} PRIVATE /guard:cf)

    if(SWITCH2_ENABLE_ANALYZE)
        target_compile_options(${target} PRIVATE /analyze /analyze:external-)
    endif()

    if(SWITCH2_CLANG_TIDY)
        # clang-tidy 22 does not know /std:c++23, so state the standard in clang's own form.
        # It also loses the exception setting from the command line unless /EHsc is repeated.
        set_target_properties(${target} PROPERTIES CXX_CLANG_TIDY
            "${SWITCH2_CLANG_TIDY};--quiet;--extra-arg=/clang:-std=c++23;--extra-arg=/EHsc")
    endif()
endfunction()
