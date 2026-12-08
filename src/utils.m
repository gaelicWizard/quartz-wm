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
#include "names.h"

#include <X11/Xatom.h>
#include <X11/Xutil.h>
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

/* Like x_get_property, but read only the first DEST_SIZE items, in one request. Use it where any client can make
 * quartz-wm read a property again and again, so that a large property costs no more than a small one.
 */
int
x_get_property_head (Window xwindow_id, Atom atom, long *dest,
                     unsigned int dest_size, unsigned int min_items)
{
    Atom type;
    int format;
    unsigned int i;
    unsigned long nitems, bytes_after;
    unsigned char *data = NULL;
    int ret = 0;

    if (XGetWindowProperty (x_dpy, xwindow_id, atom, 0, dest_size, False, AnyPropertyType, &type, &format,
                            &nitems, &bytes_after, &data) != Success)
        return 0;

    if (type != None && format == 32 && nitems >= min_items)
    {
        for (i = 0; i < MIN (nitems, dest_size); i++)
            dest[i] = ((unsigned long *) data)[i];
        ret = i;
    }

    if (data != NULL)
        XFree (data);

    return ret;
}

int
x_get_text_property_head (Window xwindow_id, Atom atom, char *buf, size_t size)
{
    Atom type;
    int format;
    unsigned long nitems, bytes_after;
    unsigned char *data = NULL;
    int ret = -1;

    if (size == 0)
        return -1;

    /* One request covering SIZE - 1 bytes, so a client cannot make quartz-wm read more. */
    if (XGetWindowProperty (x_dpy, xwindow_id, atom, 0, (long) ((size + 2) / 4), False, AnyPropertyType, &type, &format,
                            &nitems, &bytes_after, &data) != Success)
        return -1;

    if (type != None && data != NULL && format == 8 && bytes_after == 0 && nitems < size)
    {
        memcpy (buf, data, nitems);
        buf[nitems] = '\0';
        ret = (int) nitems;
    }

    if (data != NULL)
        XFree (data);

    return ret;
}

/* Read at most QWM_NAME_MAX_BYTES of a format-8 property in one request. Set *TRUNCATED if more bytes remain.
 * Caller frees the returned buffer with XFree.
 */
static unsigned char *
get_name_property (Window xwindow_id, Atom atom, Atom *type, unsigned long *nitems, int *truncated)
{
    int format;
    unsigned long bytes_after;
    unsigned char *data = NULL;

    if (XGetWindowProperty (x_dpy, xwindow_id, atom, 0, QWM_NAME_MAX_BYTES / 4, False, AnyPropertyType, type,
                            &format, nitems, &bytes_after, &data) != Success)
        return NULL;

    if (*type == None || format != 8 || data == NULL)
    {
        if (data != NULL)
            XFree (data);
        return NULL;
    }

    *truncated = bytes_after != 0;
    return data;
}

/* Decode UTF-8 from DATA up to the first NUL, dropping a trailing incomplete sequence if TRUNCATED, or return nil. */
static NSString *
utf8_name (const unsigned char *data, unsigned long nitems, int truncated)
{
    long len = qwm_utf8_text_len ((const char *) data, nitems, truncated);

    if (len < 0)
        return nil;
    return [[[NSString alloc] initWithBytes:data length:len encoding:NSUTF8StringEncoding] autorelease];
}

NSString *
x_get_window_name (Window xwindow_id, Atom ewmh_atom, Atom icccm_atom)
{
    Atom type;
    unsigned long nitems;
    int truncated;
    unsigned char *data;
    NSString *ret = nil;

    data = get_name_property (xwindow_id, ewmh_atom, &type, &nitems, &truncated);
    if (data != NULL)
    {
        if (type == atoms.utf8_string)
            ret = utf8_name (data, nitems, truncated);
        else
        {
            /* EWMH names are UTF8_STRING; for any other type, only plain ASCII has a safe encoding. */
            size_t i, n = strnlen ((const char *) data, nitems);

            for (i = 0; i < n; i++)
                if (data[i] >= 0x80)
                    break;
            if (i == n)
                ret = [[[NSString alloc] initWithBytes:data length:n encoding:NSASCIIStringEncoding] autorelease];
        }
        XFree (data);

        if (ret != nil)
            return ret;
    }

    data = get_name_property (xwindow_id, icccm_atom, &type, &nitems, &truncated);
    if (data == NULL)
        return nil;

    /* utf8_name drops a trailing incomplete sequence on truncation, whereas Xlib conversion preserves it. */
    if (nitems > 0 && type == atoms.utf8_string)
        ret = utf8_name (data, nitems, truncated);
    else if (nitems > 0)
    {
        XTextProperty prop;
        char **list = NULL;
        int err, count = 0;

        prop.value = data;
        prop.encoding = type;
        prop.format = 8;
        prop.nitems = strnlen ((const char *) data, nitems);

        err = Xutf8TextPropertyToTextList (x_dpy, &prop, &list, &count);

        if (err >= Success)
        {
            /* Encoding conversion can expand the string beyond the bytes originally read. */
            if (count > 0)
            {
                size_t n = strlen (list[0]);

                ret = utf8_name ((const unsigned char *) list[0], MIN (n, QWM_NAME_MAX_BYTES), n > QWM_NAME_MAX_BYTES);
            }
            if (list != NULL)
                XFreeStringList (list);
        }
        else
            ret = utf8_name (data, nitems, truncated);
    }

    XFree (data);

    return ret;
}

