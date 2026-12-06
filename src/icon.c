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

struct channel {
    unsigned long mask;
    unsigned int shift;
    unsigned long max;
};

/* Accept only a contiguous mask of 1..16 bits inside DEPTH, so every shift is defined. */
static int
channel_init (struct channel *c, unsigned long mask, unsigned int depth)
{
    unsigned int shift = 0, width = 0;
    unsigned long m;

    if (mask == 0 || depth > 32)
        return 0;

    m = mask;
    while ((m & 1) == 0) {
        m >>= 1;
        shift++;
    }
    if ((m & (m + 1)) != 0)
        return 0;
    while (m != 0) {
        m >>= 1;
        width++;
    }
    if (width > 16 || shift + width > depth)
        return 0;

    c->mask = mask;
    c->shift = shift;
    c->max = (1UL << width) - 1;
    return 1;
}

static uint32_t
channel_value (const struct channel *c, unsigned long pixel)
{
    uint64_t v = (pixel & c->mask) >> c->shift;

    return (uint32_t)((v * 255 + c->max / 2) / c->max);
}

int
qwm_pixels_to_argb (const unsigned long *pixels, const unsigned char *mask,
                    unsigned int w, unsigned int h,
                    const struct qwm_pixel_format *fmt, uint32_t *argb)
{
    struct channel r, g, b;
    size_t i, n = (size_t)w * h;

    if (fmt->depth == 1) {
        /* ICCCM: the window manager draws a bitmap icon in black and white. */
        for (i = 0; i < n; i++)
            argb[i] = (pixels[i] & 1) ? 0xff000000u : 0xffffffffu;
    } else if (fmt->palette != NULL) {
        /* Bits above the depth are not part of the pixel value. */
        unsigned long depth_mask = fmt->depth < 32 ? (1UL << fmt->depth) - 1 : 0xffffffffUL;

        for (i = 0; i < n; i++) {
            unsigned long p = pixels[i] & depth_mask;

            if (p >= fmt->palette_size)
                return 0;
            argb[i] = 0xff000000u | fmt->palette[p];
        }
    } else {
        if (!channel_init (&r, fmt->red_mask, fmt->depth) ||
            !channel_init (&g, fmt->green_mask, fmt->depth) ||
            !channel_init (&b, fmt->blue_mask, fmt->depth))
            return 0;

        for (i = 0; i < n; i++)
            argb[i] = 0xff000000u | (channel_value (&r, pixels[i]) << 16) |
                      (channel_value (&g, pixels[i]) << 8) | channel_value (&b, pixels[i]);
    }

    if (mask != NULL) {
        for (i = 0; i < n; i++) {
            if (mask[i] == 0)
                argb[i] = 0;
        }
    }

    return 1;
}
