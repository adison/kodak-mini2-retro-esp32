# Experiment 009: ESP32-S31 SPP probe for the Kodak Mini 2 Retro (P210R).
cmake_minimum_required(VERSION 3.22)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
idf_build_set_property(MINIMAL_BUILD ON)
project(p210r_spp_probe)
