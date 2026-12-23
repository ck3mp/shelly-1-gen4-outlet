cmake_minimum_required(VERSION 3.16)

if(NOT DEFINED ENV{ESP_MATTER_PATH})
    message(FATAL_ERROR "ESP_MATTER_PATH is not set. Build in the container, see docs/BUILDING.md")
endif()
set(ESP_MATTER_PATH $ENV{ESP_MATTER_PATH})
set(MATTER_SDK_PATH ${ESP_MATTER_PATH}/connectedhomeip/connectedhomeip)

# The version, from the same header as the firmware takes it from.
set(version_header "${CMAKE_CURRENT_LIST_DIR}/main/CHIPProjectConfig.h")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${version_header}")
file(READ "${version_header}" version_text)
if(NOT version_text MATCHES "SOFTWARE_VERSION +(0x[0-9a-fA-F]+)")
    message(FATAL_ERROR "No version number in ${version_header}")
endif()
math(EXPR version_number "${CMAKE_MATCH_1}")
if(NOT version_text MATCHES "SOFTWARE_VERSION_STRING +\"(([0-9]+)\\.([0-9]+)\\.([0-9]+)[-a-z]*)\"")
    message(FATAL_ERROR "No version string of the form X.Y.Z in ${version_header}")
endif()
set(PROJECT_VER "${CMAKE_MATCH_1}")
math(EXPR expected_number "(${CMAKE_MATCH_2} << 16) | (${CMAKE_MATCH_3} << 8) | ${CMAKE_MATCH_4}")
if(NOT version_number EQUAL expected_number)
    message(FATAL_ERROR "The version string and number in ${version_header} do not agree")
endif()

# The Shelly Gen4 devices have an ESP32-C6. Setting the target here means a
# plain `idf.py build` works, without `idf.py set-target` first.
if(IDF_TARGET AND NOT IDF_TARGET STREQUAL "esp32c6")
    message(FATAL_ERROR "This firmware only supports the esp32c6 target, not ${IDF_TARGET}")
endif()
set(IDF_TARGET "esp32c6")

# ESP-IDF only reads the defaults when it creates sdkconfig. Without this, an
# existing build keeps its old settings unnoticed, which include safety
# settings such as the task watchdog.
if(EXISTS "${CMAKE_SOURCE_DIR}/sdkconfig" AND
   "${CMAKE_SOURCE_DIR}/sdkconfig.defaults" IS_NEWER_THAN "${CMAKE_SOURCE_DIR}/sdkconfig")
    message(WARNING "sdkconfig.defaults has changed since this build was configured. "
                    "Run `idf.py set-target esp32c6` to apply it.")
endif()

include($ENV{IDF_PATH}/tools/cmake/project.cmake)

# Only the parts of ESP-Matter that a device needs.
set(EXTRA_COMPONENT_DIRS
    "${MATTER_SDK_PATH}/config/esp32/components"
    "${ESP_MATTER_PATH}/components/esp_matter"
    "${ESP_MATTER_PATH}/components/esp_matter_console")

project(shelly-1-gen4-outlet)

# The build options every ESP-Matter project uses.
idf_build_set_property(CXX_COMPILE_OPTIONS "-std=gnu++17;-Os;-DCHIP_HAVE_CONFIG_H;-Wno-overloaded-virtual" APPEND)
idf_build_set_property(C_COMPILE_OPTIONS "-Os" APPEND)
# For RISC-V chips, project_include.cmake sets -Wno-format, but does not clear
# various flags that depend on -Wformat
idf_build_set_property(COMPILE_OPTIONS "-Wno-format-nonliteral;-Wno-format-security" APPEND)
