cmake_minimum_required(VERSION 3.16)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
# Nur bauen, was main wirklich braucht
set(COMPONENTS main)
project(satinos)
