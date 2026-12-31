# ble_thermometer: reads Xiaomi Bluetooth thermometers with IDF's own Bluetooth stack. It uses none of this repository's
# radio or modem code, so it does not include ../project.cmake.
cmake_minimum_required(VERSION 3.22)
set(ENV{IDF_COMPONENT_MANAGER} 0)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
idf_build_set_property(MINIMAL_BUILD ON)
# No home paths in the image.
idf_build_set_property(COMPILE_OPTIONS "-ffile-prefix-map=$ENV{IDF_PATH}=/IDF" APPEND)
idf_build_set_property(COMPILE_OPTIONS "-ffile-prefix-map=${CMAKE_CURRENT_LIST_DIR}=." APPEND)
project(ble_thermometer)
