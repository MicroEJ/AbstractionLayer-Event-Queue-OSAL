<!--
	Markdown
-->
![ARCH](https://shields.microej.com/endpoint?url=https://repository.microej.com/packages/badges/arch_8.3.json)

# Overview

Low Level MicroEJ Event Queue API implementation over OSAL.

This component implements the `LLEVENT` Low Level API for MicroEJ Platforms implementing OSAL.

See the MicroEJ documentation for a description of the `LLEVENT` functions:
- [LLEVENT: Event Queue](https://docs.microej.com/en/latest/VEEPortingGuide/appendix/llapi.html#llevent-event-queue)
- [Event Queue: Installation](https://docs.microej.com/en/latest/VEEPortingGuide/packEventQueue.html#installation)
- [Event Queue functional architecture](https://docs.microej.com/en/latest/ApplicationDeveloperGuide/eventQueue.html#event-queue)

This implementation has a configuration file, [event_configuration.h](inc/event_configuration.h).

Each event, simple or extended, takes one item of an OSAL queue. An extended event also takes a block, sized to its data, from the allocator of [event_allocator.h](inc/event_allocator.h). The offer of an extended event then posts the address of this block, so a full queue never holds a part of an event.

# Usage

1. Add the sources to the VEE Port, as a submodule of this repository or as a copy:
   - `inc/event_allocator.h` and `inc/event_configuration.h`;
   - `src/LLEVENT.c`, `src/LLEVENT_impl.c` and `src/event_allocator_slab.c`.

   With CMake, set the `target` variable to the CMake target of the VEE Port, then include the `CMakeLists.txt` file at the root of this repository. This file adds the sources and the include directory to this target.

   With Zephyr, fetch this repository with west as a Zephyr module, see [Zephyr Module](#zephyr-module).

2. To change a configuration, define its macro in the `veeport_configuration.h` file of the VEE Port. This value replaces the default value of `event_configuration.h`:

   | Macro | Default | Description |
   | --- | --- | --- |
   | `LLEVENT_QUEUE_SIZE` | `64` | The maximum number of events, simple or extended, in the queue. |
   | `LLEVENT_USE_ATOMICS` | `0` | `0` protects the state of the event queue with the lock of AbstractionLayer-Core. `1` protects it with the C11 atomics: the compiler must build the sources as C11, and the atomics on 32-bit integers must be lock-free. |
   | `LLEVENT_USE_DEFAULT_ALLOCATOR` | `1` | `1` allocates the extended events from the slab of AbstractionLayer-Core. `0` when the VEE Port implements `event_allocator.h`. |
   | `LLEVENT_EXTENDED_EVENT_MAX_SIZE` | None | The largest payload of an extended event, in bytes. The default allocator needs it: the build stops until the VEE Port defines it. |
   | `LLEVENT_EXTENDED_EVENT_BLOCK_COUNT` | `LLEVENT_QUEUE_SIZE + 1` | The number of blocks of the default allocator. |
   | `LLEVENT_LOG_MODULE_NAME` | `"event-queue"` | The name of the log module of the event queue. |
   | `LLEVENT_LOG_LEVEL` | `VEEPORT_LOGGER_LEVEL_ERR` | The verbosity of the event queue. |

3. Select the allocator of the extended events. The default allocator reserves `LLEVENT_EXTENDED_EVENT_BLOCK_COUNT` blocks at build time in a slab of AbstractionLayer-Core. Each block takes 4 bytes plus `LLEVENT_EXTENDED_EVENT_MAX_SIZE` bytes, rounded up to a multiple of the size of a pointer, and the offer of a larger extended event fails. To use another allocator, set `LLEVENT_USE_DEFAULT_ALLOCATOR` to `0` and implement the three functions of `event_allocator.h`. The address of each block must be even.

4. To offer events from an interrupt handler:
   - the OSAL queue must accept a post from an interrupt handler;
   - when `LLEVENT_USE_ATOMICS` is `0`, the `VEEPORT_LOCK_*` macros must map onto a primitive that an interrupt handler can take, such as a spinlock or an interrupt mask;
   - for an extended event, the allocator must be safe to call from an interrupt handler. The default allocator is safe when the `VEEPORT_LOCK_*` macros, or the `VEEPORT_SLAB_*` macros, map onto a primitive that an interrupt handler can take.

# Zephyr Module

With Zephyr, fetch this repository with west. The `zephyr/module.yml` file declares it as the Zephyr module `microej-event-queue`, with no build files: Zephyr only gives its folder in the `ZEPHYR_MICROEJ_EVENT_QUEUE_MODULE_DIR` CMake variable. The CMake files of the VEE Port find the sources with this variable, then follow the [Usage](#usage) and the [Validation](#validation) sections. The VEE Port also declares the Kconfig options.

# Requirements

None.

# Validation

Validate this Abstraction Layer implementation in the target Board Support Package with the Event Queue testsuite of the Event Queue Pack.

The testsuite calls native methods that offer events from C. The testsuite declares them in `EventQueueTestsuiteNatives_impl.h`, which the SDK copies into the folder of the VEE Port header files. This component implements them over OSAL in the `testsuite` folder. Add them to the BSP only to run the testsuite:

1. Add `testsuite/src/EventQueueTestsuiteNatives_impl.c` to the sources, and `testsuite/inc` and the folder of the VEE Port header files to the include path. With CMake, set the `target` variable, then include `testsuite/CMakeLists.txt`. With Zephyr, the CMake file of the VEE Port includes it, see [Zephyr Module](#zephyr-module).
2. Define these macros in the `veeport_configuration.h` file of the VEE Port, or as compile definitions of this source file:

   | Macro | Default | Description |
   | --- | --- | --- |
   | `EVENT_TESTS_OFFER_TASK_PRIORITY` | None | The priority of the OSAL tasks that offer events. It must be less urgent than the priority of the MicroEJ Core Engine task. Each RTOS orders its priority numbers in its own way, so the build stops until the VEE Port defines it. The natives also read the deprecated name `TESTEVENT_OFFER_TASK_PRIORITY`, with a warning. |
   | `EVENT_TESTS_OFFER_TASK_STACK_SIZE` | `2048` | The stack size of each of these tasks, in bytes. The natives also read the deprecated name `TESTEVENT_OFFER_TASK_STACK_SIZE`, with a warning. |
   | `EVENT_TESTS_INTERRUPT_PRODUCER` | Not defined | `1` to also offer events from an interrupt handler. |

3. With `EVENT_TESTS_INTERRUPT_PRODUCER` set to `1`, implement `EVENT_TESTS_interrupt_start()` and `EVENT_TESTS_interrupt_stop()` of `EventQueueTestsuiteNatives.h`. They start and stop a periodic interrupt, such as a hardware timer, whose handler calls `EVENT_TESTS_interrupt_handler()`. `EVENT_TESTS_interrupt_stop()` must accept a call from this handler.

Here is a non exhaustive list of tested environments:

- Linux x86, GCC.

# MISRA Compliance

This Abstraction Layer implementation is MISRA-compliant (MISRA C:2012) with some noted exceptions.
It has been verified with Cppcheck v2.19, in the two configurations of `LLEVENT_USE_ATOMICS`. Here is the list of deviations from MISRA standard:

| Deviation  | Category  | Justification |
|:----------:|:---------:|:------------- |
|  Rule 7.4  |  Required | False positive: a string literal initializes an array, not a pointer. |
|  Rule 8.7  |  Advisory | API function, external linkage mandatory. |
|  Rule 8.9  |  Advisory | `OSAL_queue_declare()` declares the storage of the queue at file scope: the queue lives as long as the application. |
|  Rule 11.4 |  Advisory | A queue item holds the address of an extended event block, and its bit 0 tags a simple event. |
|  Rule 11.5 |  Advisory | The allocator returns a `void *` block, and `LLEVENT_offerExtendedEvent()` passes its `void *` data as the `jbyte *` of the Low Level API. |
|  Rule 11.6 |  Required | The OSAL queue carries each item as a `void *`. |
|  Rule 17.3 | Mandatory | False positive: before C11, a static assertion declares a function that stops the build when the condition is false, and Cppcheck reads that declaration as a function call. |
|  Rule 19.2 |  Advisory | A union converts the bits of a `jlong` to a `jdouble`, and of a `jint` to a `jfloat`. |
|  Rule 21.6 |  Required | The logger prints with `printf()` by default. |

# Dependencies

- MicroEJ Architecture `8.x` or higher.
- Event Queue Pack `3.3.0` or higher, for `LLEVENT.h` and `LLEVENT_impl.h`.
- Event Queue testsuite `3.3.0` or higher, for `EventQueueTestsuiteNatives_impl.h`. Only the native methods of the testsuite need it.
- [AbstractionLayer-Core](https://github.com/MicroEJ/AbstractionLayer-Core) `2.0.0` or higher.
- OSAL headers `1.0.3` or higher.

# Source

N/A

# Restrictions

A native method that a listener calls, and that suspends the thread of the listener, may return at once when a producer offered an event while the listener ran.

---
_Copyright 2025-2026 MicroEJ Corp. All rights reserved._
_Use of this source code is governed by a BSD-style license that can be found with this software._
_Build: 7E4D1F7C_
