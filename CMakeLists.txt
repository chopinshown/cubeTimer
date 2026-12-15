cmake_minimum_required(VERSION 3.22)
set(IDF_TARGET esp32s3)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(cube_timer)

idf_build_get_property(python PYTHON)
if(CONFIG_CUBE_TIMER_FOUR_ELECTRODES)
    set(pad_option --four-pads)
endif()
add_custom_target(ota_package ALL
    COMMAND "${python}" "${CMAKE_SOURCE_DIR}/tools/ota.py" pack
            "${CMAKE_BINARY_DIR}/cube_timer.bin" "${CMAKE_BINARY_DIR}/cube_timer.ota" ${pad_option}
    DEPENDS gen_project_binary
    VERBATIM)
