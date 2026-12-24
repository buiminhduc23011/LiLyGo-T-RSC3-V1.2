cmake_minimum_required(VERSION 3.16)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(rsc3_gateway)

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
        "${CMAKE_BINARY_DIR}/rsc3_gateway.bin"
        "${CMAKE_BINARY_DIR}/DBI-Gateway-v${fw_version}.bin"
    DEPENDS gen_project_binary
    VERBATIM)
