/* syncreq.h
 *
 * Copyright (c) 2026 Apple Inc. All Rights Reserved.
 *
 * @APPLE_LICENSE_HEADER_START@
 *
 * This file contains Original Code and/or Modifications of Original Code
 * as defined in and that are subject to the Apple Public Source License
 * Version 2.0 (the 'License'). You may not use this file except in
 * compliance with the License. Please obtain a copy of the License at
 * http://www.opensource.apple.com/apsl/ and read it before using this
 * file.
 *
 * The Original Code and all software distributed under the License are
 * distributed on an 'AS IS' basis, WITHOUT WARRANTY OF ANY KIND, EITHER
 * EXPRESS OR IMPLIED, AND APPLE HEREBY DISCLAIMS ALL SUCH WARRANTIES,
 * INCLUDING WITHOUT LIMITATION, ANY WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE, QUIET ENJOYMENT OR NON-INFRINGEMENT.
 * Please see the License for the specific language governing rights and
 * limitations under the License.
 *
 * @APPLE_LICENSE_HEADER_END@
 */

/* _NET_WM_SYNC_REQUEST (EWMH 1.5, section 6.2) state machine, kept X11-free for standalone unit testing. */

#ifndef QWM_SYNCREQ_H
#define QWM_SYNCREQ_H

#include <stdint.h>

struct qwm_sync {
    unsigned long counter;      /* first XID of _NET_WM_SYNC_REQUEST_COUNTER, or 0 */
    unsigned long alarm;        /* XSyncAlarm on counter, or 0 (owned by caller) */
    int64_t serial;             /* last requested value, or highest observed counter value */
    unsigned supported :1;      /* WM_PROTOCOLS lists _NET_WM_SYNC_REQUEST */
    unsigned pending :1;        /* waiting for a reply to the current request */
    unsigned timed_out :1;      /* paused after timeout until client catches up */
};

typedef enum {
    QWM_SYNC_IGNORE = 0,        /* stale value, or no request is pending */
    QWM_SYNC_ANSWERED,          /* pending request was answered */
    QWM_SYNC_CAUGHT_UP,         /* late reply after timeout; requests may resume */
} qwm_sync_result;

/* Return nonzero if a new sync request can be sent. */
extern int qwm_sync_can_request (const struct qwm_sync *s);

/* Start a request and return its nonzero serial. Caller must check qwm_sync_can_request() first. */
extern int64_t qwm_sync_begin (struct qwm_sync *s);

/* Handle an alarm reporting VALUE on the counter, advancing serial if VALUE is higher. */
extern qwm_sync_result qwm_sync_alarm (struct qwm_sync *s, int64_t value);

/* Handle timeout for SERIAL. Returns nonzero and enters timed-out state if SERIAL is still pending. */
extern int qwm_sync_timeout (struct qwm_sync *s, int64_t serial);

/* Cancel a pending wait without marking the window timed out. */
extern void qwm_sync_release (struct qwm_sync *s);

/* Update the window's counter (0 for none), resetting pending and timeout state on change. */
extern void qwm_sync_set_counter (struct qwm_sync *s, unsigned long counter);

/* EWMH 6.2: data.l[2] holds the low 32 bits of the value, data.l[3] the high 32 bits. */
extern uint32_t qwm_sync_low (int64_t v);
extern int32_t qwm_sync_high (int64_t v);
extern int64_t qwm_sync_value (int32_t high, uint32_t low);

#endif /* QWM_SYNCREQ_H */
