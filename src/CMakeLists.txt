# Library layering (each target only sees what it links):
#
#   mapcreator_base   src/base/   Qt-free utilities (logging, ...)
#   mapcreator_vk     src/vk/     Qt-free Vulkan abstraction   -> base, Vulkan
#   mapcreator_geo    src/geo/    Qt-free projections, tiles   -> base
#   mapcreator_data   src/data/   Qt-free geodata I/O          -> base, geo, GDAL
#   mapcreator_core   src/*       rendering, layers, UI        -> vk, geo, data, Qt
#
# Sources are collected by glob; CONFIGURE_DEPENDS re-checks the glob on every
# build, so new files are picked up without touching this file.

# Helper: all .cpp/.h below a directory
function(mapcreator_glob_sources OUT_VAR DIR)
    file(GLOB_RECURSE _files CONFIGURE_DEPENDS
        "${DIR}/*.cpp"
        "${DIR}/*.h"
    )
    set(${OUT_VAR} ${_files} PARENT_SCOPE)
endfunction()

# --- base: header-only for now (INTERFACE). Switch to STATIC once it gets .cpp files.
add_library(mapcreator_base INTERFACE)
target_include_directories(mapcreator_base INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})

# --- vk -----------------------------------------------------------------------
mapcreator_glob_sources(VK_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/vk")
add_library(mapcreator_vk STATIC ${VK_SOURCES})
target_include_directories(mapcreator_vk PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(mapcreator_vk PUBLIC mapcreator_base Vulkan::Vulkan)
mapcreator_set_warnings(mapcreator_vk)

# --- geo: pure math (projections, tile pyramids) --------------------------------
mapcreator_glob_sources(GEO_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/geo")
add_library(mapcreator_geo STATIC ${GEO_SOURCES})
target_include_directories(mapcreator_geo PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(mapcreator_geo PUBLIC mapcreator_base)
mapcreator_set_warnings(mapcreator_geo)

# --- data -----------------------------------------------------------------------
mapcreator_glob_sources(DATA_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/data")
add_library(mapcreator_data STATIC ${DATA_SOURCES})
target_include_directories(mapcreator_data PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
# PRIVATE: GDAL types don't appear in data/ headers, so users needn't see GDAL.
target_link_libraries(mapcreator_data PUBLIC mapcreator_base mapcreator_geo PRIVATE GDAL::GDAL)
mapcreator_set_warnings(mapcreator_data)

# --- core: everything else except base/, vk/, geo/, data/ and the app entry point ----
mapcreator_glob_sources(CORE_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}")
list(FILTER CORE_SOURCES EXCLUDE REGEX "/src/(base|vk|geo|data)/")
list(FILTER CORE_SOURCES EXCLUDE REGEX "/src/app/main\\.cpp$")

add_library(mapcreator_core STATIC ${CORE_SOURCES})
target_include_directories(mapcreator_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(mapcreator_core PUBLIC mapcreator_vk mapcreator_geo mapcreator_data Qt6::Widgets Qt6::Gui Qt6::Network)
set_target_properties(mapcreator_core PROPERTIES AUTOMOC ON AUTOUIC ON AUTORCC ON)
mapcreator_set_warnings(mapcreator_core)
