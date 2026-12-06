/* icon-test.c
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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "icon.h"

#define N(a) (sizeof(a) / sizeof((a)[0]))

static int failures;

#define CHECK(cond) do {                                                \
        if (!(cond)) {                                                  \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            failures++;                                                 \
        }                                                               \
    } while (0)

/* Build an item array of images with the given sizes. Each pixel holds its image index. */
static unsigned long *
make_items (const unsigned int *sizes, size_t n_images, unsigned long *nitems)
{
    unsigned long total = 0, i = 0;
    unsigned long *items;
    size_t k;

    for (k = 0; k < n_images; k++)
        total += 2 + (unsigned long)sizes[2 * k] * sizes[2 * k + 1];

    items = calloc(total, sizeof(*items));
    for (k = 0; k < n_images; k++) {
        unsigned long p, n = (unsigned long)sizes[2 * k] * sizes[2 * k + 1];

        items[i++] = sizes[2 * k];
        items[i++] = sizes[2 * k + 1];
        for (p = 0; p < n; p++)
            items[i++] = k;
    }
    *nitems = total;
    return items;
}

static void
test_select (void)
{
    unsigned long off, nitems, *items;
    unsigned int w, h;

    /* One valid image. */
    {
        static const unsigned int s[] = { 16, 16 };
        items = make_items(s, 1, &nitems);
        CHECK(qwm_net_wm_icon_select(items, nitems, 32, &off, &w, &h) == 1);
        CHECK(off == 2 && w == 16 && h == 16);
        free(items);
    }

    /* Several sizes: the smallest image at least as large as the target wins. */
    {
        static const unsigned int s[] = { 16, 16, 128, 128, 48, 48, 32, 32, 64, 64 };
        items = make_items(s, 5, &nitems);
        CHECK(qwm_net_wm_icon_select(items, nitems, 32, &off, &w, &h) == 1);
        CHECK(w == 32 && h == 32 && items[off] == 3);
        CHECK(qwm_net_wm_icon_select(items, nitems, 50, &off, &w, &h) == 1);
        CHECK(w == 64 && items[off] == 4);
        /* No image is that large: the largest wins. */
        CHECK(qwm_net_wm_icon_select(items, nitems, 256, &off, &w, &h) == 1);
        CHECK(w == 128 && items[off] == 1);
        free(items);
    }

    /* The larger side counts, so a wide image qualifies. */
    {
        static const unsigned int s[] = { 32, 16, 64, 64 };
        items = make_items(s, 2, &nitems);
        CHECK(qwm_net_wm_icon_select(items, nitems, 32, &off, &w, &h) == 1);
        CHECK(w == 32 && h == 16);
        free(items);
    }

    /* Truncated: 16x16 needs 256 pixels, 1 is present. */
    {
        unsigned long a[] = { 16, 16, 1 };
        CHECK(qwm_net_wm_icon_select(a, N(a), 32, &off, &w, &h) == 0);
    }

    /* Zero size. */
    {
        unsigned long a[] = { 0, 0 };
        CHECK(qwm_net_wm_icon_select(a, N(a), 32, &off, &w, &h) == 0);
    }

    /* One-item tail and an empty array. */
    {
        unsigned long a[] = { 1 };
        CHECK(qwm_net_wm_icon_select(a, N(a), 32, &off, &w, &h) == 0);
        CHECK(qwm_net_wm_icon_select(a, 0, 32, &off, &w, &h) == 0);
    }

    /* The product needs 64 bits. */
    {
        unsigned long a[] = { 65536, 65536, 1, 2, 3 };
        CHECK(qwm_net_wm_icon_select(a, N(a), 32, &off, &w, &h) == 0);
    }
    {
        unsigned long a[] = { 4294967295UL, 4294967295UL, 1 };
        CHECK(qwm_net_wm_icon_select(a, N(a), 32, &off, &w, &h) == 0);
    }

    /* Only the low 32 bits of each item count. */
    {
        unsigned long a[] = { 0x100000001UL, 0x100000001UL, 7 };
        CHECK(qwm_net_wm_icon_select(a, N(a), 32, &off, &w, &h) == 1);
        CHECK(w == 1 && h == 1 && off == 2);
    }

    /* An image that fits exactly, and one that is one word short. */
    {
        unsigned long a[] = { 2, 2, 1, 2, 3, 4 };
        CHECK(qwm_net_wm_icon_select(a, N(a), 32, &off, &w, &h) == 1);
        CHECK(w == 2 && h == 2);
        CHECK(qwm_net_wm_icon_select(a, N(a) - 1, 32, &off, &w, &h) == 0);
    }

    /* A valid image, then a truncated one: the first is selected. */
    {
        unsigned long a[] = { 1, 1, 5, 16, 16, 1 };
        CHECK(qwm_net_wm_icon_select(a, N(a), 32, &off, &w, &h) == 1);
        CHECK(w == 1 && h == 1 && off == 2);
    }

    /* A zero-size first image stops the walk, so a later valid image is not seen. */
    {
        unsigned long a[] = { 0, 0, 1, 1, 5 };
        CHECK(qwm_net_wm_icon_select(a, N(a), 32, &off, &w, &h) == 0);
    }
}

