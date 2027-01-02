cmake_minimum_required(VERSION 3.16)
# Veröffentlichte Versionen bekommen ihren Namen von GitHub Actions, alle anderen aus git describe
if(DEFINED ENV{SATINOS_VERSION})
    set(PROJECT_VER "$ENV{SATINOS_VERSION}")
endif()
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
# Der PC schließt jede USB-Übertragung mit einem kurzen Paket ab. Damit nimmt TinyUSB viele Pakete auf einmal entgegen.
idf_build_set_property(COMPILE_DEFINITIONS "CFG_TUD_VENDOR_RX_NEED_ZLP=1" APPEND)
# Nur bauen, was main wirklich braucht
set(COMPONENTS main)
project(satinos)
