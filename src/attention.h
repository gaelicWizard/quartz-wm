/* attention.h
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

/* The rules for _NET_WM_STATE_DEMANDS_ATTENTION and the ICCCM UrgencyHint. They need no X connection, so a
 * standalone test can run them.
 */

#ifndef QWM_ATTENTION_H
#define QWM_ATTENTION_H

/* _NET_WM_STATE ClientMessage action values (EWMH). */
#define QWM_NET_WM_STATE_REMOVE 0
#define QWM_NET_WM_STATE_ADD    1
#define QWM_NET_WM_STATE_TOGGLE 2

typedef enum {
    QWM_ATTENTION_NONE = 0,
    QWM_ATTENTION_INFORMATIONAL = 1,
    QWM_ATTENTION_CRITICAL = 2,
} qwm_attention_level;

struct qwm_attention {
    unsigned demands :1;        /* _NET_WM_STATE_DEMANDS_ATTENTION, set by the client or the WM */
    unsigned urgent :1;         /* UrgencyHint in WM_HINTS, owned by the client */
    unsigned urgent_seen :1;    /* the user saw the window after the client set UrgencyHint */
};

/* ACTION is a QWM_NET_WM_STATE_* action (0 remove, 1 add, 2 toggle). SEEN is nonzero when the window has the
 * attention now. Return nonzero when DEMANDS changed.
 */
extern int qwm_attention_change_demands (struct qwm_attention *a, long action, int seen);

/* URGENT is the UrgencyHint bit from WM_HINTS. SEEN is as for qwm_attention_change_demands. */
extern void qwm_attention_set_urgent (struct qwm_attention *a, int urgent, int seen);

/* The window got the attention. Return nonzero when DEMANDS changed. */
extern int qwm_attention_seen (struct qwm_attention *a);

/* Return the level that the window asks for. URGENCY_CRITICAL makes an unseen UrgencyHint critical. */
extern qwm_attention_level qwm_attention_level_of (const struct qwm_attention *a, int urgency_critical);

/* Return the qwm_attention_level to send to X11.app, or -1 to send nothing. LEVEL is the highest level of all windows
 * and PUBLISHED is the level that the last call saw. NEW_ASK is nonzero when a window asked since then. A level above
 * QWM_ATTENTION_NONE starts a new Dock request, so it goes out only for a new ask or a rise. A fall without a new ask
 * goes out as QWM_ATTENTION_NONE.
 */
extern int qwm_attention_level_to_send (qwm_attention_level level, qwm_attention_level published, int new_ask);

#endif /* QWM_ATTENTION_H */
