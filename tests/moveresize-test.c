/* moveresize-test.c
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

#include <limits.h>
#include <stdio.h>

#include <X11/X.h>

#include "moveresize.h"

static int failures;

#define CHECK(cond) do {                                                \
        if (!(cond)) {                                                  \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            failures++;                                                 \
        }                                                               \
    } while (0)

static void
test_edges (void)
{
    static const long others[] = {
        NET_WM_MOVERESIZE_MOVE, NET_WM_MOVERESIZE_SIZE_KEYBOARD, NET_WM_MOVERESIZE_MOVE_KEYBOARD,
        NET_WM_MOVERESIZE_CANCEL, 12, -1, LONG_MIN, LONG_MAX,
    };
    const unsigned horizontal = RESIZE_EDGE_LEFT | RESIZE_EDGE_RIGHT;
    const unsigned vertical = RESIZE_EDGE_TOP | RESIZE_EDGE_BOTTOM;
    size_t i;
    long d;

    CHECK(qwm_net_wm_moveresize_edges(NET_WM_MOVERESIZE_SIZE_TOPLEFT) == (RESIZE_EDGE_TOP | RESIZE_EDGE_LEFT));
    CHECK(qwm_net_wm_moveresize_edges(NET_WM_MOVERESIZE_SIZE_TOP) == RESIZE_EDGE_TOP);
    CHECK(qwm_net_wm_moveresize_edges(NET_WM_MOVERESIZE_SIZE_TOPRIGHT) == (RESIZE_EDGE_TOP | RESIZE_EDGE_RIGHT));
    CHECK(qwm_net_wm_moveresize_edges(NET_WM_MOVERESIZE_SIZE_RIGHT) == RESIZE_EDGE_RIGHT);
    CHECK(qwm_net_wm_moveresize_edges(NET_WM_MOVERESIZE_SIZE_BOTTOMRIGHT) == (RESIZE_EDGE_BOTTOM | RESIZE_EDGE_RIGHT));
    CHECK(qwm_net_wm_moveresize_edges(NET_WM_MOVERESIZE_SIZE_BOTTOM) == RESIZE_EDGE_BOTTOM);
    CHECK(qwm_net_wm_moveresize_edges(NET_WM_MOVERESIZE_SIZE_BOTTOMLEFT) == (RESIZE_EDGE_BOTTOM | RESIZE_EDGE_LEFT));
    CHECK(qwm_net_wm_moveresize_edges(NET_WM_MOVERESIZE_SIZE_LEFT) == RESIZE_EDGE_LEFT);

    /* Each direction moves at most one edge on each axis. */
    for (d = NET_WM_MOVERESIZE_SIZE_TOPLEFT; d <= NET_WM_MOVERESIZE_SIZE_LEFT; d++) {
        unsigned e = qwm_net_wm_moveresize_edges(d);

        if (e == 0 || (e & horizontal) == horizontal || (e & vertical) == vertical) {
            fprintf(stderr, "%s:%d: invalid edges 0x%x for direction %ld\n", __FILE__, __LINE__, e, d);
            failures++;
        }
    }

    for (i = 0; i < sizeof(others) / sizeof(others[0]); i++) {
        unsigned e = qwm_net_wm_moveresize_edges(others[i]);

        if (e != 0) {
            fprintf(stderr, "%s:%d: expected 0 for direction %ld, got 0x%x\n", __FILE__, __LINE__, others[i], e);
            failures++;
        }
    }
}

static void
test_button (void)
{
    CHECK(qwm_net_wm_moveresize_button_held(Button1, Button1Mask));
    CHECK(qwm_net_wm_moveresize_button_held(Button1, Button1Mask | Button2Mask));
    CHECK(!qwm_net_wm_moveresize_button_held(Button1, Button2Mask));
    CHECK(qwm_net_wm_moveresize_button_held(Button2, Button2Mask | ShiftMask));
    CHECK(!qwm_net_wm_moveresize_button_held(Button2, Button1Mask | Button3Mask));
    CHECK(qwm_net_wm_moveresize_button_held(Button3, Button3Mask));
    CHECK(!qwm_net_wm_moveresize_button_held(Button3, Button1Mask));

    /* Button 0 means "not known". */
    CHECK(qwm_net_wm_moveresize_button_held(0, Button1Mask));
    CHECK(qwm_net_wm_moveresize_button_held(0, Button2Mask));
    CHECK(qwm_net_wm_moveresize_button_held(0, Button3Mask));
    CHECK(!qwm_net_wm_moveresize_button_held(0, Button4Mask));
    CHECK(!qwm_net_wm_moveresize_button_held(0, Button5Mask));

    /* Buttons outside 1-3 (other than 0) are rejected. */
    CHECK(!qwm_net_wm_moveresize_button_held(Button4, Button4Mask));
    CHECK(!qwm_net_wm_moveresize_button_held(Button4, Button1Mask));
    CHECK(!qwm_net_wm_moveresize_button_held(Button5, Button1Mask | Button5Mask));
    CHECK(!qwm_net_wm_moveresize_button_held(-1, Button1Mask));
    CHECK(!qwm_net_wm_moveresize_button_held(-1, Button5Mask));
    CHECK(!qwm_net_wm_moveresize_button_held(LONG_MIN, Button1Mask));
    CHECK(!qwm_net_wm_moveresize_button_held(LONG_MAX, Button1Mask));

    CHECK(!qwm_net_wm_moveresize_button_held(Button1, 0));
    CHECK(!qwm_net_wm_moveresize_button_held(0, 0));
}

int
main (void)
{
    test_edges();
    test_button();

    if (failures != 0) {
        fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    return 0;
}
