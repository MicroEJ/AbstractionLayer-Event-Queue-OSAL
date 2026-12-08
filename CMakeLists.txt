# CMake
#
# Copyright 2026 MicroEJ Corp. All rights reserved.
# Use of this source code is governed by a BSD-style license that can be found with this software.
# Build: 7E4D1F7C

# Adds the LLEVENT implementation to the CMake target named by the target variable. The VEE Port
# sets target, then includes this file.

include_guard()

if(NOT DEFINED target)
	message(FATAL_ERROR "Set the target variable to the CMake target of the VEE Port before including this file.")
endif()

# event_allocator_slab.c defines nothing when LLEVENT_USE_DEFAULT_ALLOCATOR is 0, so it is always added.
target_sources(${target} PRIVATE
	${CMAKE_CURRENT_LIST_DIR}/src/LLEVENT.c
	${CMAKE_CURRENT_LIST_DIR}/src/LLEVENT_impl.c
	${CMAKE_CURRENT_LIST_DIR}/src/event_allocator_slab.c
)

target_include_directories(${target} PRIVATE ${CMAKE_CURRENT_LIST_DIR}/inc)
