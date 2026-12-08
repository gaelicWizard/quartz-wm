/* utils.h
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

#ifndef UTILS_H
#define UTILS_H

#include <Foundation/Foundation.h>

#define  Cursor X_Cursor
#include <X11/Xlib.h>
#undef   Cursor

extern int x_get_property (Window xwindow_id, Atom atom, long *dest,
                           unsigned int dest_size, unsigned int min_items);
extern int x_get_property_head (Window xwindow_id, Atom atom, long *dest,
                                unsigned int dest_size, unsigned int min_items);

/* Return the EWMH name (UTF8_STRING), falling back to the ICCCM name converted to UTF-8 (first string only), or nil. */
extern NSString *x_get_window_name (Window xwindow_id, Atom ewmh_atom, Atom icccm_atom);

/* Write VALUE as UTF8_STRING (format 8, without trailing NUL), or delete the property if VALUE is NULL. */
extern void x_set_utf8_property (Window xwindow_id, Atom atom, const char *value);

/* Copy a STRING-like property of fewer than SIZE bytes into BUF, with a final NUL. Return the byte count, or -1 for
 * a missing, longer or non-8-bit property.
 */
extern int x_get_text_property_head (Window xwindow_id, Atom atom, char *buf, size_t size);

/* 16 pt title bar icon slot at a backing scale of 2. */
#define QWM_TITLE_ICON_PIXELS 32

/* Most _NET_WM_ICON items read (2 MB on the wire): a full 512..16 icon set fits. */
#define QWM_NET_WM_ICON_MAX_ITEMS (1L << 19)

/* Scale ARGB (not premultiplied, host order) to fit MAX_SIZE x MAX_SIZE. The
 * image is not scaled up. Return a malloc'd premultiplied ARGB buffer, or NULL
 * for a failed allocation.
 */
extern uint32_t *qwm_icon_scale (const uint32_t *argb, unsigned int w, unsigned int h,
                                 unsigned int max_size, unsigned int *out_w, unsigned int *out_h);

/* Return the best _NET_WM_ICON image, scaled by qwm_icon_scale(), or NULL. */
extern uint32_t *x_get_net_wm_icon (Window xwindow_id, unsigned int max_size,
                                    unsigned int *width, unsigned int *height);

/* Largest WM_HINTS icon pixmap read, in each dimension. */
#define QWM_ICON_PIXMAP_MAX_SIZE 256

/* A visual that a WM_HINTS icon pixmap can use. */
struct qwm_icon_visual {
    Visual *visual;
    int depth;
    Colormap colormap;
};

/* Return a WM_HINTS icon pixmap and optional mask, scaled by qwm_icon_scale(),
 * or NULL. A pixmap of depth 1 is a bitmap; any other depth must match one of
 * VISUALS. X errors from a stale pixmap are trapped.
 */
extern uint32_t *x_get_wm_hints_icon (Pixmap pixmap, Pixmap mask,
                                      const struct qwm_icon_visual *visuals, int n_visuals,
                                      unsigned int max_size, unsigned int *width, unsigned int *height);

#endif /* UTILS_H */
