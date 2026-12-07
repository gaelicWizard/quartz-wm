/* decor.h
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

/* Frame decoration and positioning rules that need no X connection. update_frame and the estimate for an unmanaged
 * window use the same rules, and a standalone test can run them.
 */

#ifndef QWM_DECOR_H
#define QWM_DECOR_H

/* The window kinds that quartz-wm treats differently. One kind can stand for several _NET_WM_WINDOW_TYPE atoms. */
typedef enum {
    QWM_WINDOW_KIND_NORMAL,
    QWM_WINDOW_KIND_DIALOG,
    QWM_WINDOW_KIND_POPUP,      /* combo, dnd, dropdown menu, notification, popup menu, tooltip */
    QWM_WINDOW_KIND_DESKTOP,
    QWM_WINDOW_KIND_DOCK,
    QWM_WINDOW_KIND_SPLASH,
    QWM_WINDOW_KIND_TORN_OFF,   /* menu, toolbar */
    QWM_WINDOW_KIND_UTILITY,
} qwm_window_kind;

typedef enum {
    QWM_DECOR_LARGE,
    QWM_DECOR_SMALL,
    QWM_DECOR_NONE,
} qwm_decor;

struct qwm_window_type {
    long atom;
    qwm_window_kind kind;
};

/* Return the kind of the first atom in TYPES that TABLE knows. When TABLE knows none, return DIALOG for a TRANSIENT
 * window, else NORMAL (EWMH 1.5, _NET_WM_WINDOW_TYPE).
 */
extern qwm_window_kind qwm_window_kind_for_types (const long *types, int n_types,
                                                  const struct qwm_window_type *table, int n_table, int transient);

/* HINTS is _MOTIF_WM_HINTS, zero-filled when the property is short or absent. Return nonzero when the decorations
 * field is set and holds neither ALL nor TITLE.
 */
extern int qwm_motif_hides_title (const long hints[4]);

/* Return nonzero when the functions field of HINTS is set and holds neither ALL nor MAXIMIZE. */
extern int qwm_motif_hides_zoom (const long hints[4]);

/* Return the decoration of a window of KIND. The window type wins over the Motif hint. */
extern qwm_decor qwm_frame_decor (qwm_window_kind kind, int motif_hides_title);

/* Return nonzero when KIND and Motif functions allow XP_FRAME_ATTR_ZOOM (zoom, maximize, and full screen). */
extern int qwm_allows_zoom (qwm_window_kind kind, int motif_hides_zoom);

/* Return the height of the top strip of a frame that must stay on a head. A frame with a title bar keeps the title
 * bar on a head. An undecorated, MOVABLE frame keeps NOMINAL_HEIGHT on a head, because the client can draw its own
 * title bar there. The strip is never taller than the frame.
 */
extern int qwm_position_strip_height (int title_height, int movable, int nominal_height, int frame_height);

#endif /* QWM_DECOR_H */
