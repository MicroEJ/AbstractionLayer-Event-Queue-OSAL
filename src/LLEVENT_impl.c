/*
 * C
 *
 * Copyright 2023-2026 MicroEJ Corp. All rights reserved.
 * Use of this source code is governed by a BSD-style license that can be found with this software.
 *
 * Build: 7E4D1F7C
 */

/**
 * @file
 * @brief LLEVENT implementation over the OSAL queue of osal.h. Extended events are
 * allocated with the functions of event_allocator.h, which the VEE Port implements.
 * @author MicroEJ Developer Team
 * @version 2.0.0
 *
 * @section llevent_data_format Data format
 *
 * @subsection llevent_java_format Format exposed to Java
 *
 * Java receives each event as one 32-bit word, which LLEVENT_IMPL_wait_event() returns. Bit 31
 * tells Java which kind of event it receives: 0 for a simple event, 1 for an extended event. The
 * next 7 bits hold the type of the event. For a simple event, the low 24 bits hold the data
 * itself. For an extended event, they hold the length of the payload, and Java reads the payload
 * afterwards.
 *
 * @code{.unparsed}
 *    31  30        24 23                             0
 *   +---+------------+--------------------------------+
 *   | 0 |    type    |              data              |  simple event
 *   +---+------------+--------------------------------+
 *
 *   OR
 *
 *   +---+------------+--------------------------------+
 *   | 1 |    type    |         payload length         |  extended event
 *   +---+------------+--------------------------------+
 * @endcode
 *
 * Java reads the payload of an extended event with the LLEVENT_IMPL_read_*() functions, between
 * LLEVENT_IMPL_start_read_extended_data() and LLEVENT_IMPL_end_read_extended_data(). Before it
 * reads a value of 2, 4 or 8 bytes, the read offset moves to the next multiple of that size. A C
 * compiler pads the fields of a struct the same way. So a native producer can offer a struct as it
 * is, and the listener reads its fields in the order of their declaration.
 *
 * @subsection llevent_queue_format Format in the queue
 *
 * The queue stores one pointer-sized item for each event, 32 bits on this VEE Port. Bit 0 tells
 * which kind of event the item holds: 1 for a simple event, 0 for an extended event. For a simple
 * event, the other bits hold the type and the data. For an extended event, the whole item is the
 * address of a block that holds the event.
 *
 * @code{.unparsed}
 *    31        25 24                             1  0
 *   +------------+--------------------------------+---+
 *   |    type    |              data              | 1 |  simple event
 *   +------------+--------------------------------+---+
 *
 *   OR
 *
 *   +-------------------------------------------------+
 *   |       address of the extended event block       |  extended event (address is always even)
 *   +-------------------------------------------------+
 * @endcode
 *
 * When the Java side dequeues an event:
 * - If bit 0 is set, the item holds a simple event. Shifted right by one bit, the item gives
 *   exactly the format of a simple event.
 * - If bit 0 is not set, the item is a pointer to an extended event.
 *
 * @code{.unparsed}
 *   block
 *   |
 *   v
 *    31  30        24 23                             0
 *   +---+------------+--------------------------------+
 *   | 1 |    type    |         payload length         |
 *   +---+------------+--------------------------------+
 *   |            payload (variable length)            |
 *   |                                                 |
 *   +                                                 +
 * @endcode
 */

// -----------------------------------------------------------------------------
// Includes
// -----------------------------------------------------------------------------

#include <stdbool.h>
#include <string.h>

#include "LLEVENT_impl.h"
#include "event_allocator.h"
#include "event_configuration.h"
#include "osal.h"
#include "veeport_sni_array.h"
#include "veeport_errors.h"
#include "veeport_utils.h"

#if (1 == LLEVENT_USE_ATOMICS)
#if !defined(__STDC_VERSION__) || (__STDC_VERSION__ < 201112L) || defined(__STDC_NO_ATOMICS__)
#error "LLEVENT_USE_ATOMICS is 1, but this compiler gives this file no C11 atomics: compile it as C11"
#endif
#include <limits.h>
#include <stdatomic.h>
#if !(((UINT_MAX == UINT32_MAX) && (2 == ATOMIC_INT_LOCK_FREE)) \
	|| ((ULONG_MAX == UINT32_MAX) && (2 == ATOMIC_LONG_LOCK_FREE)))
