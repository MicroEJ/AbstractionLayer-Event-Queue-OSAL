/*
 * C
 *
 * Copyright 2026 MicroEJ Corp. All rights reserved.
 * Use of this source code is governed by a BSD-style license that can be found with this software.
 *
 * Build: 7E4D1F7C
 */

#ifndef EVENT_ALLOCATOR_H
#define EVENT_ALLOCATOR_H

/**
 * @file
 * @brief Allocator of the extended events of the Event Queue Abstraction Layer.
 *
 * The event queue calls these functions. event_allocator_slab.c implements them over the slab of VEE
 * Port Essentials when LLEVENT_USE_DEFAULT_ALLOCATOR is 1, see event_configuration.h. Otherwise, the
 * VEE Port implements them. A block holds the 32-bit header word of an extended event, then its
 * payload.
 *
 * Producers offer events from several threads at the same time, so the allocation and the release
 * must be thread-safe. For a producer to offer an extended event from an interrupt handler, they must
 * also be safe there: a pool of fixed-size blocks that never waits, for example, not malloc().
 * @author MicroEJ Developer Team
 * @version 2.0.0
 */

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initializes the allocator. The event queue calls it when the application starts the event
 * queue, before any other call.
 */
void llevent_extended_event_init(void);

/**
 * @brief Allocates the block of an extended event.
 *
 * The address of the block must be even: the event queue tags a simple event with bit 0 of its queue
 * item, and rejects a block with an odd address.
 *
 * @param size the block size, in bytes: the header word of the event, then its payload.
 * @return the block, or NULL if no block is available. The offer of the event then fails.
 */
void *llevent_extended_event_malloc(size_t size);

/**
 * @brief Releases a block allocated by llevent_extended_event_malloc().
 *
 * @param ptr the block to release, never NULL.
 */
void llevent_extended_event_free(void *ptr);

#ifdef __cplusplus
}
#endif

#endif // EVENT_ALLOCATOR_H
