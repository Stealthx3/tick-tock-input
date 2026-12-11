# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later

# Checks the installed package from outside: run by CI after `cmake --install`.
cmake_minimum_required(VERSION 3.24)
project(TickTockInputConsumer LANGUAGES CXX)
# The installed headers must build under the strict string casts as well.
add_compile_definitions(QT_NO_CAST_FROM_ASCII QT_NO_CAST_TO_ASCII QT_NO_URL_CAST_FROM_STRING)
find_package(TickTockInput 0.1 REQUIRED)
add_executable(consumer main.cpp)
target_link_libraries(consumer PRIVATE TickTock::InputCore)