#error "LLEVENT_USE_ATOMICS is 1, but the atomics on the 32-bit integers of this target are not always lock-free"
#endif
#endif // LLEVENT_USE_ATOMICS

VEEPORT_LOGGER_DEFINE_MODULE(LLEVENT_LOG_MODULE_NAME, LLEVENT_LOG_LEVEL)

// -----------------------------------------------------------------------------
// Macros and Defines
// -----------------------------------------------------------------------------

/**
 * Event function succeeded.
 */
#define EVENT_OK         (0)

/**
 * An error was detected during the method execution.
 */
#define EVENT_NOK (-1)

// The data format section of the file header draws the fields that these defines describe.
#define EXTENDED_EVENT_HEADER_FLAG      ((uint32_t)0x1U << 31U)
#define EVENT_TYPE_SHIFT                (24U)
#define EVENT_TYPE_MASK                 ((uint32_t)0x7FU)
#define SIMPLE_EVENT_DATA_MASK          ((uint32_t)0x00FFFFFFU)
// Widest payload length the header's low bits can carry alongside the extended flag and the type.
#define EXTENDED_EVENT_DATA_LENGTH_MASK ((uint32_t)0x00FFFFFFU)
// Set in a queue item that holds a simple event. allocate_extended_event_block() only returns a
// block with an even address, so this bit is clear in the address of a block.
#define SIMPLE_EVENT_ITEM_TAG           ((uintptr_t)0x1U)
// An extended event block is the header word followed immediately by the payload bytes. The
// payload is only ever reached through memcpy(), so the block needs no alignment beyond the header
// word's.
#define EXTENDED_EVENT_PAYLOAD_OFFSET   ((uint32_t)sizeof(uint32_t))
// Size of a whole block, the header word included. The caller must already have rejected a
// data_length that does not fit the header's length field, otherwise this addition overflows.
#define EXTENDED_EVENT_BLOCK_SIZE(data_length) (EXTENDED_EVENT_PAYLOAD_OFFSET + (uint32_t)(data_length))

// Before C11, the static assertion declares a function that is invalid when the condition is false.
// cppcheck-suppress [misra-c2012-17.3]: false positive, Cppcheck reads that declaration as a function call.
VEEPORT_UTILS_STATIC_ASSERT(LLEVENT_QUEUE_SIZE >= 1U, "LLEVENT_QUEUE_SIZE must be at least 1");

#if (1 == LLEVENT_USE_ATOMICS)
/**
 * Qualifier of the state that the event queue shares between its thread and the producers.
 */
#define ATOMIC_QUALIFIER _Atomic
#else
/**
 * Qualifier of the state that the event queue shares between its thread and the producers: none,
 * g_event_queue_lock protects it.
 */
#define ATOMIC_QUALIFIER
#endif // LLEVENT_USE_ATOMICS

// -----------------------------------------------------------------------------
// Private function prototypes
// -----------------------------------------------------------------------------

static jbyte read_one_byte(void);
static jshort read_two_bytes(void);
static jint read_four_bytes(void);
static jlong read_eight_bytes(void);

// -----------------------------------------------------------------------------
// Private global variables
// -----------------------------------------------------------------------------

// The event queue. The data format section of the file header gives the format of its items.
// cppcheck-suppress [misra-c2012-8.9]: an OSAL port can declare the storage of the queue only at file scope.
OSAL_queue_declare(g_event_queue, LLEVENT_QUEUE_SIZE);

/**
 * Handle of the OSAL queue of the events, which LLEVENT_IMPL_initialize() creates.
 */
static OSAL_queue_handle_t g_event_queue_handle;

/**
 * Value of g_event_queue_initialized once LLEVENT_IMPL_initialize() has initialized the queue.
 */
#define EVENT_QUEUE_INITIALIZED     (1U)

/**
 * Value of g_event_queue_initialized before LLEVENT_IMPL_initialize() has initialized the queue.
 */
#define EVENT_QUEUE_NOT_INITIALIZED (0U)

#if (0 == LLEVENT_USE_ATOMICS)
/**
 * Lock of g_event_queue_initialized and g_event_queue_thread_id.
 */
