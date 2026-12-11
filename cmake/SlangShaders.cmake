# Compiles Slang shaders to SPIR-V at build time.
#
# add_slang_shaders(<target>
#     SOURCES     <file.slang>...   # files with [shader(...)] entry points
#     OUTPUT_DIR  <dir>             # where <name>.spv is written
#     INCLUDE_DIRS <dir>...         # search paths for `import` (Slang modules)
# )
#
# Each source becomes one <name>.spv containing *all* its entry points
# (e.g. vertexMain + fragmentMain). The pipeline picks them by name.
# slangc writes a depfile, so editing an imported module triggers a rebuild.

find_program(SLANGC_EXECUTABLE slangc
    HINTS "$ENV{VULKAN_SDK}/bin"
    REQUIRED
)
message(STATUS "slangc: ${SLANGC_EXECUTABLE}")

function(add_slang_shaders TARGET)
    cmake_parse_arguments(ARG "" "OUTPUT_DIR" "SOURCES;INCLUDE_DIRS" ${ARGN})

    set(_include_flags)
    foreach(_dir IN LISTS ARG_INCLUDE_DIRS)
        list(APPEND _include_flags -I "${_dir}")
    endforeach()

    set(_outputs)
    foreach(_src IN LISTS ARG_SOURCES)
        get_filename_component(_name "${_src}" NAME_WE)
        set(_spv "${ARG_OUTPUT_DIR}/${_name}.spv")

        add_custom_command(
            OUTPUT  "${_spv}"
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${ARG_OUTPUT_DIR}"
            COMMAND "${SLANGC_EXECUTABLE}" "${_src}"
                    -target spirv
                    -profile spirv_1_6        # SPIR-V version of Vulkan 1.3/1.4
                    ${_include_flags}
                    # Debug: no optimization + debug info (readable in RenderDoc)
                    "$<IF:$<CONFIG:Debug>,-O0,-O2>"
                    "$<$<CONFIG:Debug>:-g>"
                    -o "${_spv}"
                    -depfile "${_spv}.d"
            DEPENDS "${_src}"
            DEPFILE "${_spv}.d"
            COMMENT "Slang: ${_name}.slang -> ${_name}.spv"
            VERBATIM
            COMMAND_EXPAND_LISTS
        )
        list(APPEND _outputs "${_spv}")
    endforeach()

    add_custom_target(${TARGET} ALL DEPENDS ${_outputs} SOURCES ${ARG_SOURCES})
endfunction()
