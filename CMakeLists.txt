cmake_minimum_required(VERSION 3.25)

project(MapCreator
    VERSION 0.1.0
    DESCRIPTION "Layered geodata visualization with Qt and Vulkan"
    LANGUAGES CXX
)

# --- Global settings ---------------------------------------------------------

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# compile_commands.json for clangd / VS Code IntelliSense
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

# --- Dependencies ------------------------------------------------------------

# Uses the SDK pointed to by $VULKAN_SDK (headers + loader)
find_package(Vulkan 1.4 REQUIRED)

# GDAL: geodata I/O, only used by mapcreator_data
find_package(GDAL CONFIG REQUIRED)

# Qt: only used by mapcreator_core and the app, never by base/vk.
# AUTOMOC/UIC/RCC are therefore enabled per target, not globally.
find_package(Qt6 REQUIRED COMPONENTS Widgets Gui Network)

include(CompilerWarnings)
include(SlangShaders)

# --- Targets -----------------------------------------------------------------

add_subdirectory(src)      # mapcreator_base, mapcreator_vk, mapcreator_core
add_subdirectory(shaders)  # mapcreator_shaders (SPIR-V)

add_executable(MapCreator src/app/main.cpp)
target_link_libraries(MapCreator PRIVATE mapcreator_core)
set_target_properties(MapCreator PROPERTIES AUTOMOC ON AUTOUIC ON AUTORCC ON)
mapcreator_set_warnings(MapCreator)

# Shaders are loaded at runtime from <exe dir>/shaders
add_dependencies(MapCreator mapcreator_shaders)

# --- Installation ------------------------------------------------------------

install(TARGETS MapCreator
    RUNTIME DESTINATION bin
    BUNDLE DESTINATION .
)
