# Shared compile settings for the project's own targets.
# Third-party targets (raylib) keep their own settings.
function(game_configure_target target)
    if (MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endfunction()
