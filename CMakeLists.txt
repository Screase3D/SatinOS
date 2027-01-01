cmake_minimum_required(VERSION 3.16)
# Veröffentlichte Versionen bekommen ihren Namen von GitHub Actions, alle anderen aus git describe
if(DEFINED ENV{SATINOS_VERSION})
    set(PROJECT_VER "$ENV{SATINOS_VERSION}")
endif()
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
# Nur bauen, was main wirklich braucht
set(COMPONENTS main)
project(satinos)
