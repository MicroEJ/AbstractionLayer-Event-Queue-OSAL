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
 * @brief LLEVENT implementation over OSAL.
 * @author MicroEJ Developer Team
 * @version 2.0.0
 */

#include "LLEVENT.h"
#include "LLEVENT_impl.h"

// -----------------------------------------------------------------------------
// Macros and Defines
// -----------------------------------------------------------------------------

#define DATA_LENGTH_MASK        0xFFFFFF
#define MAX_TYPE_ID             128

// -----------------------------------------------------------------------------
// Public function definition
// -----------------------------------------------------------------------------

int32_t LLEVENT_offerEvent(int32_t type, int32_t data) {
	// Check the validity of the arguments.
	bool check_parameters = (type >= (int32_t)0) && (type < (int32_t)MAX_TYPE_ID) &&
	                        ((data & (int32_t)DATA_LENGTH_MASK) == data);

	bool event_sent = false;

	if (check_parameters) {
		// Try to offer the event.
		event_sent = ((jboolean)JTRUE == LLEVENT_IMPL_offer_event(type, data));
	}

	// Set the status to return.
	int32_t status;
	if (!check_parameters) {
		status = ERR_WRONG_ARGS;
	} else if (!event_sent) {
		status = ERR_FIFO_FULL;
	} else {
		status = NO_ERR;
	}

	return status;
}

int32_t LLEVENT_offerExtendedEvent(int32_t type, void *data, int32_t data_length) {
	//Check the validity of the arguments.
	bool check_parameters = (type >= (int32_t)0) && (type < (int32_t)MAX_TYPE_ID) &&
	                        ((data_length & (int32_t)DATA_LENGTH_MASK) == data_length);

	bool event_sent = false;

	if (check_parameters) {
		// Try to offer the extended event.
		// cppcheck-suppress [misra-c2012-11.5]: LLEVENT.h gives the data as void *, LLEVENT_impl.h as jbyte *.
		event_sent = ((jboolean)JTRUE == LLEVENT_IMPL_offer_extended_event(type, (jbyte *)data, data_length));
	}

	// Set the status to return.
	int32_t status;
	if (!check_parameters) {
		status = ERR_WRONG_ARGS;
	} else if (!event_sent) {
		status = ERR_FIFO_FULL;
	} else {
		status = NO_ERR;
	}

	return status;
}
