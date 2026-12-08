/*
 * C
 *
 * Copyright 2023-2026 MicroEJ Corp. All rights reserved.
 * Use of this source code is governed by a BSD-style license that can be found with this software.
 *
 * Build: 7E4D1F7C
 */

#ifndef  EVENT_CONFIGURATION_H
#define  EVENT_CONFIGURATION_H

/**
 * @file
 * @brief LLEVENT configuration file for OSAL.
 * @author MicroEJ Developer Team
 * @version 2.0.0
 */

#include <stdlib.h>

/* Include VEE Port User configuration file */
#if defined __has_include
#if __has_include("veeport_configuration.h")
#include "veeport_configuration.h"
#endif // __has_include("veeport_configuration.h")
#else
#include "veeport_configuration.h"
#endif // defined __has_include

#include "veeport_logger.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Sets the max number of events, simple or extended, in the queue. Must be at least 1.
 *
 * A simple event takes only its queue item. An extended event also takes a block, sized to its
 * payload, from the allocator of event_allocator.h.
 */
#ifndef LLEVENT_QUEUE_SIZE
#define LLEVENT_QUEUE_SIZE (64U)
#endif // LLEVENT_QUEUE_SIZE

/**
 * @brief Selects how the event queue protects its initialized state and the ID of its thread: 0, the
 * default, for the section of its lock, see VEEPORT_LOCK_TYPE in veeport.h, 1 for the C11 atomics.
 *
 * Set it to 1 only when the compiler builds the abstraction layer as C11 with the atomics, and the
 * atomics on 32-bit integers are always lock-free: LLEVENT_impl.c fails to compile otherwise. Atomics
 * that take a lock give no advantage over the lock. The OSAL queue of the events takes its own lock,
 * see osal.h. To offer an event from an interrupt handler, the OSAL queue must accept a post from an
 * interrupt handler, and, when LLEVENT_USE_ATOMICS is 0, VEEPORT_LOCK_TYPE must map onto a primitive
 * an interrupt handler can take.
 */
#ifndef LLEVENT_USE_ATOMICS
#define LLEVENT_USE_ATOMICS (0)
#endif // LLEVENT_USE_ATOMICS

/**
 * @brief Selects the allocator of the extended events: 1, the default, for the implementation of
 * event_allocator.h over the slab of AbstractionLayer-Core in event_allocator_slab.c, 0 when the VEE
 * Port implements event_allocator.h.
 *
 * The slab reserves its blocks at build time, and allocates and releases a block in constant time.
 * An interrupt handler can offer an extended event when the VEEPORT_LOCK_* macros, or the
 * VEEPORT_SLAB_* macros, map onto a primitive that an interrupt handler can take.
 *
 * With the slab, define LLEVENT_EXTENDED_EVENT_MAX_SIZE in veeport_configuration.h. It has no
 * default: the build stops until the VEE Port defines it.
 */
#ifndef LLEVENT_USE_DEFAULT_ALLOCATOR
#define LLEVENT_USE_DEFAULT_ALLOCATOR (1)
#endif // LLEVENT_USE_DEFAULT_ALLOCATOR

/**
 * @brief Number of blocks of the slab of the extended events, see LLEVENT_USE_DEFAULT_ALLOCATOR.
 *
 * The queue holds up to LLEVENT_QUEUE_SIZE events, and the thread of the event queue holds one more
 * while it reads it. With fewer blocks, an offer can fail while the queue still has room.
 *
 * Each block takes 4 bytes, for the header of the event, then LLEVENT_EXTENDED_EVENT_MAX_SIZE bytes,
 * rounded up to a multiple of the size of a pointer. An offer with a larger payload fails.
 */
#ifndef LLEVENT_EXTENDED_EVENT_BLOCK_COUNT
#define LLEVENT_EXTENDED_EVENT_BLOCK_COUNT ((size_t)LLEVENT_QUEUE_SIZE + 1U)
#endif // LLEVENT_EXTENDED_EVENT_BLOCK_COUNT

/**
 * @brief Name of the log module shared by every source file of the Event Queue Abstraction Layer.
 *
 * Each source file that logs registers the module with VEEPORT_LOGGER_DEFINE_MODULE(). Override it
 * in veeport_configuration.h when the logger of the VEE Port takes another form, such as the
 * identifier of a Zephyr log module.
 */
#ifndef LLEVENT_LOG_MODULE_NAME
#define LLEVENT_LOG_MODULE_NAME "event-queue"
#endif

/**
 * @brief Verbosity of the Event Queue Abstraction Layer.
 *
 * Override it in veeport_configuration.h with one of VEEPORT_LOGGER_LEVEL_NONE, _ERR, _WRN, _INF
 * or _DBG, or with the level form of the logger of the VEE Port.
 */
#ifndef LLEVENT_LOG_LEVEL
#define LLEVENT_LOG_LEVEL (VEEPORT_LOGGER_LEVEL_ERR)
#endif

#ifdef __cplusplus
}
#endif

#endif // EVENT_CONFIGURATION_H
