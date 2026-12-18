cmake_minimum_required(VERSION 3.16)

set(GAME "mafia-roles" CACHE STRING "Game to build: mafia-roles, brick-bounce, pulse-stop or tap-points")
set_property(CACHE GAME PROPERTY STRINGS mafia-roles brick-bounce pulse-stop tap-points)
if(NOT GAME STREQUAL "mafia-roles" AND NOT GAME STREQUAL "brick-bounce" AND NOT GAME STREQUAL "pulse-stop" AND NOT GAME STREQUAL "tap-points")
    message(FATAL_ERROR "GAME must be mafia-roles, brick-bounce, pulse-stop or tap-points")
endif()

set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/${GAME}/main")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
string(REPLACE "-" "_" GAME_PROJECT "${GAME}")
project(${GAME_PROJECT})