static VEEPORT_LOCK_TYPE g_event_queue_lock = VEEPORT_LOCK_INITIALIZER;
#endif // LLEVENT_USE_ATOMICS

/**
 * EVENT_QUEUE_INITIALIZED once the event queue is initialized, EVENT_QUEUE_NOT_INITIALIZED before.
 * LLEVENT_IMPL_initialize() sets it after it initializes the queue, with a sequentially consistent
 * store or in the section of g_event_queue_lock, so a producer that reads EVENT_QUEUE_INITIALIZED also sees the
 * initialized queue.
 */
static ATOMIC_QUALIFIER uint32_t g_event_queue_initialized = EVENT_QUEUE_NOT_INITIALIZED;

/**
 * SNI ID of the Java thread of the event queue, SNI_ERROR before that thread waits for the first
 * time. LLEVENT_IMPL_wait_event() stores it, see record_event_queue_thread().
 */
static ATOMIC_QUALIFIER int32_t g_event_queue_thread_id = SNI_ERROR;

/**
 * Block of the extended event currently being read by the Java listener, owned between
 * LLEVENT_IMPL_wait_event() and LLEVENT_IMPL_end_read_extended_data(). NULL when no extended
 * read is in progress. Only ever touched by the single consumer thread.
 */
static uint8_t *g_current_extended_event_block;

/**
 * Management of the extended event reading:
 * 	- g_data_length_extended_data = the number of bytes of the extended event.
 * 	- g_offset_extended_data_read = the number of bytes read by the Java listener.
 */
static uint32_t g_data_length_extended_data;
static uint32_t g_offset_extended_data_read;

// -----------------------------------------------------------------------------
// Private function definition
// -----------------------------------------------------------------------------

/**
 * Rounds offset up to the next multiple of alignment.
 *
 * @param offset the offset, in bytes, to round up.
 * @param alignment the alignment, in bytes, to round up to.
 * @return the smallest multiple of alignment greater than or equal to offset.
 */
static uint32_t align_up(uint32_t offset, uint32_t alignment) {
	uint32_t remainder = offset % alignment;
	uint32_t aligned_offset;

	if (0U == remainder) {
		aligned_offset = offset;
	} else {
		aligned_offset = offset + (alignment - remainder);
	}

	return aligned_offset;
}

/**
 * Checks that size bytes are available starting at the next offset aligned to alignment, and
 * throws NativeIOException otherwise. Aligning the read offset reproduces the padding the C
 * compiler inserted in the writer's struct, so reading fields in the same order the writer
 * declared them lands on the right bytes.
 *
 * @param alignment the alignment, in bytes, required for the value being read.
 * @param size the number of bytes to read.
 * @param aligned_offset_out set to the aligned read offset when the read is possible.
 * @return JTRUE if size bytes are available at *aligned_offset_out, JFALSE otherwise.
 */
static jboolean can_read_aligned(uint32_t alignment, uint32_t size, uint32_t *aligned_offset_out) {
	jboolean can_read = JTRUE;
	uint32_t aligned_offset = align_up(g_offset_extended_data_read, alignment);

	if ((aligned_offset + size) > g_data_length_extended_data) {
		VEEPORT_ERRORS_throw_caught_exception_message(EVENT_NOK, "Not enough bytes remaining in the extended data.");
		can_read = JFALSE;
	} else {
		*aligned_offset_out = aligned_offset;
	}

	return can_read;
}

/**
 * Allocates the block of an extended event with llevent_extended_event_malloc(), and rejects a block
 * whose address would collide with SIMPLE_EVENT_ITEM_TAG.
 *
 * @param size the block size, in bytes.
 * @return the block, or NULL if llevent_extended_event_malloc() returned NULL or a block with an odd
 * address.
 */
static uint8_t *allocate_extended_event_block(uint32_t size) {
	// cppcheck-suppress [misra-c2012-11.5]: the allocator returns the block as a void pointer.
	uint8_t *block = llevent_extended_event_malloc((size_t)size);

	// cppcheck-suppress [misra-c2012-11.4]: the tag test reads the low bit of the block address.
	if ((NULL != block) && (0U != ((uintptr_t)block & SIMPLE_EVENT_ITEM_TAG))) {
		VEEPORT_LOGGER_LOG_ERR("llevent_extended_event_malloc() returned a block with an odd address");
		llevent_extended_event_free(block);
		block = NULL;
	}

	return block;
}

