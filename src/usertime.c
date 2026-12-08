/* usertime.c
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

#include "usertime.h"

#include <string.h>

int
qwm_time_before (uint32_t a, uint32_t b)
{
    /* The server puts a 32-bit client time within half the range of now (dix ClientTimeToServerTime). */
    return (int32_t) (a - b) < 0;
}

int
qwm_time_far (uint32_t a, uint32_t b)
{
    /* quartz-wm has no clock for "now", and a reference that is weeks old compares wrong. Such a pair fails open. */
    return (uint32_t) (a - b) >= (1u << 30) && (uint32_t) (b - a) >= (1u << 30);
}

void
qwm_user_time_note (struct qwm_user_time *u, uint32_t t)
{
    /* 0 means "do not focus at map". GTK also writes it after a WM_TAKE_FOCUS with CurrentTime. */
    if (t == 0)
        return;

    /* Each caller gives the time of a real event, so a far "older" time means that LAST is weeks old. */
    if (!u->last_valid || qwm_time_before (u->last, t) || qwm_time_far (u->last, t))
    {
        u->last = t;
        u->last_valid = 1;
    }
}

uint32_t
qwm_user_time_clamp (uint32_t value, uint32_t event_time)
{
    /* A user time is never later than the PropertyNotify that reports it. A time in the future must not refuse every
     * later window.
     */
    if (qwm_time_before (event_time, value))
        return event_time;
    return value;
}

void
qwm_user_time_note_reported (struct qwm_user_time *u, uint32_t value, uint32_t event_time)
{
    uint32_t t;

    if (value == 0)
        return;

    t = qwm_user_time_clamp (value, event_time);

    /* The client sets VALUE, so a time weeks before the event is wrong. It must not replace LAST through the far rule
     * of qwm_user_time_note.
     */
    if (qwm_time_far (t, event_time))
        return;

    qwm_user_time_note (u, t);
}

void
qwm_user_time_set_inactive (struct qwm_user_time *u, uint32_t t)
{
    if (t == 0)
    {
        u->inactive_valid = 0;
        return;
    }

    u->inactive = t;
    u->inactive_valid = 1;
}

static int
stale (const struct qwm_user_time *u, uint32_t t)
{
    return u->last_valid && !qwm_time_far (t, u->last) && qwm_time_before (t, u->last);
}

static int
left (const struct qwm_user_time *u, uint32_t t, int xquartz_active)
{
    /* No X input reaches the server while XQuartz is inactive, so a time that is not after the switch is from before
     * the user left. The test is strict because the IsInactive time can be as old as the last X input.
     */
    return !xquartz_active && u->inactive_valid && !qwm_time_far (t, u->inactive)
        && !qwm_time_before (u->inactive, t);
}

qwm_map_focus
qwm_user_time_map (const struct qwm_user_time *u, int has_user_time, uint32_t user_time, int zero_from_wm,
                   int xquartz_active)
{
    if (!has_user_time)
        return QWM_MAP_FOCUS;

    if (user_time == 0)
    {
        /* GTK copies the time of a WM_TAKE_FOCUS to the property, so this 0 is quartz-wm's own CurrentTime. */
        if (zero_from_wm)
            return QWM_MAP_FOCUS;
        return QWM_MAP_NO_FOCUS;
    }

    /* A window from before the user left gets no X focus: with it, the window holds the keyboard on the return of
     * the user, and its mark clears at once.
     */
    if (stale (u, user_time) || left (u, user_time, xquartz_active))
        return QWM_MAP_REFUSE;

    return QWM_MAP_FOCUS;
}

qwm_activate
qwm_user_time_activate (const struct qwm_user_time *u, long source, uint32_t timestamp, int from_active_window,
                        int xquartz_active)
{
    /* A pager acts for the user, and source 0 is the old protocol. An unknown source counts as old. */
    if (source != 1)
        return QWM_ACTIVATE_HONOR;

    if (timestamp == 0)
        return QWM_ACTIVATE_HONOR;

    /* Focus moves inside the application that has it (EWMH 3.8). */
    if (from_active_window && xquartz_active)
        return QWM_ACTIVATE_HONOR;

    if (stale (u, timestamp) || left (u, timestamp, xquartz_active))
        return QWM_ACTIVATE_REFUSE;

    return QWM_ACTIVATE_HONOR;
}

void
qwm_id_ring_note (struct qwm_id_ring *r, unsigned long id)
{
    if (id == 0)
        return;

    /* A refocus of one window must not push the other windows out. */
    qwm_id_ring_forget (r, id);

    if (r->n == QWM_ID_RING_SIZE)
    {
        memmove (&r->ids[0], &r->ids[1], (QWM_ID_RING_SIZE - 1) * sizeof (r->ids[0]));
        r->n--;
    }

    r->ids[r->n++] = id;
}

int
qwm_id_ring_has (const struct qwm_id_ring *r, unsigned long id)
{
    unsigned i;

    if (id == 0)
        return 0;

    for (i = 0; i < r->n; i++)
    {
        if (r->ids[i] == id)
            return 1;
    }

    return 0;
}

void
qwm_id_ring_forget (struct qwm_id_ring *r, unsigned long id)
{
    unsigned i;

    for (i = 0; i < r->n; i++)
    {
        if (r->ids[i] == id)
        {
            memmove (&r->ids[i], &r->ids[i + 1], (r->n - i - 1) * sizeof (r->ids[0]));
            r->n--;
            return;
        }
    }
}
