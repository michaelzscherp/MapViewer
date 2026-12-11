# Shader layout:
#   shaders/*.slang      shader programs with entry points -> compiled to .spv
#   shaders/lib/*.slang  Slang modules, only used via `import` (not compiled alone)

file(GLOB SHADER_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*.slang")

add_slang_shaders(mapcreator_shaders
    SOURCES      ${SHADER_SOURCES}
    OUTPUT_DIR   "${CMAKE_BINARY_DIR}/shaders"
    INCLUDE_DIRS "${CMAKE_CURRENT_SOURCE_DIR}/lib"
)
