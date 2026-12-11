# mapcreator_set_warnings(<target>)
# Applies the project's warning flags to a target (PRIVATE: not propagated).
function(mapcreator_set_warnings TARGET)
    if(MSVC)
        target_compile_options(${TARGET} PRIVATE /W4)
    else()
        # -Wno-missing-field-initializers: Vulkan structs are filled with
        # designated initializers ({.sType = ..., .pNext = ...}); omitted
        # members are zero-initialized by the language, which is the intended
        # default in Vulkan. GCC would warn for every such struct.
        target_compile_options(${TARGET} PRIVATE
            -Wall -Wextra -Wpedantic
            -Wno-missing-field-initializers
        )
    endif()
endfunction()
