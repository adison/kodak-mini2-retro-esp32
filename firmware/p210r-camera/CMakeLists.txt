# P210R camera printer: Mosaico SC101IOT camera -> preview -> touch to shoot ->
# touch to print on the Kodak Mini 2 Retro over SPP (connects only while printing).
cmake_minimum_required(VERSION 3.22)
set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/../components")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(p210r_camera)
