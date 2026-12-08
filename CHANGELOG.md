# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.0.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [2.0.0] - 2026-12-08

### Known Issues

- A native method that a listener calls, and that suspends the thread of the listener, may return at once when a producer offered an event while the listener ran.

### Added

- Add the offer of events from an interrupt handler, when the OSAL queue and the lock of AbstractionLayer-Core of the VEE Port accept a call from an interrupt handler.
- Add `event_allocator.h`, which lets the VEE Port choose the allocator of the extended events, and a default allocator over the slab of AbstractionLayer-Core. Set `LLEVENT_USE_DEFAULT_ALLOCATOR` to 0 to use another allocator.
- Add `LLEVENT_USE_ATOMICS`, which protects the state of the event queue with the C11 atomics instead of a lock.
- Add the native methods of the Event Queue testsuite.
- Add CMake files that add the sources of this component to a CMake target.
- Add `zephyr/module.yml`, which declares this repository as the Zephyr module `microej-event-queue`. The module has no build files: the Zephyr VEE Port builds the sources.

### Changed

- Move the sources from `src/main/c` to the `inc` and `src` folders at the root of the repository. Migration: update the paths of the sources and of the include directory in the build of the VEE Port.
- Require AbstractionLayer-Core 2.0.0 and the Event Queue Pack 3.3.0. Migration: add AbstractionLayer-Core to the VEE Port, and define the `VEEPORT_LOCK_*` macros and `LLEVENT_EXTENDED_EVENT_MAX_SIZE` in `veeport_configuration.h`.
- Make `LLEVENT_QUEUE_SIZE` count events, simple or extended, instead of 32-bit words, and set its default to 64. Migration: set `LLEVENT_QUEUE_SIZE` to the number of events that the queue must hold.
- Log through the logger of AbstractionLayer-Core. Migration: set the level with `LLEVENT_LOG_LEVEL` in `veeport_configuration.h`.

### Removed

- Remove `LLEVENT_ERROR_TRACE`. Migration: set the logger of AbstractionLayer-Core in place of this macro.
- Remove `event_helper.h`.

### Fixed

- Fix the queue staying out of sync after an extended event did not fit in it.
- Fix the queue staying out of sync when a listener throws before it reads all the data of an extended event.
- Fix events left in the queue when a producer offers them while the Event Queue thread goes to sleep.
- Fix the read past the end of the buffer of the producer when the length of an extended event is not a multiple of 4 bytes.
- Fix `EventDataReader.read()` writing outside the array for an invalid offset or length.

## [1.0.0] - 2025-09-26

- Initial revision.

---
_Copyright 2025-2026 MicroEJ Corp. All rights reserved._
_Use of this source code is governed by a BSD-style license that can be found with this software._
_Build: 7E4D1F7C_
