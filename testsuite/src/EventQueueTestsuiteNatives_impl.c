/*
 * C
 *
 * Copyright 2023-2026 MicroEJ Corp. All rights reserved.
 * Use of this source code is governed by a BSD-style license that can be found with this software.
 * Build: 7E4D1F7C
 */

#include <stdbool.h>
#include <stddef.h>

#include "EventQueueTestsuiteNatives.h"
#include "LLEVENT.h"
#include "sni.h"
#include "osal.h"

/**
 * Priority of the RTOS task used to offer events from outside the MicroEJ Core Engine task
 * (see EVENT_TESTS_IMPL_offer_event_from_task()).
 *
 * It MUST be LESS URGENT than the priority of the MicroEJ Core Engine task: when the offer task
 * resumes the Event Queue Java thread, the Core Engine task must preempt the offer task at once.
 * Otherwise the tests cannot reach the race between the suspend and the resume (lost wake-up), and
 * they cannot detect this bug. Each RTOS orders its priority numbers in its own way: on ThreadX and
 * Zephyr, a less urgent priority has a greater number, on FreeRTOS a smaller number. So the VEE
 * Port defines the value.
 */
#if !defined(EVENT_TESTS_OFFER_TASK_PRIORITY) && defined(TESTEVENT_OFFER_TASK_PRIORITY)
// The name of version 3.1.0 of the testsuite, still read for compatibility.
#warning "TESTEVENT_OFFER_TASK_PRIORITY is deprecated. Define EVENT_TESTS_OFFER_TASK_PRIORITY instead."
#define EVENT_TESTS_OFFER_TASK_PRIORITY TESTEVENT_OFFER_TASK_PRIORITY
#endif

#if !defined(EVENT_TESTS_OFFER_TASK_PRIORITY)
#error \
	"Define EVENT_TESTS_OFFER_TASK_PRIORITY: the priority of the testsuite offer task. It must be less urgent than the priority of the MicroEJ Core Engine task (mind the order of the RTOS priority numbers)."
#endif

/**
 * Stack size in bytes of the RTOS task used to offer events from outside the MicroEJ Core Engine
 * task.
 */
#if !defined(EVENT_TESTS_OFFER_TASK_STACK_SIZE) && defined(TESTEVENT_OFFER_TASK_STACK_SIZE)
// The name of version 3.1.0 of the testsuite, still read for compatibility.
#warning "TESTEVENT_OFFER_TASK_STACK_SIZE is deprecated. Define EVENT_TESTS_OFFER_TASK_STACK_SIZE instead."
#define EVENT_TESTS_OFFER_TASK_STACK_SIZE TESTEVENT_OFFER_TASK_STACK_SIZE
#endif

#if !defined(EVENT_TESTS_OFFER_TASK_STACK_SIZE)
#define EVENT_TESTS_OFFER_TASK_STACK_SIZE (2048)
#endif

