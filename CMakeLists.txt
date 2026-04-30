# The following lines of boilerplate have to be in your project's
# CMakeLists in this exact order for cmake to work correctly
cmake_minimum_required(VERSION 3.16)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
# "Trim" the build. Include the minimal set of components, main, and anything it depends on.
idf_build_set_property(MINIMAL_BUILD ON)
project(numerin)

set(GIF_FRAME_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/gif_frames")
set(GIF_SPIFFS_BUILD_DIR "${CMAKE_BINARY_DIR}/gif_frames_spiffs")
set(GIF_SPIFFS_MAX_FRAMES 32)

file(MAKE_DIRECTORY "${GIF_SPIFFS_BUILD_DIR}")

add_custom_target(prepare_gif_spiffs_frames
    COMMAND ${CMAKE_COMMAND}
        -DSOURCE_DIR=${GIF_FRAME_SOURCE_DIR}
        -DOUTPUT_DIR=${GIF_SPIFFS_BUILD_DIR}
        -DMAX_FRAMES=${GIF_SPIFFS_MAX_FRAMES}
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tools/prepare_spiffs_frames.cmake
    COMMENT "Preparing GIF frames for SPIFFS"
    VERBATIM
)

spiffs_create_partition_image(storage "${GIF_SPIFFS_BUILD_DIR}" FLASH_IN_PROJECT)
add_dependencies(spiffs_storage_bin prepare_gif_spiffs_frames)
