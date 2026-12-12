cmake_minimum_required(VERSION 3.16)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
idf_build_set_property(MINIMAL_BUILD ON)
project(esp32_blind_relay)

if(NOT IDF_TARGET STREQUAL "esp32")
    message(FATAL_ERROR "Select the classic ESP32 target with idf.py set-target esp32")
endif()
