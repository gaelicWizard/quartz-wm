/* moveresize.c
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

#include "moveresize.h"

#include <X11/X.h>

static const unsigned direction_edges[] = {
    [NET_WM_MOVERESIZE_SIZE_TOPLEFT]     = RESIZE_EDGE_TOP | RESIZE_EDGE_LEFT,
    [NET_WM_MOVERESIZE_SIZE_TOP]         = RESIZE_EDGE_TOP,
    [NET_WM_MOVERESIZE_SIZE_TOPRIGHT]    = RESIZE_EDGE_TOP | RESIZE_EDGE_RIGHT,
    [NET_WM_MOVERESIZE_SIZE_RIGHT]       = RESIZE_EDGE_RIGHT,
    [NET_WM_MOVERESIZE_SIZE_BOTTOMRIGHT] = RESIZE_EDGE_BOTTOM | RESIZE_EDGE_RIGHT,
    [NET_WM_MOVERESIZE_SIZE_BOTTOM]      = RESIZE_EDGE_BOTTOM,
    [NET_WM_MOVERESIZE_SIZE_BOTTOMLEFT]  = RESIZE_EDGE_BOTTOM | RESIZE_EDGE_LEFT,
    [NET_WM_MOVERESIZE_SIZE_LEFT]        = RESIZE_EDGE_LEFT,
};

unsigned
qwm_net_wm_moveresize_edges (long direction)
{
    if (direction < 0 || direction >= (long)(sizeof(direction_edges) / sizeof(direction_edges[0])))
        return 0;

    return direction_edges[direction];
}

int
qwm_net_wm_moveresize_button_held (long button, unsigned int state)
{
    switch (button) {
    case Button1:
        return (state & Button1Mask) != 0;
    case Button2:
        return (state & Button2Mask) != 0;
    case Button3:
        return (state & Button3Mask) != 0;
    case 0:
        return (state & (Button1Mask | Button2Mask | Button3Mask)) != 0;
    default:
        return 0;
    }
}
