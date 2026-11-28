/* utils.m
 *
 * Copyright (c) 2002-2011 Apple Inc. All Rights Reserved.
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

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "utils.h"
#include "quartz-wm.h"
#include "icon.h"

#include <X11/Xatom.h>
#include <CoreGraphics/CoreGraphics.h>
#include <math.h>

int
x_get_property (Window xwindow_id, Atom atom, long *dest,
                unsigned int dest_size, unsigned int min_items)
{
    Atom type;
    int format;
    unsigned int i;
    unsigned long nitems;
    unsigned char *data = 0;
    int ret = 0;

    do {
        long long_length = 32;
        u_long bytes_after;
        while (1)
        {
            if (data != NULL)
                XFree (data);

            if (XGetWindowProperty (x_dpy, xwindow_id, atom, 0, long_length, False,
                                    AnyPropertyType, &type, &format,
                                    &nitems, &bytes_after, &data) != Success)
                return 0;
            if (type == None)
                return 0;
            if (bytes_after == 0)
                break;
            long_length += (bytes_after / sizeof(unsigned long)) + 1;
        }
    } while (0);

    if (format == 32 && nitems >= min_items)
    {
        for (i = 0; i < MIN (nitems, dest_size); i++)
            dest[i] = ((unsigned long *) data)[i];
        ret = i;
    }

    XFree (data);

    return ret;
}

NSString *
x_get_string_property (Window xwindow_id, Atom atom)
{
    Atom type;
    int format;
    unsigned long nitems;
    unsigned char *data = 0;
    NSString *ret = nil;

    do {
        long long_length = 32;
        u_long bytes_after;
        while (1)
        {
            if (data != NULL)
                XFree (data);

            if (XGetWindowProperty (x_dpy, xwindow_id, atom, 0, long_length, False,
                                    AnyPropertyType, &type, &format,
                                    &nitems, &bytes_after, &data) != Success)
                return nil;
            if (type == None)
                return nil;
            if (bytes_after == 0)
                break;
            long_length += (bytes_after / sizeof(unsigned long)) + 1;
        }
    } while (0);

    if (format == 8) {
        if (type == atoms.utf8_string)
            ret = [NSString stringWithUTF8String:(char *) data];
        else
            ret = [NSString stringWithCString:(char *) data encoding:NSASCIIStringEncoding];
    }

    XFree (data);

    return ret;
}

uint32_t *
qwm_icon_scale (const uint32_t *argb, unsigned int w, unsigned int h,
                unsigned int max_size, unsigned int *out_w, unsigned int *out_h)
{
    CGColorSpaceRef cs;
    CGDataProviderRef provider;
    CGImageRef image;
    CGContextRef ctx;
    uint32_t *out;
    double s;
    unsigned int ow, oh;

    if (w == 0 || h == 0 || max_size == 0)
        return NULL;

    s = MIN (1.0, (double)max_size / MAX (w, h));
    ow = MAX (1, (unsigned int)lround (w * s));
    oh = MAX (1, (unsigned int)lround (h * s));

    out = calloc ((size_t)ow * oh, sizeof (*out));
    if (out == NULL)
        return NULL;

    cs = CGColorSpaceCreateWithName (kCGColorSpaceSRGB);
    provider = CGDataProviderCreateWithData (NULL, argb, (size_t)w * h * 4, NULL);
    image = CGImageCreate (w, h, 8, 32, (size_t)w * 4, cs,
                           kCGImageAlphaFirst | kCGBitmapByteOrder32Host,
                           provider, NULL, false, kCGRenderingIntentDefault);
    ctx = CGBitmapContextCreate (out, ow, oh, 8, (size_t)ow * 4, cs,
                                 kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Host);

    if (image != NULL && ctx != NULL) {
        CGContextSetInterpolationQuality (ctx, kCGInterpolationHigh);
        CGContextDrawImage (ctx, CGRectMake (0, 0, ow, oh), image);
    } else {
        free (out);
        out = NULL;
    }

    if (ctx != NULL)
        CGContextRelease (ctx);
    if (image != NULL)
        CGImageRelease (image);
    CGDataProviderRelease (provider);
    CGColorSpaceRelease (cs);

    if (out != NULL) {
        *out_w = ow;
        *out_h = oh;
    }
    return out;
}

uint32_t *
x_get_net_wm_icon (Window xwindow_id, unsigned int max_size,
                   unsigned int *width, unsigned int *height)
{
    Atom type;
    int format;
    unsigned long nitems, bytes_after, offset, i, n;
    unsigned char *data = NULL;
    const unsigned long *items;
    unsigned int w, h;
    uint32_t *packed, *ret;

    /* Read at most the cap. The image walk keeps the complete images in a longer property. */
    if (XGetWindowProperty (x_dpy, xwindow_id, atoms.net_wm_icon, 0, QWM_NET_WM_ICON_MAX_ITEMS,
                            False, XA_CARDINAL, &type, &format, &nitems, &bytes_after,
                            &data) != Success)
        return NULL;

    if (data == NULL || type != XA_CARDINAL || format != 32) {
        if (data != NULL)
            XFree (data);
        return NULL;
    }

    items = (const unsigned long *)data;
    if (!qwm_net_wm_icon_select (items, nitems, max_size, &offset, &w, &h)) {
        XFree (data);
        return NULL;
    }

    n = (unsigned long)w * h;
    packed = malloc (n * sizeof (*packed));
    if (packed == NULL) {
        XFree (data);
        return NULL;
    }
    for (i = 0; i < n; i++)
        packed[i] = (uint32_t)(items[offset + i] & 0xffffffffUL);
    XFree (data);

    ret = qwm_icon_scale (packed, w, h, max_size, width, height);
    free (packed);
    return ret;
}