void
x_set_utf8_property (Window xwindow_id, Atom atom, const char *value)
{
    if (value == NULL)
        XDeleteProperty (x_dpy, xwindow_id, atom);
    else
        XChangeProperty (x_dpy, xwindow_id, atom, atoms.utf8_string, 8, PropModeReplace,
                         (const unsigned char *) value, (int) strlen (value));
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

static int icon_trap_error;

static int
icon_trap_handler (Display *dpy, XErrorEvent *e)
{
    (void)dpy;
    icon_trap_error = e->error_code;
    return 0;
}

/* Fill FMT for a pixmap of DEPTH. PALETTE has room for 256 entries. */
static Bool
icon_pixel_format (unsigned int depth, const struct qwm_icon_visual *v,
                   struct qwm_pixel_format *fmt, uint32_t *palette)
{
    memset (fmt, 0, sizeof (*fmt));
    fmt->depth = depth;

    if (depth == 1)
        return True;

    switch (v->visual->class) {
    case TrueColor:
        fmt->red_mask = v->visual->red_mask;
        fmt->green_mask = v->visual->green_mask;
        fmt->blue_mask = v->visual->blue_mask;
        return True;

    case PseudoColor:
    case StaticColor:
    case GrayScale:
    case StaticGray:
        if (depth <= 8) {
            XColor colors[256];
            unsigned long i, n = 1UL << depth;

            memset (colors, 0, sizeof (colors));
            for (i = 0; i < n; i++)
                colors[i].pixel = i;
            XQueryColors (x_dpy, v->colormap, colors, (int)n);
            for (i = 0; i < n; i++)
                palette[i] = ((uint32_t)(colors[i].red >> 8) << 16) |
                             ((uint32_t)(colors[i].green >> 8) << 8) |
                             (uint32_t)(colors[i].blue >> 8);
            fmt->palette = palette;
            fmt->palette_size = n;
            return True;
        }
        return False;

    default:
        return False;
    }
}

uint32_t *
x_get_wm_hints_icon (Pixmap pixmap, Pixmap mask,
                     const struct qwm_icon_visual *visuals, int n_visuals,
                     unsigned int max_size, unsigned int *width, unsigned int *height)
{
    XErrorHandler old_handler;
    Window root;
    XWindowAttributes wa;
    int x, y, i;
    unsigned int w, h, bw, depth, mw, mh, mdepth, px, py;
    const struct qwm_icon_visual *v = NULL;
    struct qwm_pixel_format fmt;
    uint32_t palette[256];
    XImage *image = NULL, *mask_image = NULL;
    unsigned long *pixels = NULL;
    unsigned char *mask_bits = NULL;
    uint32_t *argb = NULL, *ret = NULL;
    Bool use_mask = False;

    /* Earlier errors go to the normal handler. Errors from here on are trapped,
     * so a stale or recycled id never reaches the handler that removes a
     * managed window on BadDrawable.
     */
    XSync (x_dpy, False);
    icon_trap_error = 0;
    old_handler = XSetErrorHandler (icon_trap_handler);

    /* Check the size and depth before any pixel transfer. */
    if (!XGetGeometry (x_dpy, pixmap, &root, &x, &y, &w, &h, &bw, &depth))
        goto out;
    if (w == 0 || h == 0 || w > QWM_ICON_PIXMAP_MAX_SIZE || h > QWM_ICON_PIXMAP_MAX_SIZE)
        goto out;

    /* Accept only a pixmap, so that a client cannot show the pixels of another window. */
    if (XGetWindowAttributes (x_dpy, pixmap, &wa))
        goto out;
    icon_trap_error = 0;

    if (depth != 1) {
        for (i = 0; i < n_visuals; i++) {
            if (visuals[i].visual != NULL && (unsigned int)visuals[i].depth == depth) {
                v = &visuals[i];
                break;
            }
        }
        if (v == NULL)
            goto out;
    }

    /* A mask that is stale or does not match is ignored, and the icon is opaque. */
    if (mask != None) {
        if (!XGetGeometry (x_dpy, mask, &root, &x, &y, &mw, &mh, &bw, &mdepth))
            icon_trap_error = 0;
        else if (mdepth == 1 && mw == w && mh == h) {
            use_mask = !XGetWindowAttributes (x_dpy, mask, &wa);
            icon_trap_error = 0;
        }
    }

    image = XGetImage (x_dpy, pixmap, 0, 0, w, h, AllPlanes, ZPixmap);
    if (image == NULL)
        goto out;
    if (use_mask) {
        mask_image = XGetImage (x_dpy, mask, 0, 0, w, h, 1, ZPixmap);
        if (mask_image == NULL) {
            use_mask = False;
            icon_trap_error = 0;
        }
    }

    if (!icon_pixel_format (depth, v, &fmt, palette))
        goto out;

    pixels = malloc ((size_t)w * h * sizeof (*pixels));
    argb = malloc ((size_t)w * h * sizeof (*argb));
    if (use_mask)
        mask_bits = malloc ((size_t)w * h);
    if (pixels == NULL || argb == NULL || (use_mask && mask_bits == NULL))
        goto out;

    for (py = 0; py < h; py++) {
        for (px = 0; px < w; px++) {
            pixels[py * w + px] = XGetPixel (image, (int)px, (int)py);
            if (use_mask)
                mask_bits[py * w + px] = XGetPixel (mask_image, (int)px, (int)py) != 0;
        }
    }

    if (icon_trap_error == 0 && qwm_pixels_to_argb (pixels, mask_bits, w, h, &fmt, argb))
        ret = qwm_icon_scale (argb, w, h, max_size, width, height);

out:
    XSync (x_dpy, False);
    XSetErrorHandler (old_handler);

    if (icon_trap_error != 0 && ret != NULL) {
        free (ret);
        ret = NULL;
    }

    free (pixels);
    free (mask_bits);
    free (argb);
    if (image != NULL)
        XDestroyImage (image);
    if (mask_image != NULL)
        XDestroyImage (mask_image);

    return ret;
}
