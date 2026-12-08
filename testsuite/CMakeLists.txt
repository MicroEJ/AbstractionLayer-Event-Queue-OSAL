# CMake
#
# Copyright 2026 MicroEJ Corp. All rights reserved.
# Use of this source code is governed by a BSD-style license that can be found with this software.
# Build: 7E4D1F7C

# Adds the native methods of the Event Queue testsuite to the CMake target named by the target
# variable. The VEE Port sets target, then includes this file. The VEE Port also defines
# EVENT_TESTS_OFFER_TASK_PRIORITY, see the README of this component.

include_guard()

if(NOT DEFINED target)
	message(FATAL_ERROR "Set the target variable to the CMake target of the VEE Port before including this file.")
endif()

target_sources(${target} PRIVATE ${CMAKE_CURRENT_LIST_DIR}/src/EventQueueTestsuiteNatives_impl.c)

target_include_directories(${target} PRIVATE ${CMAKE_CURRENT_LIST_DIR}/inc)
