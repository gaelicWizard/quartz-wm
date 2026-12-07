/* moveresize.h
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

/* _NET_WM_MOVERESIZE decode that needs no X connection, so that a standalone test can run it. Any client can send the
 * message, so the decode rejects each value it does not know.
 */

#ifndef QWM_MOVERESIZE_H
#define QWM_MOVERESIZE_H

/* The edges that an interactive resize moves. */
enum {
    RESIZE_EDGE_LEFT   = 1 << 0,
    RESIZE_EDGE_RIGHT  = 1 << 1,
    RESIZE_EDGE_TOP    = 1 << 2,
    RESIZE_EDGE_BOTTOM = 1 << 3,
};

/* The direction values of _NET_WM_MOVERESIZE (EWMH 1.5). */
#define NET_WM_MOVERESIZE_SIZE_TOPLEFT      0
#define NET_WM_MOVERESIZE_SIZE_TOP          1
#define NET_WM_MOVERESIZE_SIZE_TOPRIGHT     2
#define NET_WM_MOVERESIZE_SIZE_RIGHT        3
#define NET_WM_MOVERESIZE_SIZE_BOTTOMRIGHT  4
#define NET_WM_MOVERESIZE_SIZE_BOTTOM       5
#define NET_WM_MOVERESIZE_SIZE_BOTTOMLEFT   6
#define NET_WM_MOVERESIZE_SIZE_LEFT         7
#define NET_WM_MOVERESIZE_MOVE              8
#define NET_WM_MOVERESIZE_SIZE_KEYBOARD     9
#define NET_WM_MOVERESIZE_MOVE_KEYBOARD     10
#define NET_WM_MOVERESIZE_CANCEL            11

/* Return the RESIZE_EDGE_* mask of a resize DIRECTION, or 0 when DIRECTION is not a resize from an edge or a corner. */
extern unsigned qwm_net_wm_moveresize_edges (long direction);

/* Return nonzero when the pointer STATE holds BUTTON. Accept only buttons 1-3, because a frame ends a drag only on the
 * release of one of them. For BUTTON 0 (older clients), accept any of buttons 1-3; reject any other button.
 */
extern int qwm_net_wm_moveresize_button_held (long button, unsigned int state);

#endif /* QWM_MOVERESIZE_H */
