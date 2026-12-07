/* attention.c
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

#include "attention.h"

int
qwm_attention_change_demands (struct qwm_attention *a, long action, int seen)
{
    unsigned want;

    switch (action)
    {
    case QWM_NET_WM_STATE_REMOVE:
        want = 0;
        break;
    case QWM_NET_WM_STATE_ADD:
        want = 1;
        break;
    case QWM_NET_WM_STATE_TOGGLE:
        want = !a->demands;
        break;
    default:
        return 0;
    }

    /* EWMH lets the WM clear the state when the window got the attention, and this window has it now. */
    if (want && seen)
        return 0;

    if (a->demands == want)
        return 0;
    a->demands = want;
    return 1;
}

void
qwm_attention_set_urgent (struct qwm_attention *a, int urgent, int seen)
{
    /* A WM_HINTS change of another field repeats the old value. It must not ask again. */
    if (a->urgent == (urgent != 0))
        return;

    a->urgent = urgent != 0;
    a->urgent_seen = a->urgent && seen;
}

int
qwm_attention_seen (struct qwm_attention *a)
{
    int changed = a->demands;

    a->demands = 0;
    /* The WM cannot clear the client's UrgencyHint, so it records that the user saw the window. */
    if (a->urgent)
        a->urgent_seen = 1;
    return changed;
}

qwm_attention_level
qwm_attention_level_of (const struct qwm_attention *a, int urgency_critical)
{
    if (a->urgent && !a->urgent_seen)
        return urgency_critical ? QWM_ATTENTION_CRITICAL : QWM_ATTENTION_INFORMATIONAL;
    if (a->demands)
        return QWM_ATTENTION_INFORMATIONAL;
    return QWM_ATTENTION_NONE;
}

int
qwm_attention_level_to_send (qwm_attention_level level, qwm_attention_level published, int new_ask)
{
    if (level == QWM_ATTENTION_NONE)
        return published == QWM_ATTENTION_NONE ? -1 : QWM_ATTENTION_NONE;
    if (new_ask || level > published)
        return level;
    return level < published ? QWM_ATTENTION_NONE : -1;
}
