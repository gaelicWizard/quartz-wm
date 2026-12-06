/* frame.m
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

#include "frame.h"
#include "quartz-wm.h"
#include <X11/extensions/applewm.h>

int
frame_titlebar_height (xp_frame_class class)
{
    short x, y, w, h;

    XAppleWMFrameGetRect (x_dpy, class, XP_FRAME_RECT_TITLEBAR,
                          0, 0, 0, 0, 0, 0, 0, 0, &x, &y, &w, &h);

    return h;
}

static BOOL
icon_is_transparent (const uint32_t *argb, size_t n)
{
    size_t i;

    for (i = 0; i < n; i++) {
        if ((argb[i] >> 24) != 0)
            return NO;
    }
    return YES;
}

void
draw_frame (int screen, Window xwindow_id, X11Rect outer_r, X11Rect inner_r,
            xp_frame_class class, xp_frame_attr attr, CFStringRef title,
            int shortcut_index, unsigned int icon_width,
            unsigned int icon_height, const uint32_t *icon_argb)
{
    unsigned char title_bytes[512];
    CFIndex title_length;
    size_t prefix_length = 0;
    const uint32_t *icon_argb_sent = icon_argb;

    if (show_shortcut && enable_key_equivalents)
    {
        if (shortcut_index > 0)
        {
            // E2 8C 98 = PLACE OF INTEREST SIGN
            snprintf((char *)title_bytes, sizeof title_bytes, "\xE2\x8C\x98%d%s",
                     shortcut_index, title == NULL ? "" : " - ");

            prefix_length = strlen((char *)title_bytes);
        }
    }

    if (title == NULL)
        title_length = 0;
    else
    {
        /* FIXME: kind of lame */
        CFStringGetBytes (title, CFRangeMake (0, CFStringGetLength (title)),
                          kCFStringEncodingUTF8, 0,
                          FALSE, title_bytes + prefix_length,
                          sizeof (title_bytes) - prefix_length,
                          &title_length);
    }

    title_length += prefix_length;

    DB("id: 0x%ld outer_r: (%d,%d %dx%d) inner_r: (%d,%d %dx%d) class: 0x%d attr: 0x%d title: %s",
       xwindow_id, outer_r.x, outer_r.y, outer_r.width, outer_r.height,
       inner_r.x, inner_r.y, inner_r.width, inner_r.height, class, attr,
       title_length ? (char *)title_bytes : "(none)");

    /* A fully transparent icon is how a client asks for no icon, which is a 0x0 icon on the wire. */
    if (icon_argb != NULL && icon_is_transparent (icon_argb, (size_t)icon_width * icon_height)) {
        icon_width = icon_height = 0;
        icon_argb_sent = NULL;
    }

    /* The icon call returns False without sending anything when it rejects an argument. */
    if (icon_argb != NULL && frame_icon_supported &&
        XAppleWMFrameDrawWithIcon (x_dpy, screen, xwindow_id, class, attr,
                                   inner_r.x, inner_r.y,
                                   inner_r.width, inner_r.height,
                                   outer_r.x, outer_r.y,
                                   outer_r.width, outer_r.height,
                                   title_length, title_bytes,
                                   icon_width, icon_height, icon_argb_sent))
        return;

    XAppleWMFrameDraw (x_dpy, screen, xwindow_id, class, attr,
                       inner_r.x, inner_r.y,
                       inner_r.width, inner_r.height,
                       outer_r.x, outer_r.y,
                       outer_r.width, outer_r.height,
                       title_length, title_bytes);
}

X11Rect
frame_tracking_rect (X11Rect outer_r, X11Rect inner_r, xp_frame_class class)
{
    short x, y, w, h;

    XAppleWMFrameGetRect (x_dpy, class, XP_FRAME_RECT_TRACKING,
                          inner_r.x, inner_r.y,
                          inner_r.width, inner_r.height,
                          outer_r.x, outer_r.y,
                          outer_r.width, outer_r.height,
                          &x, &y, &w, &h);

    return X11RectMake (x, y, w, h);
}

X11Rect
frame_growbox_rect (X11Rect outer_r, X11Rect inner_r, xp_frame_class class)
{
    short x, y, w, h;

    XAppleWMFrameGetRect (x_dpy, class, XP_FRAME_RECT_GROWBOX,
                          inner_r.x, inner_r.y,
                          inner_r.width, inner_r.height,
                          outer_r.x, outer_r.y,
                          outer_r.width, outer_r.height,
                          &x, &y, &w, &h);

    return X11RectMake (x, y, w, h);
}

unsigned int
frame_hit_test (X11Rect outer_r, X11Rect inner_r, unsigned int class, X11Point p)
{
    return XAppleWMFrameHitTest (x_dpy, class, p.x, p.y,
                                 inner_r.x, inner_r.y,
                                 inner_r.width, inner_r.height,
                                 outer_r.x, outer_r.y,
                                 outer_r.width, outer_r.height);
}