/**
 * Frees the block of the current extended event, if any, and resets the read state.
 *
 * LLEVENT_IMPL_end_read_extended_data() calls this function when EventQueue ends the read.
 * LLEVENT_IMPL_wait_event() also calls it, to free a block whose read EventQueue did not end. That
 * occurs when the listener throws and EventQueue does not call endReadExtendedData() in a finally
 * clause, or when EventQueue throws before the read starts. Only the thread of the event queue
 * accesses the block, so this function does not touch the shared queue.
 */
static void release_current_extended_event_buffer(void) {
	if (NULL != g_current_extended_event_block) {
		llevent_extended_event_free(g_current_extended_event_block);
		g_current_extended_event_block = NULL;
	}

	g_data_length_extended_data = 0;
	g_offset_extended_data_read = 0;
}

/**
 * Marks the event queue as initialized. Call it after the queue is initialized.
 */
static void set_event_queue_initialized(void) {
#if (1 == LLEVENT_USE_ATOMICS)
	atomic_store(&g_event_queue_initialized, EVENT_QUEUE_INITIALIZED);
#else
	VEEPORT_LOCK_ENTER(&g_event_queue_lock);

	g_event_queue_initialized = EVENT_QUEUE_INITIALIZED;
	VEEPORT_LOCK_EXIT(&g_event_queue_lock);
#endif
}

/**
 * Tells whether the event queue is initialized.
 *
 * @return true if the event queue is initialized, false otherwise.
 */
static bool is_event_queue_initialized(void) {
#if (1 == LLEVENT_USE_ATOMICS)
	return EVENT_QUEUE_INITIALIZED == atomic_load(&g_event_queue_initialized);
#else
	VEEPORT_LOCK_ENTER(&g_event_queue_lock);
	bool initialized = (EVENT_QUEUE_INITIALIZED == g_event_queue_initialized);

	VEEPORT_LOCK_EXIT(&g_event_queue_lock);

	return initialized;
#endif
}

/**
 * Gives producers the current Java thread as the thread of the event queue. Call it on the thread of
 * the event queue, before it dequeues.
 *
 * Java calls LLEVENT_IMPL_initialize() on the thread that calls EventQueue.getInstance(), not on
 * the thread of the event queue, so only LLEVENT_IMPL_wait_event() knows that thread.
 *
 * A producer that offers an event before the first call either reads the ID, or enqueues its event
 * before the dequeue that follows this call. With the atomics, the sequentially consistent fence
 * here and the one in get_event_queue_thread_after_enqueue() exclude the case where the producer
 * reads no ID and the dequeue misses the event. With the lock, the order of the two lock sections
 * gives the same guarantee.
 */
static void record_event_queue_thread(void) {
#if (1 == LLEVENT_USE_ATOMICS)
	// Only this thread stores the ID, so the load reads its own last store.
	if (SNI_ERROR == atomic_load(&g_event_queue_thread_id)) {
		atomic_store(&g_event_queue_thread_id, SNI_getCurrentJavaThreadID());
		// The dequeue that follows is not an atomic operation. The fence keeps it after the store.
		atomic_thread_fence(memory_order_seq_cst);
	}
#else
	VEEPORT_LOCK_ENTER(&g_event_queue_lock);

	g_event_queue_thread_id = SNI_getCurrentJavaThreadID();
	VEEPORT_LOCK_EXIT(&g_event_queue_lock);
#endif
}

/**
 * Gets the thread of the event queue. Call it after the event is enqueued, see
 * record_event_queue_thread().
 *
 * @return the SNI ID of the Java thread of the event queue, or SNI_ERROR if that thread has not
 * waited yet.
 */
static int32_t get_event_queue_thread_after_enqueue(void) {
#if (1 == LLEVENT_USE_ATOMICS)
	// The enqueue that precedes is not an atomic operation. The fence keeps it before the load.
	atomic_thread_fence(memory_order_seq_cst);
	return atomic_load(&g_event_queue_thread_id);
#else
	VEEPORT_LOCK_ENTER(&g_event_queue_lock);
	int32_t thread_id = g_event_queue_thread_id;

	VEEPORT_LOCK_EXIT(&g_event_queue_lock);

	return thread_id;
#endif
}

