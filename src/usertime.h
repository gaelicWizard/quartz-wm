/* usertime.h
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

/* The focus-stealing prevention rules for _NET_WM_USER_TIME and _NET_ACTIVE_WINDOW. They need no X connection, so a
 * standalone test can run them.
 */

#ifndef QWM_USERTIME_H
#define QWM_USERTIME_H

#include <stdint.h>

/* The global reference. X server times are 32-bit milliseconds that wrap. */
struct qwm_user_time {
    uint32_t last;              /* latest user time that quartz-wm knows of */
    uint32_t inactive;          /* time of the last AppleWM IsInactive event */
    unsigned last_valid :1;
    unsigned inactive_valid :1;
};

typedef enum {
    QWM_MAP_FOCUS,              /* X focus, and activation of X11.app if wm_focus_on_new_window */
    QWM_MAP_NO_FOCUS,           /* user time 0: no X focus, no activation, no mark */
    QWM_MAP_REFUSE,             /* no X focus, no activation, a mark */
} qwm_map_focus;

typedef enum {
    QWM_ACTIVATE_HONOR,
    QWM_ACTIVATE_REFUSE,        /* no focus, a mark */
} qwm_activate;

/* Return nonzero when A is before B. Equal is not before. */
extern int qwm_time_before (uint32_t a, uint32_t b);

/* Return nonzero when A and B are 2^30 ms or more apart, in either direction. */
extern int qwm_time_far (uint32_t a, uint32_t b);

/* Raise LAST to T. 0 never raises it. T must be the time of a real event. */
extern void qwm_user_time_note (struct qwm_user_time *u, uint32_t t);

/* Return VALUE, or EVENT_TIME when VALUE is after it. */
extern uint32_t qwm_user_time_clamp (uint32_t value, uint32_t event_time);

/* Raise LAST to VALUE, a client value that a PropertyNotify at EVENT_TIME reports. */
extern void qwm_user_time_note_reported (struct qwm_user_time *u, uint32_t value, uint32_t event_time);

extern void qwm_user_time_set_inactive (struct qwm_user_time *u, uint32_t t);

/* Decide the focus of a new window. HAS_USER_TIME is nonzero when the window has _NET_WM_USER_TIME. ZERO_FROM_WM is
 * nonzero when quartz-wm sent this window a WM_TAKE_FOCUS with CurrentTime.
 */
extern qwm_map_focus qwm_user_time_map (const struct qwm_user_time *u, int has_user_time, uint32_t user_time,
                                        int zero_from_wm, int xquartz_active);

/* Decide a _NET_ACTIVE_WINDOW request. SOURCE is data.l[0] and TIMESTAMP is data.l[1]. FROM_ACTIVE_WINDOW is nonzero
 * when data.l[2] names the active window.
 */
extern qwm_activate qwm_user_time_activate (const struct qwm_user_time *u, long source, uint32_t timestamp,
                                            int from_active_window, int xquartz_active);

/* The last distinct window ids that got a WM_TAKE_FOCUS with CurrentTime, oldest first. */
#define QWM_ID_RING_SIZE 64

struct qwm_id_ring {
    unsigned long ids[QWM_ID_RING_SIZE];
    unsigned n;
};

/* Make ID the newest entry. A full ring drops its oldest entry. 0 is never stored. */
extern void qwm_id_ring_note (struct qwm_id_ring *r, unsigned long id);

extern int qwm_id_ring_has (const struct qwm_id_ring *r, unsigned long id);

extern void qwm_id_ring_forget (struct qwm_id_ring *r, unsigned long id);

#endif /* QWM_USERTIME_H */
