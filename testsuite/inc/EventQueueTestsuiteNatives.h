/*
 * C
 *
 * Copyright 2024-2026 MicroEJ Corp. All rights reserved.
 * Use of this source code is governed by a BSD-style license that can be found with this software.
 * Build: 7E4D1F7C
 */
#ifndef EVENT_QUEUE_TESTSUITE_NATIVES_H
#define EVENT_QUEUE_TESTSUITE_NATIVES_H

/*
 * The VEE Port defines the EVENT_TESTS_* macros in its configuration file, or as compile definitions of the natives
 * and of the source that implements the interrupt producer.
 */
#if defined __has_include
#if __has_include("veeport_configuration.h")
#include "veeport_configuration.h"
#endif // __has_include("veeport_configuration.h")
#else
#include "veeport_configuration.h"
#endif // defined __has_include

/*
 * The native methods of the Event Queue testsuite. The testsuite holds this header, and the SDK copies it into the
 * folder of the VEE Port header files.
 */
#include "EventQueueTestsuiteNatives_impl.h"

#if defined(EVENT_TESTS_INTERRUPT_PRODUCER) && (1 == EVENT_TESTS_INTERRUPT_PRODUCER)

/*
 * A VEE Port that defines EVENT_TESTS_INTERRUPT_PRODUCER to 1 lets the testsuite offer a burst of events from an
 * interrupt handler. It implements EVENT_TESTS_interrupt_start() and EVENT_TESTS_interrupt_stop() around an
 * interrupt source, such as a timer, whose handler calls EVENT_TESTS_interrupt_handler().
 */

/**
 * Starts the periodic interrupt that calls EVENT_TESTS_interrupt_handler(). The VEE Port implements it.
 */
void EVENT_TESTS_interrupt_start(void);

/**
 * Stops the periodic interrupt. EVENT_TESTS_interrupt_handler() calls it once its burst is offered. The VEE Port
 * implements it, and it must accept a call from the interrupt handler.
 */
void EVENT_TESTS_interrupt_stop(void);

/**
 * Offers the next events of the burst of the interrupt producer. The interrupt handler of the VEE Port calls it.
 */
void EVENT_TESTS_interrupt_handler(void);

#endif // EVENT_TESTS_INTERRUPT_PRODUCER

#endif // EVENT_QUEUE_TESTSUITE_NATIVES_H
