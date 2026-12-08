/* syncreq.c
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

#include "syncreq.h"

int
qwm_sync_can_request (const struct qwm_sync *s)
{
    /* Guard against signed overflow in qwm_sync_begin(). */
    return s->supported && s->counter != 0 && !s->pending && !s->timed_out && s->serial < INT64_MAX;
}

int64_t
qwm_sync_begin (struct qwm_sync *s)
{
    /* EWMH 6.2: the value must not be 0. */
    s->serial++;
    if (s->serial == 0)
        s->serial++;
    s->pending = 1;
    return s->serial;
}

qwm_sync_result
qwm_sync_alarm (struct qwm_sync *s, int64_t value)
{
    if (value < s->serial)
        return QWM_SYNC_IGNORE;

    /* Advance serial to match a counter that jumped ahead so the next alarm waits. */
    if (value > s->serial)
        s->serial = value;

    if (s->pending)
    {
        s->pending = 0;
        return QWM_SYNC_ANSWERED;
    }

    if (s->timed_out)
    {
        s->timed_out = 0;
        return QWM_SYNC_CAUGHT_UP;
    }

    return QWM_SYNC_IGNORE;
}

int
qwm_sync_timeout (struct qwm_sync *s, int64_t serial)
{
    if (!s->pending || s->serial != serial)
        return 0;

    s->pending = 0;
    s->timed_out = 1;
    return 1;
}

void
qwm_sync_release (struct qwm_sync *s)
{
    s->pending = 0;
}

void
qwm_sync_set_counter (struct qwm_sync *s, unsigned long counter)
{
    if (s->counter == counter)
        return;

    s->counter = counter;
    s->pending = 0;
    s->timed_out = 0;

    if (s->serial == INT64_MAX)
        s->serial = 0;
}

uint32_t
qwm_sync_low (int64_t v)
{
    return (uint32_t) ((uint64_t) v & 0xffffffffu);
}

int32_t
qwm_sync_high (int64_t v)
{
    return (int32_t) (uint32_t) ((uint64_t) v >> 32);
}

int64_t
qwm_sync_value (int32_t high, uint32_t low)
{
    return (int64_t) (((uint64_t) (uint32_t) high << 32) | low);
}
