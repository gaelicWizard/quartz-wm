/* layer.h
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

/* EWMH layer rules that need no X connection: _NET_WM_STATE_ABOVE and _NET_WM_STATE_BELOW, the AppleWM level and the
 * stacking rank that follow from them, and the windows that a restack moves. A standalone test can run them.
 */

#ifndef QWM_LAYER_H
#define QWM_LAYER_H

/* The EWMH layer that a window asks for. ABOVE and BELOW are exclusive. */
struct qwm_layer {
    unsigned above :1;  /* _NET_WM_STATE_ABOVE */
    unsigned below :1;  /* _NET_WM_STATE_BELOW */
};

/* Apply the _NET_WM_STATE ACTION (0 remove, 1 add, 2 toggle) to BELOW when BELOW is nonzero, else to ABOVE. A set of
 * one flag clears the other. Return nonzero when a flag changed.
 */
extern int qwm_layer_change (struct qwm_layer *l, int below, long action);

/* Return nonzero when a window whose type gives TYPE_LEVEL can change layer. */
extern int qwm_layer_allowed (int type_level);

/* Return the AppleWM level. ANCESTOR_ABOVE is nonzero when a WM_TRANSIENT_FOR ancestor has ABOVE. */
extern int qwm_layer_level (int type_level, struct qwm_layer l, int ancestor_above);

/* Return nonzero when the window sorts in the below layer. */
extern int qwm_layer_in_below (int type_level, struct qwm_layer l, int ancestor_above);

/* Return the rank of a window in the stacking list. A higher rank is nearer the top. */
extern int qwm_layer_rank (int level, int in_below);

/* Flags of one entry of a stacking list, for qwm_restack_span. */
enum {
    QWM_RS_MOVED = 1,       /* the window changed place in the list, or the caller raises it */
    QWM_RS_MAPPED = 2,      /* the frame is on screen and not animating */
    QWM_RS_SKIP = 4,        /* never restack it: the Dock animates the frame */
    QWM_RS_FORCED = 8,      /* the window can be raised when it is the anchor */
    QWM_RS_RETURNING = 16,  /* the window comes back on screen, and its X place can be stale */
};

/* FLAGS describes a sorted stacking list of N windows, top first. Write to OUT the indices to restack, in order, and
 * return their number. OUT[0] stays in place, unless *RAISE is set: then the caller raises OUT[0]. Each other index
 * goes below the one before it. RAISE_OK lets the first mapped window be raised when it moved.
 */
extern int qwm_restack_span (const unsigned char *flags, int n, int raise_ok, int *out, int *raise);

/* Action chosen by qwm_restack_request. */
enum {
    QWM_RQ_IGNORE = 0,  /* the request changes nothing */
    QWM_RQ_TOP,         /* to the top of its layer */
    QWM_RQ_BOTTOM,      /* to the bottom of its layer */
    QWM_RQ_ABOVE,       /* above the sibling and its group, or the nearest place in its layer */
    QWM_RQ_BELOW,       /* below the sibling and its group, or the nearest place in its layer */
};

/* One entry in a top-to-bottom stacking list for qwm_restack_request. */
struct qwm_rq_entry {
    int rank;               /* qwm_layer_rank of the window */
    unsigned block :1;      /* the window to restack, or a transient descendant of it on screen */
    unsigned ancestor :1;   /* a WM_TRANSIENT_FOR ancestor of the window to restack */
    unsigned overlap :1;    /* on screen and overlapping a same-layer frame in the block */
    unsigned group :1;      /* in the transient group of the sibling, outside the block */
};

/* Compute the new stacking order for moving window W relative to sibling S (-1 for None) using ConfigureWindow
 * stack MODE over the N-entry list E. Writes N indices into ORDER and returns the QWM_RQ action; leaves ORDER
 * untouched when returning QWM_RQ_IGNORE.
 */
extern int qwm_restack_request (const struct qwm_rq_entry *e, int n, int w, int s, long mode, int *order);

/* Result codes for qwm_restack_flags. */
enum {
    QWM_RF_NONE = 0,        /* order unchanged and no raise needed */
    QWM_RF_RAISE_ONLY,      /* order unchanged, but block may be raised */
    QWM_RF_CHANGED,         /* stacking order changed */
};

/* Populate FLAGS (length N) for qwm_restack_span from ORDER and ACTION returned by qwm_restack_request on E.
 * XQUARTZ_ACTIVE is nonzero when XQuartz is the active application. Returns a QWM_RF result.
 */
extern int qwm_restack_flags (const struct qwm_rq_entry *e, int n, const int *order, int action, int xquartz_active,
                              unsigned char *flags);

/* Return nonzero if ORDER places window W below a same-layer window that was previously below W. */
extern int qwm_restack_lowered (const struct qwm_rq_entry *e, int n, int w, const int *order);

#endif /* QWM_LAYER_H */