/**
 * Resumes the thread of the event queue after a producer has enqueued an event.
 *
 * A producer resumes the thread after every event, whether the thread waits or not. If the thread is
 * not suspended, SNI sets its pending resume flag, and its next suspend returns at once. So an event
 * enqueued between the dequeue of the thread and its suspend never stays in the queue while the
 * thread sleeps. Before the thread waits for the first time, there is no thread to resume, and its
 * first dequeue finds the event, see record_event_queue_thread().
 */
static void resume_event_queue_thread(void) {
	int32_t thread_id = get_event_queue_thread_after_enqueue();

	if ((SNI_ERROR != thread_id) && (SNI_ERROR == SNI_resumeJavaThread(thread_id))) {
		VEEPORT_LOGGER_LOG_ERR("cannot resume the EventQueue thread: the Java thread id is invalid");
	}
}

/**
 * Adds an item at the end of the event queue.
 *
 * @param item the item, see g_event_queue.
 * @return true if the item is in the queue, false if the queue is full or the OSAL failed.
 */
static bool enqueue_item(uintptr_t item) {
	// cppcheck-suppress [misra-c2012-11.6]: the OSAL queue carries each item as a void pointer.
	return OSAL_OK == OSAL_queue_post(&g_event_queue_handle, (void *)item);
}

/**
 * Removes the first item of the event queue, without waiting.
 *
 * @param item set to the first item when the queue is not empty.
 * @return true if an item was removed, false if the queue is empty.
 */
static bool dequeue_item(uintptr_t *item) {
	void *message = NULL;
	// A timeout of 0 makes the fetch return at once when the queue is empty: the thread of the event
	// queue suspends through SNI instead, so the virtual machine keeps running.
	bool dequeued = (OSAL_OK == OSAL_queue_fetch(&g_event_queue_handle, &message, 0U));

	if (dequeued) {
		// cppcheck-suppress [misra-c2012-11.6]: the OSAL queue carries each item as a void pointer.
		*item = (uintptr_t)message;
	}

	return dequeued;
}

// -----------------------------------------------------------------------------
// Public function definition
// -----------------------------------------------------------------------------

/**
 * Starts the event pump.
 */
void LLEVENT_IMPL_initialize(void) {
	g_current_extended_event_block = NULL;

	g_data_length_extended_data = 0;
	g_offset_extended_data_read = 0;

	// Name of the OSAL queue of the events. OSAL_queue_create() takes a pointer to non-const data, so the name is
	// an array and not a string literal. It is static, as an OSAL can keep the pointer for the life of the queue.
	// cppcheck-suppress [misra-c2012-7.4]: false positive, the string literal initializes an array, not a pointer.
	static uint8_t event_queue_name[] = "event-queue";

	llevent_extended_event_init();
	if (OSAL_OK == OSAL_queue_create(event_queue_name, &g_event_queue_handle, g_event_queue)) {
		// This function runs on the thread that calls EventQueue.getInstance(), not on the thread of
		// the event queue: LLEVENT_IMPL_wait_event() records that thread.
		set_event_queue_initialized();
	} else {
		VEEPORT_LOGGER_LOG_ERR("EventQueue.getInstance(): cannot create the queue");
		VEEPORT_ERRORS_throw_caught_exception_message(EVENT_NOK, "Cannot create queue.");
	}
}

/**
 * Offers an event to the queue.
 *
 * @param type the type of the event.
 * @param data the data of the event.
 * @return JTRUE if the message has been sent, JFALSE otherwise.
 */
jboolean LLEVENT_IMPL_offer_event(jint type, jint data) {
	jboolean offer_status = JTRUE;

	// Before the application starts the event queue, the event is dropped and the function still
	// returns true. A native producer can offer events before the application calls
	// EventQueue.getInstance(), and LLEVENT.h has no status for that case: false would make
	// LLEVENT_offerEvent() report ERR_FIFO_FULL, which is not the reason.
	if (is_event_queue_initialized()) {
		// Create the message from the type and the data.
		// Bit 31 stays clear: it is the flag of an extended event.
		uint32_t event_word = (((uint32_t)type & EVENT_TYPE_MASK) << EVENT_TYPE_SHIFT) |
		                      ((uint32_t)data & SIMPLE_EVENT_DATA_MASK);
		uintptr_t item = ((uintptr_t)event_word << 1U) | SIMPLE_EVENT_ITEM_TAG;

		if (!enqueue_item(item)) {
			VEEPORT_LOGGER_LOG_ERR("cannot send an event in the EventQueue: the queue is full");
			offer_status = JFALSE;
		} else {
			resume_event_queue_thread();
		}
	}

	return offer_status;
}

