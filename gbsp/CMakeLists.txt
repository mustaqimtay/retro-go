cmake_minimum_required(VERSION 3.16)
set(COMPONENTS main retro-go gpsp xjit)
set(RG_ENABLE_NETWORKING 0)
if(NOT RG_BUILD_TARGET MATCHES "^RG_TARGET_ESP32_S3_DEVKIT_ST7789(_V2|_V3)?$")
    message(FATAL_ERROR "gbsp requires an ST7789 microSD target")
endif()
set(SDKCONFIG_DEFAULTS "${CMAKE_CURRENT_LIST_DIR}/sdkconfig.defaults")
include(../base.cmake)
project(gbsp)
if(NOT IDF_TARGET STREQUAL "esp32s3" OR IDF_VERSION_MAJOR LESS 5)
    message(FATAL_ERROR "gbsp requires the ESP32-S3 IDF 5 toolchain")
endif()
idf_component_get_property(rg retro-go COMPONENT_LIB)
target_compile_definitions(${rg} PRIVATE RG_GBA_APP=1)

# IDF normally assigns the current image to the first bootable app (launcher).
# Keep the generated metadata accurate, including for the virtual test board.
partition_table_get_partition_info(gba_offset "--partition-name gbsp" "offset")
if(NOT gba_offset STREQUAL "0x5f0000")
    message(FATAL_ERROR "Unexpected SD partition layout")
endif()
foreach(target flash app-flash)
    foreach(prop IMAGES FLASH_ENTRY FLASH_FILE)
        get_property(entries TARGET ${target} PROPERTY ${prop})
        string(REPLACE "0x10000" "${gba_offset}" entries "${entries}")
        set_property(TARGET ${target} PROPERTY ${prop} "${entries}")
    endforeach()
endforeach()
# Installation requires a board-specific migration. Never flash a standalone
# image/table over a launcher, rollback slot or internal FAT volume.
add_custom_target(gbsp_build_only
    COMMAND ${CMAKE_COMMAND} -E echo "Build only. See gbsp/README.md."
    COMMAND ${CMAKE_COMMAND} -E false)
foreach(target flash app-flash partition-table-flash)
    add_dependencies(${target} gbsp_build_only)
endforeach()