#ifdef __cplusplus
extern "C" {
#endif

struct testOfferExtendedBoolean {
	jboolean a;
	jboolean b;
	jboolean c;
	jboolean d;
	jboolean e;
	jboolean f;
};

struct testOfferExtendedByte {
	jbyte a;
	jbyte b;
	jbyte c;
	jbyte d;
	jbyte e;
	jbyte f;
};

struct testOfferExtendedChar {
	jchar a;
	jchar b;
	jchar c;
};

struct testOfferExtendedDouble {
	jdouble a;
	jdouble b;
	jdouble c;
};

struct testOfferExtendedFloat {
	jfloat a;
	jfloat b;
	jfloat c;
};

struct testOfferExtendedInt {
	jint a;
	jint b;
	jint c;
	jint d;
};

struct testOfferExtendedLong {
	jlong a;
	jlong b;
	jlong c;
};

struct testOfferExtendedShort {
	jshort a;
	jshort b;
	jshort c;
};

struct testOfferExtendedUnsignedByte {
	jboolean a;
	jboolean b;
	jboolean c;
};

struct testOfferExtendedUnsignedShort {
	jchar a;
	jchar b;
	jchar c;
};

struct testOfferExtendedAlignment {
	jbyte a;
	jint b;
	jchar c;
	__attribute__((aligned(8))) jdouble d;
	jboolean e;
	jchar f;
	jfloat g;
	jboolean h;
	__attribute__((aligned(8))) jlong i;
};

struct testNotConsumeAllEventBytes {
	jbyte a;
	jbyte b;
	jbyte c;
	jbyte d;
	jbyte e;
	jbyte f;
	jbyte g;
	jbyte h;
	jbyte i;
};

/*
 * State of the RTOS task used to offer events from outside the MicroEJ Core Engine task.
 *
 * A single request slot is enough: the offer-from-task natives are only called by tests that wait
 * for the previous event to be delivered before posting the next request, so at most one request
 * is pending at any time.
 */
OSAL_task_stack_declare(offer_task_stack, EVENT_TESTS_OFFER_TASK_STACK_SIZE);
static OSAL_task_handle_t offer_task_handle;
static OSAL_binary_semaphore_handle_t offer_request_semaphore;
static bool offer_task_started = false;
static int32_t offer_request_type = 0;
static int32_t offer_request_data = 0;
static bool offer_request_is_extended = false;
// Debugger-visible status of the last offer performed by the offer task (0 on success).
static volatile int32_t last_offer_status = 0;

/**
 * Entry point of the offer task. Waits for a request posted by the offer-from-task natives and
 * performs the offer from this task, outside the MicroEJ Core Engine task, so that it can race
 * the suspend/resume of the Event Queue receiving thread.
 */
static void * offer_task_entry_point(void *args) {
	(void)args;
	while (1) {
		OSAL_status_t take_status = OSAL_binary_semaphore_take(&offer_request_semaphore, OSAL_INFINITE_TIME);
		if (OSAL_OK != take_status) {
			// Semaphore failure: leave the task, the Java tests will detect it by timeout.
			break;
		}
		if (true == offer_request_is_extended) {
			struct testOfferExtendedByte pt;
			pt.a = 1;
			pt.b = 2;
			pt.c = 3;
			pt.d = 4;
			pt.e = 5;
			pt.f = -6;
			last_offer_status = LLEVENT_offerExtendedEvent(offer_request_type, (void *)&pt, sizeof(pt));
		} else {
			last_offer_status = LLEVENT_offerEvent((uint32_t)offer_request_type, offer_request_data);
		}
	} /* end forever */
	return NULL;
}

/**
 * Creates and starts the offer task and its request semaphore on first use. Throws an SNI native
 * exception if the OS resources cannot be created.
 */
static void start_offer_task(void) {
	if (!offer_task_started) {
		OSAL_status_t task_status = OSAL_ERROR;
		OSAL_status_t semaphore_status = OSAL_binary_semaphore_create((uint8_t *)"TestEventOfferSem", 0,
		                                                              &offer_request_semaphore);
		if (OSAL_OK == semaphore_status) {
			// Each OSAL port defines its own OSAL_task_entry_point_t type, so the entry point is cast.
			task_status = OSAL_task_create((OSAL_task_entry_point_t)offer_task_entry_point, (uint8_t *)"TestEventOffer",
			                               offer_task_stack, EVENT_TESTS_OFFER_TASK_PRIORITY, NULL, &offer_task_handle);
		}
		if ((OSAL_OK == semaphore_status) && (OSAL_OK == task_status)) {
			offer_task_started = true;
		} else {
			SNI_throwNativeException(SNI_ERROR, "Cannot create the testsuite offer task");
		}
	}
}

jint EVENT_TESTS_IMPL_offer_event_c_api(jint type, jint data) {
	return LLEVENT_offerEvent(type, data);
}

jint EVENT_TESTS_IMPL_offer_extended_event_c_api(jint type, jbyte *data, jint data_length) {
	return LLEVENT_offerExtendedEvent(type, data, data_length);
}

void EVENT_TESTS_IMPL_offer_extended_boolean(jint type) {
	struct testOfferExtendedBoolean pt;
	pt.a = JTRUE;
	pt.b = JFALSE;
	pt.c = JTRUE;
	pt.d = JTRUE;
	pt.e = JFALSE;
	pt.f = JTRUE;
	LLEVENT_offerExtendedEvent(type, (void *)&pt, sizeof(pt));
}

void EVENT_TESTS_IMPL_offer_extended_byte(jint type) {
	struct testOfferExtendedByte pt;
	pt.a = 1;
	pt.b = 2;
	pt.c = 3;
	pt.d = 4;
	pt.e = 5;
	pt.f = -6;
	LLEVENT_offerExtendedEvent(type, (void *)&pt, sizeof(pt));
}

void EVENT_TESTS_IMPL_offer_extended_char(jint type) {
	struct testOfferExtendedChar pt;
	pt.a = 'a';
	pt.b = 'b';
	pt.c = 'c';
	LLEVENT_offerExtendedEvent(type, (void *)&pt, sizeof(pt));
}

void EVENT_TESTS_IMPL_offer_extended_double(jint type) {
	struct testOfferExtendedDouble pt;
	pt.a = 1.54;
	pt.b = 3.2;
	pt.c = -7.35;
	LLEVENT_offerExtendedEvent(type, (void *)&pt, sizeof(pt));
}

void EVENT_TESTS_IMPL_offer_extended_float(jint type) {
	struct testOfferExtendedFloat pt;
	pt.a = 1.54f;
	pt.b = 3.2f;
	pt.c = -7.35f;
	LLEVENT_offerExtendedEvent(type, (void *)&pt, sizeof(pt));
}

void EVENT_TESTS_IMPL_offer_extended_int(jint type) {
	struct testOfferExtendedInt pt;
	pt.a = 1;
	pt.b = 2;
	pt.c = 3;
	pt.d = -6;
	LLEVENT_offerExtendedEvent(type, (void *)&pt, sizeof(pt));
}

void EVENT_TESTS_IMPL_offer_extended_long(jint type) {
	struct testOfferExtendedLong pt;
	pt.a = 0x100000000;
	pt.b = 0x200000000;
	pt.c = -0x300000000;
	LLEVENT_offerExtendedEvent(type, (void *)&pt, sizeof(pt));
}

void EVENT_TESTS_IMPL_offer_extended_short(jint type) {
	struct testOfferExtendedShort pt;
	pt.a = 1;
	pt.b = 2;
	pt.c = -6;
	LLEVENT_offerExtendedEvent(type, (void *)&pt, sizeof(pt));
}

void EVENT_TESTS_IMPL_offer_extended_unsigned_byte(jint type) {
	struct testOfferExtendedUnsignedByte pt;
	pt.a = 128;
	pt.b = 129;
	pt.c = 130;
	LLEVENT_offerExtendedEvent(type, (void *)&pt, sizeof(pt));
}

void EVENT_TESTS_IMPL_offer_extended_unsigned_short(jint type) {
	struct testOfferExtendedUnsignedShort pt;
	pt.a = 32768;
	pt.b = 32769;
	pt.c = 32770;
	LLEVENT_offerExtendedEvent(type, (void *)&pt, sizeof(pt));
}

void EVENT_TESTS_IMPL_test_alignment(jint type) {
	struct testOfferExtendedAlignment pt;
	pt.a = 1;
	pt.b = 42;
	pt.c = 'e';
	pt.d = 4.45;
	pt.e = JTRUE;
	pt.f = 32769;
	pt.g = 5.42f;
	pt.h = 130;
	pt.i = 0x300000000;
	LLEVENT_offerExtendedEvent(type, (void *)&pt, sizeof(pt));
}

void EVENT_TESTS_IMPL_test_not_consume_all_event_bytes(jint type) {
	struct testNotConsumeAllEventBytes pt1;
	pt1.a = 4;
	pt1.b = 5;
	pt1.c = 6;
	pt1.d = 7;
	pt1.e = 8;
	pt1.f = 9;
	pt1.g = 10;
	pt1.h = 11;
	pt1.i = 12;
	LLEVENT_offerExtendedEvent(type, (void *)&pt1, sizeof(pt1));
	struct testOfferExtendedByte pt2;
	pt2.a = 1;
	pt2.b = 2;
	pt2.c = 3;
	pt2.d = 4;
	pt2.e = 5;
	pt2.f = -6;
	LLEVENT_offerExtendedEvent(type, (void *)&pt2, sizeof(pt2));
}

void EVENT_TESTS_IMPL_offer_event_from_task(jint type, jint data) {
	start_offer_task();
	if (offer_task_started) {
		offer_request_type = type;
		offer_request_data = data;
		offer_request_is_extended = false;
		OSAL_binary_semaphore_give(&offer_request_semaphore);
	}
}

void EVENT_TESTS_IMPL_offer_extended_byte_from_task(jint type) {
	start_offer_task();
	if (offer_task_started) {
		offer_request_type = type;
		offer_request_data = 0;
		offer_request_is_extended = true;
		OSAL_binary_semaphore_give(&offer_request_semaphore);
	}
}

jint EVENT_TESTS_IMPL_offer_empty_extended_event_c_api(jint type) {
	return LLEVENT_offerExtendedEvent(type, NULL, 0);
}

// -----------------------------------------------------------------------------
// Burst producers
// -----------------------------------------------------------------------------

/**
 * Number of RTOS tasks that offer bursts of events. Two tasks offer at the same time as each other and as the Java
 * threads, so the queue has several producers on several tasks.
 */
#define EVENT_TESTS_BURST_TASK_COUNT (2)

/**
 * Index of the producer that offers its burst from an interrupt handler, after the burst tasks.
 */
#define EVENT_TESTS_BURST_INTERRUPT_PRODUCER (EVENT_TESTS_BURST_TASK_COUNT)

#define EVENT_TESTS_BURST_PRODUCER_COUNT (EVENT_TESTS_BURST_TASK_COUNT + 1)

/**
 * Maximum number of events that the interrupt producer offers at each interrupt.
 */
#define EVENT_TESTS_BURST_OFFERS_PER_INTERRUPT (4)

/**
 * Payload lengths of the extended events of a burst. The largest one stays under the payload size of the extended
 * event allocator of every VEE Port.
 */
#define EVENT_TESTS_BURST_MIN_PAYLOAD (4)
#define EVENT_TESTS_BURST_MAX_PAYLOAD (48)

/**
 * Kinds of events of a burst, see TestCNatives.startBurst().
 */
#define EVENT_TESTS_BURST_SIMPLE   (0)
#define EVENT_TESTS_BURST_EXTENDED (1)
#define EVENT_TESTS_BURST_MIXED    (2)

typedef struct {
	OSAL_task_handle_t task_handle;
	OSAL_binary_semaphore_handle_t request_semaphore;
	bool started;
	int32_t type;
	int32_t count;
	int32_t mode;
	// Written by the producer, read by the Java threads.
	volatile int32_t next_sequence;
	volatile int32_t refused_count;
	volatile int32_t error_status;
	volatile bool done;
} burst_t;

OSAL_task_stack_declare(burst_task_stack_0, EVENT_TESTS_OFFER_TASK_STACK_SIZE);
OSAL_task_stack_declare(burst_task_stack_1, EVENT_TESTS_OFFER_TASK_STACK_SIZE);
static burst_t bursts[EVENT_TESTS_BURST_PRODUCER_COUNT];

/**
 * Offers the event of a sequence number. A simple event carries the sequence number as data. The payload of an
 * extended event is the sequence number in little endian, followed by the bytes (sequence + index), and its length
 * depends on the sequence number.
 */
static int32_t offer_burst_event(const burst_t *burst, int32_t sequence) {
	int32_t status;
	if ((EVENT_TESTS_BURST_EXTENDED == burst->mode) ||
	    ((EVENT_TESTS_BURST_MIXED == burst->mode) && (1 == (sequence & 1)))) {
		uint8_t payload[EVENT_TESTS_BURST_MAX_PAYLOAD];
		int32_t length = EVENT_TESTS_BURST_MIN_PAYLOAD +
		                 (sequence % ((EVENT_TESTS_BURST_MAX_PAYLOAD - EVENT_TESTS_BURST_MIN_PAYLOAD) + 1));

		payload[0] = (uint8_t)sequence;
		payload[1] = (uint8_t)(sequence >> 8);
		payload[2] = (uint8_t)(sequence >> 16);
		payload[3] = (uint8_t)(sequence >> 24);
		for (int32_t i = EVENT_TESTS_BURST_MIN_PAYLOAD; i < length; i++) {
			payload[i] = (uint8_t)(sequence + i);
		}
		status = LLEVENT_offerExtendedEvent(burst->type, (void *)payload, length);
	} else {
		status = LLEVENT_offerEvent(burst->type, sequence);
	}
	return status;
}

static void * burst_task_entry_point(void *args) {
	burst_t *burst = (burst_t *)args;
	while (1) {
		if (OSAL_OK != OSAL_binary_semaphore_take(&burst->request_semaphore, OSAL_INFINITE_TIME)) {
			// Semaphore failure: leave the task, the Java tests will detect it by timeout.
			break;
		}
		while (burst->next_sequence < burst->count) {
			int32_t status = offer_burst_event(burst, burst->next_sequence);
			if (ERR_FIFO_FULL == status) {
				// Let the Event Queue thread drain the queue, then offer the same event again.
				burst->refused_count++;
				(void)OSAL_sleep(1);
			} else if (NO_ERR == status) {
				burst->next_sequence++;
			} else {
				burst->error_status = status;
				break;
			}
		}
		burst->done = true;
	}
	return NULL;
}

static bool start_burst_task(int32_t producer) {
	burst_t *burst = &bursts[producer];
	if (!burst->started) {
		OSAL_status_t task_status = OSAL_ERROR;
		OSAL_status_t semaphore_status = OSAL_binary_semaphore_create((uint8_t *)"TestEventBurstSem", 0,
		                                                              &burst->request_semaphore);
		if (OSAL_OK == semaphore_status) {
			task_status = OSAL_task_create((OSAL_task_entry_point_t)burst_task_entry_point,
			                               (uint8_t *)"TestEventBurst",
			                               (0 == producer) ? burst_task_stack_0 : burst_task_stack_1,
			                               EVENT_TESTS_OFFER_TASK_PRIORITY, (void *)burst, &burst->task_handle);
		}
		if ((OSAL_OK == semaphore_status) && (OSAL_OK == task_status)) {
			burst->started = true;
			burst->done = true;
		} else {
			SNI_throwNativeException(SNI_ERROR, "Cannot create a testsuite burst task");
		}
	}
	return burst->started;
}

#if defined(EVENT_TESTS_INTERRUPT_PRODUCER) && (1 == EVENT_TESTS_INTERRUPT_PRODUCER)

void EVENT_TESTS_interrupt_handler(void) {
	burst_t *burst = &bursts[EVENT_TESTS_BURST_INTERRUPT_PRODUCER];
	for (int32_t i = 0; (i < EVENT_TESTS_BURST_OFFERS_PER_INTERRUPT) && !burst->done; i++) {
		int32_t status = offer_burst_event(burst, burst->next_sequence);
		if (ERR_FIFO_FULL == status) {
			// Offer the same event again at the next interrupt.
			burst->refused_count++;
			break;
		} else if (NO_ERR == status) {
			burst->next_sequence++;
			if (burst->next_sequence >= burst->count) {
				burst->done = true;
			}
		} else {
			burst->error_status = status;
			burst->done = true;
		}
	}
	if (burst->done) {
		EVENT_TESTS_interrupt_stop();
	}
}

#endif // EVENT_TESTS_INTERRUPT_PRODUCER

jboolean EVENT_TESTS_IMPL_start_burst(jint producer, jint type, jint count, jint mode) {
	jboolean request_sent = JFALSE;
	bool producer_ready = false;
	if ((0 <= producer) && (EVENT_TESTS_BURST_TASK_COUNT > producer)) {
		producer_ready = start_burst_task(producer);
	}
#if defined(EVENT_TESTS_INTERRUPT_PRODUCER) && (1 == EVENT_TESTS_INTERRUPT_PRODUCER)
	if (EVENT_TESTS_BURST_INTERRUPT_PRODUCER == producer) {
		if (!bursts[producer].started) {
			bursts[producer].started = true;
			bursts[producer].done = true;
		}
		producer_ready = true;
	}
#endif
	if (producer_ready && bursts[producer].done) {
		burst_t *burst = &bursts[producer];
		burst->type = type;
		burst->count = count;
		burst->mode = mode;
		burst->next_sequence = 0;
		burst->refused_count = 0;
		burst->error_status = NO_ERR;
		burst->done = (0 >= count);
		if (EVENT_TESTS_BURST_TASK_COUNT > producer) {
			(void)OSAL_binary_semaphore_give(&burst->request_semaphore);
		}
#if defined(EVENT_TESTS_INTERRUPT_PRODUCER) && (1 == EVENT_TESTS_INTERRUPT_PRODUCER)
		else if (!burst->done) {
			EVENT_TESTS_interrupt_start();
		}
#endif
		request_sent = JTRUE;
	}
	return request_sent;
}

jboolean EVENT_TESTS_IMPL_is_burst_done(jint producer) {
	return ((0 <= producer) && (EVENT_TESTS_BURST_PRODUCER_COUNT > producer) && bursts[producer].done) ? JTRUE : JFALSE;
}

jint EVENT_TESTS_IMPL_get_burst_refused_count(jint producer) {
	return ((0 <= producer) && (EVENT_TESTS_BURST_PRODUCER_COUNT > producer)) ? bursts[producer].refused_count : 0;
}

jint EVENT_TESTS_IMPL_get_burst_error_status(jint producer) {
	return ((0 <= producer) && (EVENT_TESTS_BURST_PRODUCER_COUNT > producer)) ? bursts[producer].error_status : NO_ERR;
}

jboolean EVENT_TESTS_IMPL_is_resume_pending(void) {
	return SNI_isResumePending(SNI_getCurrentJavaThreadID()) ? JTRUE : JFALSE;
}

#ifdef __cplusplus
}
#endif