/**
 * Offers an extended event to the queue.
 *
 * @param type the type of the event.
 * @param data the data of the event.
 * @param data_length the number of bytes to read from data.
 * @return JTRUE if the message has been sent, JFALSE otherwise.
 */
// cppcheck-suppress [constParameterPointer]: LLEVENT_impl.h of the Event Queue Pack gives the signature.
jboolean LLEVENT_IMPL_offer_extended_event(jint type, jbyte *data, jint data_length) {
	jboolean offer_status = JTRUE;

	// Before the application starts the event queue, the event is dropped and the function still
	// returns true, as in LLEVENT_IMPL_offer_event().
	if (is_event_queue_initialized()) {
		// A length the header cannot carry would both corrupt the type field and overflow the
		// block size computed below, so it is rejected before either is computed. How large a
		// payload can actually be allocated is then the allocator's decision. A negative length converts
		// to more than the mask, so it is rejected too.
		if ((uint32_t)data_length > EXTENDED_EVENT_DATA_LENGTH_MASK) {
			VEEPORT_LOGGER_LOG_ERR("cannot send an extended event: the payload length does not fit the header");
			offer_status = JFALSE;
		} else {
			uint32_t payload_length = (uint32_t)data_length;
			uint8_t *block = allocate_extended_event_block(EXTENDED_EVENT_BLOCK_SIZE(payload_length));

			if (NULL == block) {
				VEEPORT_LOGGER_LOG_ERR("cannot allocate an extended event of %u bytes", payload_length);
				offer_status = JFALSE;
			} else {
				uint32_t header = EXTENDED_EVENT_HEADER_FLAG |
				                  (((uint32_t)type & EVENT_TYPE_MASK) << EVENT_TYPE_SHIFT) | payload_length;
				(void)memcpy(block, (const uint8_t *)&header, sizeof(header));
				// Exact byte-for-byte copy, never a word-rounded over-read of the source. A native producer can
				// offer an empty payload with a NULL pointer, which memcpy() does not accept even for 0 bytes.
				if (0U < payload_length) {
					(void)memcpy(&block[EXTENDED_EVENT_PAYLOAD_OFFSET], data, payload_length);
				}

				// cppcheck-suppress [misra-c2012-11.4]: conversion to an integer necessary as the queue item holds
				// the address of the allocated event.
				uintptr_t item = (uintptr_t)block;
				if (!enqueue_item(item)) {
					VEEPORT_LOGGER_LOG_ERR("cannot send an extended event in the EventQueue: the queue is full");
					llevent_extended_event_free(block);
					offer_status = JFALSE;
				} else {
					resume_event_queue_thread();
				}
			}
		}
	}

	return offer_status;
}

/**
 * Waits for an event from the queue.
 *
 * If an event is available, this function return the event.
 *
 * @return the event
 */
jint LLEVENT_IMPL_wait_event(void) {
	uintptr_t item = 0U;
	uint32_t event_word = 0;

	release_current_extended_event_buffer();
	record_event_queue_thread();

	if (dequeue_item(&item)) {
		if (0U != (item & SIMPLE_EVENT_ITEM_TAG)) {
			event_word = (uint32_t)(item >> 1U);
		} else {
			// cppcheck-suppress [misra-c2012-11.4]: the queue item holds the address of an extended event block.
			g_current_extended_event_block = (uint8_t *)item;
			(void)memcpy((uint8_t *)&event_word, g_current_extended_event_block, sizeof(event_word));
		}
	} else {
		VEEPORT_LOGGER_LOG_DBG("event queue is empty");
		// A resume that came since the dequeue above makes this suspend return at once, and the
		// callback dequeues again, see resume_event_queue_thread().
		if (SNI_OK != SNI_suspendCurrentJavaThreadWithCallback(0, (SNI_callback)LLEVENT_IMPL_wait_event, NULL)) {
			// This function is not called within the virtual machine task or an exception is pending.
			VEEPORT_LOGGER_LOG_ERR("cannot suspend the EventQueue thread");
			VEEPORT_LOGGER_LOG_ERR(
				"the EventQueue is not called within the virtual machine task, or an exception is pending");
			VEEPORT_LOGGER_LOG_ERR("an event has been returned with id 0 and data 0");
		}
	}

	// The flag of an extended event is the sign bit of the jint that Java receives.
	return (jint)event_word;
}

