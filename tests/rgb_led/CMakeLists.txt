# Copyright (c) 2024 Jan Gnip
# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(test_rgb_led)

# The tests include src/rgb_led.c directly to reset its static state
target_include_directories(app PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../../src)
target_sources(app PRIVATE src/fake_led_strip.c)

if(CONFIG_TEST_LED_STRIP_INIT_FAIL)
  target_sources(app PRIVATE src/test_not_ready.c)
elseif(CONFIG_TEST_LED_SHELL)
  target_sources(app PRIVATE
    src/test_shell.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../../src/rgb_led.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../../src/rgb_led_shell.c
  )
else()
  target_sources(app PRIVATE src/test_rgb_led.c)
endif()
