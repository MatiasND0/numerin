if(NOT DEFINED SOURCE_DIR OR NOT DEFINED OUTPUT_DIR OR NOT DEFINED MAX_FRAMES)
    message(FATAL_ERROR "SOURCE_DIR, OUTPUT_DIR and MAX_FRAMES are required")
endif()

if(NOT EXISTS "${SOURCE_DIR}")
    message(FATAL_ERROR "GIF frame source directory does not exist: ${SOURCE_DIR}")
endif()

file(GLOB frames RELATIVE "${SOURCE_DIR}" "${SOURCE_DIR}/frame_*.bin")
list(SORT frames)
list(LENGTH frames source_frame_count)

if(source_frame_count EQUAL 0)
    message(FATAL_ERROR "No GIF frames found in ${SOURCE_DIR}")
endif()

if(source_frame_count GREATER MAX_FRAMES)
    list(SUBLIST frames 0 ${MAX_FRAMES} frames)
endif()

file(REMOVE_RECURSE "${OUTPUT_DIR}")
file(MAKE_DIRECTORY "${OUTPUT_DIR}")

foreach(frame IN LISTS frames)
    configure_file("${SOURCE_DIR}/${frame}" "${OUTPUT_DIR}/${frame}" COPYONLY)
endforeach()

list(LENGTH frames copied_frame_count)
message(STATUS "Prepared ${copied_frame_count} GIF frame(s) for SPIFFS from ${SOURCE_DIR}")