/**
 * Starts to read an extended data. Set the g_data_length_extended_data to the data_length and reset the
 * g_offset_extended_data_read.
 */
void LLEVENT_IMPL_start_read_extended_data(jint data_length) {
	// Java passes the 24-bit length of the event header, which is never negative.
	g_data_length_extended_data = (uint32_t)data_length;
	g_offset_extended_data_read = 0;
}

/**
 * The Java listener finished to read the data from the event queue.
 */
void LLEVENT_IMPL_end_read_extended_data(void) {
	release_current_extended_event_buffer();
}

/**
 * Returns the next boolean of data.
 * Throws IOException if there is no boolean remaining in the extended data.
 */
jboolean LLEVENT_IMPL_read_boolean(void) {
	return (jboolean)read_one_byte();
}

/**
 * Returns the next byte of data.
 * Throws IOException if there is no byte remaining in the extended data.
 */
jbyte LLEVENT_IMPL_read_byte(void) {
	return read_one_byte();
}

/**
 * Returns the next char of data.
 * Throws IOException if there is no char remaining in the extended data.
 */
jchar LLEVENT_IMPL_read_char(void) {
	return (jchar)read_two_bytes();
}

/**
 * Returns the next double of data.
 * Throws IOException if there is no double remaining in the extended data.
 */
jdouble LLEVENT_IMPL_read_double(void) {
	// Union that converts a long to a double.
	// cppcheck-suppress [misra-c2012-19.2]: the union keyword is useful to convert a long to a double.
	union {
		jlong long_value;
		jdouble double_value;
	} event_double; // cppcheck-suppress [misra-c2012-19.2]: the union keyword is useful to convert a long to a double.

	event_double.long_value = read_eight_bytes();

	return event_double.double_value;
}

/**
 * Returns the next float of data.
 * Throws IOException if there is no float remaining in the extended data.
 */
jfloat LLEVENT_IMPL_read_float(void) {
	// Union that converts an int to a float.
	// cppcheck-suppress [misra-c2012-19.2]: the union keyword is useful to convert a an int to a float.
	union {
		jint int_value;
		jfloat float_value;
	} event_float; // cppcheck-suppress [misra-c2012-19.2]: the union keyword is useful to convert a long to a double.

	event_float.int_value = read_four_bytes();

	return event_float.float_value;
}

/**
 * Reads len bytes of data from the event queue and store it into the buffer at the offset off.
 * Throws IOException if there are not enough bytes available or if the buffer is too small.
 */
jint LLEVENT_IMPL_read(jbyte *b, jint off, jint len) {
	// Status of the method.
	jboolean read_status = JTRUE;

	jint remaining_bytes = LLEVENT_IMPL_available();
	jint byte_read = 0;

	// If not enough bytes available, throw a native IOException.
	if (remaining_bytes < len) {
		VEEPORT_ERRORS_throw_caught_exception_message(EVENT_NOK, "No bytes remaining in the extended event.");
		read_status = JFALSE;
	}

	// If the len bytes from off do not fit the buffer, or if off or len is negative, throw a native IOException.
	if (!VEEPORT_SNI_ARRAY_is_range_valid(b, off, len) && ((jboolean)JTRUE == read_status)) {
		VEEPORT_ERRORS_throw_caught_exception_message(EVENT_NOK, "The buffer is too small to store the event data.");
		read_status = JFALSE;
	}

	// Read the len bytes from the event queue and store them in the buffer at the offset off.
	if ((jboolean)JTRUE == read_status) {
		for (jint i = 0; i < len; i++) {
			jbyte read_byte = read_one_byte();
			// If an SNI exception occurs during reading, stop reading and return.
			if (SNI_isExceptionPending()) {
				break;
			}
			b[off + i] = read_byte;
			byte_read++;
		}
	}

	return byte_read;
}

