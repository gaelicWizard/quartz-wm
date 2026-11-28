/* icon.c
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

#include "icon.h"

int
qwm_net_wm_icon_select (const unsigned long *items, unsigned long nitems,
                        unsigned int target, unsigned long *offset,
                        unsigned int *width, unsigned int *height)
{
    unsigned long i = 0;
    int have_big = 0, have_any = 0;
    unsigned long big_off = 0, any_off = 0;
    uint32_t big_w = 0, big_h = 0, big_size = 0;
    uint32_t any_w = 0, any_h = 0, any_size = 0;

    /* Check that two items remain before reading them, so nitems - i cannot underflow. */
    while (nitems - i >= 2) {
        /* Xlib returns format-32 data as long[], so only the low 32 bits count. */
        uint32_t w = (uint32_t)(items[i] & 0xffffffffUL);
        uint32_t h = (uint32_t)(items[i + 1] & 0xffffffffUL);
        uint64_t n = (uint64_t)w * h;
        uint32_t size = w > h ? w : h;

        if (w == 0 || h == 0 || n > nitems - i - 2)
            break;

        if (size >= target && (!have_big || size < big_size)) {
            have_big = 1;
            big_off = i + 2;
            big_w = w;
            big_h = h;
            big_size = size;
        }
        if (!have_any || size > any_size) {
            have_any = 1;
            any_off = i + 2;
            any_w = w;
            any_h = h;
            any_size = size;
        }

        i += 2 + (unsigned long)n;
    }

    if (have_big) {
        *offset = big_off;
        *width = big_w;
        *height = big_h;
        return 1;
    }
    if (have_any) {
        *offset = any_off;
        *width = any_w;
        *height = any_h;
        return 1;
    }
    return 0;
}
