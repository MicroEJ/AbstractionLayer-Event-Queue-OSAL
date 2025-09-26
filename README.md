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

This implementation has a configuration file, [event_configuration.h](src/main/c/inc/event_configuration.h).

# Usage

1. These sources can be included in the VEE Port with the method you prefer, by using this repository as a submodule or by doing a copy of the sources in the VEE Port repository.

2. The configuration file `event_configuration.h` stores the default values of the abstraction layer configuration. The Event Queue size is set with the macro `LLEVENT_QUEUE_SIZE`, the default value is 100.
   If you want to update a configuration, please edit or create the file `veeport_configuration.h` and set the desired value. This setting overwrites the content of `event_configuration.h`.
   If your VEE Port does not print logs using printf, the trace redirection macro `LLEVENT_ERROR_TRACE` can be updated in `veeport_configuration.h`.

# Requirements

N/A

# Validation

This Abstraction Layer implementation can be validated in the target Board Support Package using the [MicroEJ Event Queue Validation](https://github.com/MicroEJ/VEEPortQualificationTools/tree/master/tests/event-queue) Platform Qualification Tools project.

Here is a non exhaustive list of tested environments:

- Hardware
  - NXP i.MX93  Linux
  - NXP RT1170  FreeRTOS
  - NXP RT1170  Zephyr
  - STM32U5G9ZJ Threadx
- Compilers / development environments:
  - GCC 11.4.0 Linux
  - GCC 12.2.0 Zephyr
  - IAR Embedded Workbench 9.60.4

# MISRA Compliance

This Abstraction Layer implementation is MISRA-compliant (MISRA C:2012) with some noted exception.
It has been verified with Cppcheck v2.13. Here is the list of deviations from MISRA standard:

| Deviation  | Category  | Justification                                                                                                   |
|:----------:|:---------:|:--------------------------------------------------------------------------------------------------------------- |
|  Rule 8.4  |  Required | A compatible declaration is defined in headers provided by the VEE Port.                                        |
|  Rule 8.7  |  Advisory | API function, external linkage mandatory.                                                                       |
|  Rule 8.9  |  Advisory | Threadx RTOS requires to have the thread structure and thread name in global access, not in the stack.          |
|  Rule 11.5 |  Required | Conversion from void* to another pointer type necessary to be configurable.                                     |
|  Rule 11.6 |  Required | conversion to void* necessary as we use the queue to only send one integer                                      |
|  Rule 17.7 |  Advisory | Unused non-void returned type, the use of returned values of debug traces is not necessary.                     |
|  Rule 7.2  |  Required | To be fixed in another module API (OSAL)                                                                        |
|  Rule 7.4  |  Required | To be fixed in another module API (OSAL)                                                                        |
|  Rule 11.8 |  Required | To be fixed in another module API (OSAL)                                                                        |


# Dependencies

- MicroEJ Architecture `8.x` or higher.
- OSAL headers `1.0.3` or higher

# Source

N/A

# Restrictions

The current version of this Event Queue port does not support sending events from an interrupt.

---
_Copyright 2025 MicroEJ Corp. All rights reserved._
_Use of this source code is governed by a BSD-style license that can be found with this software._
