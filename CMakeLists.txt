cmake_minimum_required(VERSION 3.16)
set(BOARD_FILE "${CMAKE_SOURCE_DIR}/hardware.yaml" CACHE FILEPATH "Gateway hardware YAML")
if(NOT PYTHON)
    set(PYTHON python)
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${BOARD_FILE}" "${CMAKE_SOURCE_DIR}/setup.py")
execute_process(COMMAND "${PYTHON}" "${CMAKE_SOURCE_DIR}/setup.py" --configure "${BOARD_FILE}" "${CMAKE_BINARY_DIR}"
    RESULT_VARIABLE board_error)
if(board_error)
    message(FATAL_ERROR "Invalid hardware configuration")
endif()
include("${CMAKE_BINARY_DIR}/board.cmake")
set(SDKCONFIG_DEFAULTS "${CMAKE_SOURCE_DIR}/sdkconfig.defaults;${CMAKE_BINARY_DIR}/board.defaults")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(${BOARD_PROJECT})
if(NOT IDF_TARGET STREQUAL BOARD_TARGET)
    message(FATAL_ERROR "Board target mismatch. Use python setup.py --build ${BOARD_FILE}")
endif()

# ESP-IDF embeds version.txt in the application descriptor.
idf_build_get_property(fw_version PROJECT_VER)
if(NOT fw_version MATCHES "^(0|[1-9][0-9]*)[.](0|[1-9][0-9]*)[.](0|[1-9][0-9]*)$")
    message(FATAL_ERROR "Set version.txt to a release such as 1.2.3")
endif()
foreach(part IN ITEMS "${CMAKE_MATCH_1}" "${CMAKE_MATCH_2}" "${CMAKE_MATCH_3}")
    if(part GREATER 65535)
        message(FATAL_ERROR "Firmware version components must be in 0..65535")
    endif()
endforeach()
if(NOT CONFIG_PARTITION_TABLE_CUSTOM OR NOT CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE)
    message(FATAL_ERROR "Use partitions.csv and enable bootloader app rollback for OTA")
endif()
add_custom_target(ota_file ALL
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_BINARY_DIR}/${BOARD_PROJECT}.bin"
        "${CMAKE_BINARY_DIR}/DBI-Gateway-v${fw_version}.bin"
    DEPENDS gen_project_binary
    VERBATIM)
