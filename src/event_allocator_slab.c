/*
 * C
 *
 * Copyright 2026 MicroEJ Corp. All rights reserved.
 * Use of this source code is governed by a BSD-style license that can be found with this software.
 *
 * Build: 7E4D1F7C
 */

/**
 * @file
 * @brief Default implementation of event_allocator.h over the slab of AbstractionLayer-Core. It is
 * compiled when LLEVENT_USE_DEFAULT_ALLOCATOR is 1, see event_configuration.h.
 * @author MicroEJ Developer Team
 * @version 2.0.0
 */

// -----------------------------------------------------------------------------
// Includes
// -----------------------------------------------------------------------------

#include <stddef.h>

#include "event_allocator.h"
#include "event_configuration.h"
#include "veeport_slab.h"

#if (1 == LLEVENT_USE_DEFAULT_ALLOCATOR)

// -----------------------------------------------------------------------------
// Macros and Defines
// -----------------------------------------------------------------------------

#ifndef LLEVENT_EXTENDED_EVENT_MAX_SIZE
#error \
	"Define LLEVENT_EXTENDED_EVENT_MAX_SIZE in veeport_configuration.h: the largest payload, in bytes, of an extended event"
#endif // LLEVENT_EXTENDED_EVENT_MAX_SIZE

/**
 * Size of the header word that starts each block, see LLEVENT_impl.c.
 */
#define EXTENDED_EVENT_HEADER_SIZE ((size_t)4U)

/**
 * Size of a block: the header word of an extended event, then its largest payload.
 */
#define EXTENDED_EVENT_BLOCK_SIZE (EXTENDED_EVENT_HEADER_SIZE + (LLEVENT_EXTENDED_EVENT_MAX_SIZE))

/**
 * Alignment of the blocks: the alignment of the header word, so that the address of a block is even,
 * as the event queue requires.
 */
#define EXTENDED_EVENT_BLOCK_ALIGNMENT (4U)

// -----------------------------------------------------------------------------
// Private global variables
// -----------------------------------------------------------------------------

/**
 * The blocks of the extended events.
 */
// Before C11, the static assertion of the slab declares a function that is invalid when the condition is false.
// cppcheck-suppress [misra-c2012-17.3]: false positive, Cppcheck reads that declaration as a function call.
VEEPORT_SLAB_DEFINE(g_extended_event_slab, EXTENDED_EVENT_BLOCK_SIZE, LLEVENT_EXTENDED_EVENT_BLOCK_COUNT,
                    EXTENDED_EVENT_BLOCK_ALIGNMENT);

// -----------------------------------------------------------------------------
// Public function definition
// -----------------------------------------------------------------------------

void llevent_extended_event_init(void) {
	VEEPORT_SLAB_INIT(&g_extended_event_slab);
}

void *llevent_extended_event_malloc(size_t size) {
	void *block = NULL;

	// The slab hands out one block size, so it refuses a larger request: this bounds the payload of an
	// extended event.
	if (size <= EXTENDED_EVENT_BLOCK_SIZE) {
		block = VEEPORT_SLAB_ALLOC(&g_extended_event_slab);
	}

	return block;
}

void llevent_extended_event_free(void *ptr) {
	VEEPORT_SLAB_FREE(&g_extended_event_slab, ptr);
}

#endif // LLEVENT_USE_DEFAULT_ALLOCATOR