static void
test_pixels (void)
{
    uint32_t out[4];

    /* Depth 1: bit 1 is black, bit 0 is white. */
    {
        static const unsigned long px[] = { 1, 0, 0, 1 };
        static const unsigned char m[] = { 1, 1, 0, 1 };
        struct qwm_pixel_format f = { .depth = 1 };

        CHECK(qwm_pixels_to_argb(px, NULL, 2, 2, &f, out) == 1);
        CHECK(out[0] == 0xff000000u && out[1] == 0xffffffffu &&
              out[2] == 0xffffffffu && out[3] == 0xff000000u);

        /* A mask bit of 0 makes that pixel transparent. */
        CHECK(qwm_pixels_to_argb(px, m, 2, 2, &f, out) == 1);
        CHECK(out[0] == 0xff000000u && (out[2] >> 24) == 0 && out[3] == 0xff000000u);
    }

    /* TrueColor depth 24. */
    {
        static const unsigned long px[] = { 0x123456 };
        struct qwm_pixel_format f = { .depth = 24, .red_mask = 0xff0000,
                                      .green_mask = 0xff00, .blue_mask = 0xff };

        CHECK(qwm_pixels_to_argb(px, NULL, 1, 1, &f, out) == 1);
        CHECK(out[0] == 0xff123456u);
    }

    /* Bits outside all three masks are ignored. */
    {
        static const unsigned long px[] = { 0xff123456UL };
        struct qwm_pixel_format f = { .depth = 32, .red_mask = 0xff0000,
                                      .green_mask = 0xff00, .blue_mask = 0xff };

        CHECK(qwm_pixels_to_argb(px, NULL, 1, 1, &f, out) == 1);
        CHECK(out[0] == 0xff123456u);
    }

    /* TrueColor depth 30 with 10-bit channels: 1023 gives 255, 512 gives 128, 0 gives 0. */
    {
        static const unsigned long px[] = { (1023UL << 20) | (512UL << 10) | 0 };
        struct qwm_pixel_format f = { .depth = 30, .red_mask = 0x3ff00000,
                                      .green_mask = 0xffc00, .blue_mask = 0x3ff };

        CHECK(qwm_pixels_to_argb(px, NULL, 1, 1, &f, out) == 1);
        CHECK(out[0] == 0xffff8000u);
    }

    /* TrueColor depth 16 (5-6-5). */
    {
        static const unsigned long px[] = { 0xffff, 0x0000, 0xf800, 0x07e0 };
        struct qwm_pixel_format f = { .depth = 16, .red_mask = 0xf800,
                                      .green_mask = 0x7e0, .blue_mask = 0x1f };

        CHECK(qwm_pixels_to_argb(px, NULL, 4, 1, &f, out) == 1);
        CHECK(out[0] == 0xffffffffu && out[1] == 0xff000000u &&
              out[2] == 0xffff0000u && out[3] == 0xff00ff00u);
    }

    /* A non-contiguous mask, a mask past the depth, and a zero mask are rejected. */
    {
        static const unsigned long px[] = { 0 };
        struct qwm_pixel_format f = { .depth = 16, .red_mask = 0xf0f0,
                                      .green_mask = 0x0f00, .blue_mask = 0x000f };

        CHECK(qwm_pixels_to_argb(px, NULL, 1, 1, &f, out) == 0);
        f = (struct qwm_pixel_format){ .depth = 16, .red_mask = 0x1f0000,
                                       .green_mask = 0x7e0, .blue_mask = 0x1f };
        CHECK(qwm_pixels_to_argb(px, NULL, 1, 1, &f, out) == 0);
        f = (struct qwm_pixel_format){ .depth = 24, .red_mask = 0,
                                       .green_mask = 0xff00, .blue_mask = 0xff };
        CHECK(qwm_pixels_to_argb(px, NULL, 1, 1, &f, out) == 0);
        /* Wider than 16 bits. */
        f = (struct qwm_pixel_format){ .depth = 32, .red_mask = 0xfffff000UL,
                                       .green_mask = 0xf00, .blue_mask = 0xff };
        CHECK(qwm_pixels_to_argb(px, NULL, 1, 1, &f, out) == 0);
    }

    /* Indexed depth 8, and a pixel value at palette_size. */
    {
        static const uint32_t pal[] = { 0x000000, 0xff0000, 0x00ff00 };
        static const unsigned long px[] = { 2, 1 };
        static const unsigned long bad[] = { 3 };
        static const unsigned long high[] = { 0x102 };
        struct qwm_pixel_format f = { .depth = 8, .palette = pal, .palette_size = 3 };

        CHECK(qwm_pixels_to_argb(px, NULL, 2, 1, &f, out) == 1);
        CHECK(out[0] == 0xff00ff00u && out[1] == 0xffff0000u);
        CHECK(qwm_pixels_to_argb(bad, NULL, 1, 1, &f, out) == 0);

        /* Bits above the depth are ignored. */
        CHECK(qwm_pixels_to_argb(high, NULL, 1, 1, &f, out) == 1);
        CHECK(out[0] == 0xff00ff00u);
    }
}

int
main (void)
{
    test_select();
    test_pixels();

    if (failures != 0) {
        fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    return 0;
}