/**
 * Returns the next integer of data.
 * Throws IOException if there is no integer remaining in the extended data.
 */
jint LLEVENT_IMPL_read_int(void) {
	return read_four_bytes();
}

/**
 * Returns the next long of data.
 * Throws IOException if there is no long remaining in the extended data.
 */
jlong LLEVENT_IMPL_read_long(void) {
	return read_eight_bytes();
}

/**
 * Returns the next short of data.
 * Throws IOException if there is no short remaining in the extended data.
 */
jshort LLEVENT_IMPL_read_short(void) {
	return read_two_bytes();
}

/**
 * Returns the next unsigned byte of data.
 * Throws IOException if there is no unsigned byte remaining in the extended data.
 */
jint LLEVENT_IMPL_read_unsigned_byte(void) {
	uint8_t value = (uint8_t)read_one_byte();
	return (jint)value;
}

/**
 * Returns the next unsigned short of data.
 * Throws IOException if there is no unsigned short remaining in the extended data.
 */
jint LLEVENT_IMPL_read_unsigned_short(void) {
	uint16_t value = (uint16_t)read_two_bytes();
	return (jint)value;
}

/**
 * Skips n bytes.
 * Returns -1 if it did not work, or if n is negative.
 */
jint LLEVENT_IMPL_skip_bytes(jint n) {
	jint skip_status;

	if ((n < 0) || (LLEVENT_IMPL_available() < n)) {
		skip_status = EVENT_NOK;
	} else {
		g_offset_extended_data_read += (uint32_t)n;
		skip_status = EVENT_OK;
	}

	return skip_status;
}

/**
 * Gets the number of available data bytes.
 * Returns the number of available data bytes.
 */
jint LLEVENT_IMPL_available(void) {
	// Both are at most the 24-bit length of the event header, and the offset never passes the length.
	uint32_t available_bytes = g_data_length_extended_data - g_offset_extended_data_read;
	return (jint)available_bytes;
}

static jbyte read_one_byte(void) {
	jbyte value = 0;
	uint32_t aligned_offset = 0;

	if ((jboolean)JTRUE == can_read_aligned((uint32_t)sizeof(jbyte), (uint32_t)sizeof(jbyte), &aligned_offset)) {
		value = (jbyte)g_current_extended_event_block[EXTENDED_EVENT_PAYLOAD_OFFSET + aligned_offset];
		g_offset_extended_data_read = aligned_offset + (uint32_t)sizeof(jbyte);
	}

	return value;
}

static jshort read_two_bytes(void) {
	jshort value = 0;
	uint32_t aligned_offset = 0;

	if ((jboolean)JTRUE == can_read_aligned((uint32_t)sizeof(jshort), (uint32_t)sizeof(jshort), &aligned_offset)) {
		(void)memcpy((uint8_t *)&value, &g_current_extended_event_block[EXTENDED_EVENT_PAYLOAD_OFFSET + aligned_offset],
		             sizeof(jshort));
		g_offset_extended_data_read = aligned_offset + (uint32_t)sizeof(jshort);
	}

	return value;
}

static jint read_four_bytes(void) {
	jint value = 0;
	uint32_t aligned_offset = 0;

	if ((jboolean)JTRUE == can_read_aligned((uint32_t)sizeof(jint), (uint32_t)sizeof(jint), &aligned_offset)) {
		(void)memcpy((uint8_t *)&value, &g_current_extended_event_block[EXTENDED_EVENT_PAYLOAD_OFFSET + aligned_offset],
		             sizeof(jint));
		g_offset_extended_data_read = aligned_offset + (uint32_t)sizeof(jint);
	}

	return value;
}

static jlong read_eight_bytes(void) {
	jlong value = 0;
	uint32_t aligned_offset = 0;

	if ((jboolean)JTRUE == can_read_aligned((uint32_t)sizeof(jlong), (uint32_t)sizeof(jlong), &aligned_offset)) {
		(void)memcpy((uint8_t *)&value, &g_current_extended_event_block[EXTENDED_EVENT_PAYLOAD_OFFSET + aligned_offset],
		             sizeof(jlong));
		g_offset_extended_data_read = aligned_offset + (uint32_t)sizeof(jlong);
	}

	return value;
}
