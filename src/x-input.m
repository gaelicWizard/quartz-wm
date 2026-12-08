/* x-input.m -- event handling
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

#include "quartz-wm.h"
#import "x-screen.h"
#import "x-window.h"
#import "force-quit.h"
#include "frame.h"
#include "moveresize.h"
#include "utils.h"

#include <CoreFoundation/CFSocket.h>
#include <CoreFoundation/CFRunLoop.h>

#include <X11/Xatom.h>
#include <X11/keysym.h>
#include <X11/extensions/applewm.h>
#include <X11/extensions/Xrandr.h>

#include <unistd.h>

extern BOOL _proxy_pb;

/* FIXME: .. */
#define DOUBLE_CLICK_TIME 250

#define BUTTON_MASK \
(Button1Mask | Button2Mask | Button3Mask)

CFRunLoopSourceRef x_dpy_source;

static struct {
    Window down_id;
    Time down_time;			/* milliseconds */
    X11Point down_location;
    X11Point offset;
    X11Rect resize_start;
    unsigned int resize_edges;
    Window drag_id;			/* client id of the window in the move or resize */
    xp_native_window_id drag_osx_id;	/* the native window that the Dock drag began on */
    int click_count;
    unsigned int down_attrs;
    unsigned dragging :1;
    unsigned clicking :1;
    unsigned resizing :1;
    unsigned client_grab :1;		/* set while a _NET_WM_MOVERESIZE drag holds an active pointer grab */
} pointer_state;

/* Timestamp when the X server last told us it's active */
static Time last_activation_time;

static float
point_distance (X11Point a, X11Point b)
{
    float dx, dy;

    dx = b.x - a.x;
    dy = b.y - a.y;

    return sqrt (dx * dx + dy * dy);
}

static inline int
count_bits (uint32_t x)
{
    x = x - ((x >> 1) & 0x55555555);
    x = (x & 0x33333333) + ((x >> 2) & 0x33333333);
    x = (x + (x >> 4)) & 0x0f0f0f0f;
    x = x + (x >> 8);
    x = x + (x >> 16);
    return x & 63;
}

static inline int
buttons_pressed (unsigned int state)
{
    return count_bits (state & BUTTON_MASK);
}

/* End the move or resize in progress. The window of the drag can be gone: its frame or its grab window can be
 * destroyed during the drag, and then no release comes.
 */
static void
end_drag_with_redraw (BOOL redraw)
{
    x_window *w = pointer_state.drag_id ? x_get_window (pointer_state.drag_id) : nil;
    BOOL was_dragging = pointer_state.dragging;
    BOOL was_resizing = pointer_state.resizing;
    xp_native_window_id drag_osx_id = pointer_state.drag_osx_id;

    /* XUngrabPointer releases any grab of this client, the implicit grab of a frame press too. Ungrab only our own
     * active grab.
     */
    if (pointer_state.client_grab)
    {
        XUngrabPointer (x_dpy, CurrentTime);
        pointer_state.down_id = None;
        pointer_state.client_grab = NO;
    }

    pointer_state.dragging = NO;
    pointer_state.resizing = NO;
    pointer_state.resize_edges = 0;
    pointer_state.drag_id = None;
    pointer_state.drag_osx_id = XP_NULL_NATIVE_WINDOW_ID;

    if (was_dragging)
    {
#if MAC_OS_X_VERSION_MIN_REQUIRED >= 1050
        qwm_dock_drag_end(drag_osx_id);
#endif
    }
    else if (was_resizing && w != nil)
    {
        if (redraw)
            [w remove_resizing_title];
        else
            [w clear_resizing_title];
    }
}

static void
end_drag (void)
{
    end_drag_with_redraw (YES);
}

/* Forget the press on a frame or zone of W. Its release can go missing: the server drops the implicit grab when the
 * frame or zone goes away.
 */
static void
reset_press_with_redraw (x_window *w, BOOL redraw)
{
    BOOL need_redraw = NO;

    if (pointer_state.clicking && w != nil)
    {
        unsigned int old_attrs = w->_frame_attr;

        XP_FRAME_ATTR_UNSET_CLICKED (w->_frame_attr, XP_FRAME_ATTRS_ANY_BUTTON);
        need_redraw = (redraw && w->_frame_attr != old_attrs && !w->_removed && !w->_deleted && w->_frame_id != 0);
    }

    pointer_state.down_id = None;
    pointer_state.down_attrs = 0;
    pointer_state.click_count = 0;
    pointer_state.clicking = NO;

    if (need_redraw)
        [w decorate];
}

static void
reset_press (x_window *w)
{
    reset_press_with_redraw (w, YES);
}

void
x_input_end_drag (id window)
{
    x_window *w = window;

    if (pointer_state.drag_id != None && pointer_state.drag_id == w->_id)
        end_drag ();

    if (pointer_state.down_id != None && x_get_window (pointer_state.down_id) == w)
        reset_press (w);
}

void
x_input_window_destroyed (id window, Window xid)
{
    x_window *w = window;

    if (pointer_state.down_id != xid)
        return;

    /* Called while updating inner windows inside decorate_rect:, so clear state without reentering decorate. */
    if (pointer_state.drag_id != None && pointer_state.drag_id == w->_id)
        end_drag_with_redraw (NO);

    reset_press_with_redraw (w, NO);
}

BOOL
x_input_resizing (id window)
{
    x_window *w = window;

    return pointer_state.resizing && pointer_state.drag_id == w->_id;
}

static void
begin_move (x_window *w)
{
    pointer_state.offset.x = w->_current_frame.x - pointer_state.down_location.x;
    pointer_state.offset.y = w->_current_frame.y - pointer_state.down_location.y;
    pointer_state.drag_id = w->_id;
    pointer_state.drag_osx_id = [w get_osx_id];
    pointer_state.dragging = YES;
}

static void
begin_resize (x_window *w, unsigned edges)
{
    pointer_state.resize_start = [w intended_frame];
    pointer_state.resize_edges = edges;
    pointer_state.drag_id = w->_id;
    pointer_state.resizing = YES;
}

static void
move_step (x_window *w, X11Point p)
{
    X11Rect r;

    r = X11RectMake(p.x + pointer_state.offset.x, p.y + pointer_state.offset.y,
                    w->_current_frame.width, w->_current_frame.height);
    r = [w->_screen validate_window_position:r titlebar_height:[w position_strip_height:r]];
    /* The native window id can be unknown until the server sets its property. */
    if (pointer_state.drag_osx_id == XP_NULL_NATIVE_WINDOW_ID)
        pointer_state.drag_osx_id = [w get_osx_id];
#if MAC_OS_X_VERSION_MIN_REQUIRED >= 1050
    qwm_dock_drag_begin(pointer_state.drag_osx_id);
#endif
    [w resize_frame:r];
}

static void
resize_step (x_window *w, X11Point p)
{
    X11Rect r;

    r = [w user_resize_rect:pointer_state.resize_start
                      edges:pointer_state.resize_edges
                      delta:X11PointMake(p.x - pointer_state.down_location.x,
                                         p.y - pointer_state.down_location.y)];
    [w resize_frame:r];
    [w set_resizing_title:r];
}

/* EWMH _NET_WM_MOVERESIZE. The client released its own grab before it sent the message, so take an active grab on the
 * frame. Then the frame gets the motion and the release, as after a press on the frame. The button test after the grab
 * catches a release that came before the grab.
 */
static void
start_client_drag (x_window *w, const XClientMessageEvent *e)
{
    long direction = e->data.l[2];
    unsigned edges = 0;
    XID cursor = None;
    Window root, child;
    int x, y, wx, wy, status;
    unsigned int mask = 0;
    X11Point press, pointer;

    /* x_get_window also maps the frame, tracking and zone ids. The message names the client window. */
    if (e->window != w->_id)
        return;

    if (direction == NET_WM_MOVERESIZE_CANCEL)
    {
        if (pointer_state.client_grab && pointer_state.drag_id == w->_id)
            end_drag ();
        return;
    }

    /* No keyboard move or resize. */
    if (direction != NET_WM_MOVERESIZE_MOVE && qwm_net_wm_moveresize_edges (direction) == 0)
        return;

    /* A press on our own frame or zone is in progress. The client did not get that press, and a grab now would take
     * over our implicit grab. The press of a frame or zone that is gone does not count.
     */
    if (pointer_state.dragging || pointer_state.resizing
        || (pointer_state.down_id != None && x_get_window (pointer_state.down_id) != nil))
        return;

    if (direction == NET_WM_MOVERESIZE_MOVE)
    {
        if (![w client_can_move])
            return;
    }
    else
    {
        edges = [w client_resize_edges:qwm_net_wm_moveresize_edges (direction)];
        if (edges == 0)
            return;
        cursor = [w resize_cursor_for_edges:edges];
    }

    /* After the grab, a release goes to the frame. A click count left from a title-bar double click would then shade
     * or minimize the window.
     */
    reset_press (nil);

    status = XGrabPointer (x_dpy, w->_frame_id, False,
                           ButtonPressMask | ButtonReleaseMask | PointerMotionMask | PointerMotionHintMask,
                           GrabModeAsync, GrabModeAsync, None, cursor, CurrentTime);
    if (status != GrabSuccess)
    {
        DB ("_NET_WM_MOVERESIZE: XGrabPointer on 0x%lx failed: %d", w->_frame_id, status);
        return;
    }

    if (w->_removed
        || !XQueryPointer (x_dpy, w->_frame_id, &root, &child, &x, &y, &wx, &wy, &mask)
        || w->_removed
        || !qwm_net_wm_moveresize_button_held (e->data.l[3], mask))
    {
        XUngrabPointer (x_dpy, CurrentTime);
        return;
    }

    /* The window follows the pointer from the press point. A press point off the window makes the window jump. */
    pointer = X11PointMake (x, y);
    press = X11PointMake (e->data.l[0], e->data.l[1]);
    if (!X11RectContainsPoint (w->_current_frame, press))
        press = pointer;

    pointer_state.client_grab = YES;
    pointer_state.down_id = w->_frame_id;
    pointer_state.down_location = press;

    /* The client applied its own drag threshold. */
    if (direction == NET_WM_MOVERESIZE_MOVE)
    {
        begin_move (w);
        move_step (w, pointer);
    }
    else
    {
        begin_resize (w, edges);
        resize_step (w, pointer);
    }
}

static void *
list_next (x_list *lst, void *item)
{
    x_list *node;

    node = x_list_find (lst, item);

    if (node != NULL)
    {
        node = node->next;
        if (node == NULL)
            node = lst;
    }

    if (node != NULL && node->data != item)
        return node->data;

    return NULL;
}

static void
next_window (Time timestamp, Bool reversed)
{
    x_window *w, *x;
    x_list *lst;

    w = x_get_active_window ();
    if (w != nil)
    {
        lst = x_list_copy (w->_screen->_window_list);
        if (reversed)
            lst = x_list_reverse (lst);

        x = list_next (lst, w);

        /* Skip minimized windows. */
        while (x != nil && x != w && (x->_minimized || x->_collapsed_with_parent))
            x = list_next (lst, x);

        [x activate:timestamp];

        x_list_free (lst);
    }
}

static void
x_event_button (XButtonEvent *e)
{
    x_window *w = x_get_window (e->window);

    /* Any client can send a button event to a window. Act only on events from the server. */
    if (w == nil || e->send_event)
        return;

    if (e->type == ButtonPress)
        x_note_user_time (e->time);

    if (e->window == w->_id)
    {
        /* Swallow the first activating click. Since the X server activates
         us we need to look at timestamps to handle the case where the
         user activated X by clicking on the already focused window. Use
         a 100ms window for this. */

        if ((!w->_focused || (e->time - last_activation_time) < 100)
            && [w focus:e->time])
        {
            if (w->_always_click_through || focus_click_through)
            {
                XAllowEvents (x_dpy, ReplayPointer, e->time);
                XUngrabPointer (x_dpy, e->time);
            }
            else
            {
                XAllowEvents (x_dpy, AsyncPointer, e->time);
            }
        }
        else
        {
            [w raise];
            XAllowEvents (x_dpy, ReplayPointer, e->time);
            XUngrabPointer (x_dpy, e->time);
        }
    }
    else if ((e->window == w->_frame_id && e->button <= 3)
             || (e->button == Button1 && [w resize_edges_for_window:e->window] != 0))
    {
        unsigned int old_attrs = w->_frame_attr;
        X11Point p = X11PointMake (e->x, e->y);
        BOOL zone = e->window != w->_frame_id;
        BOOL retained = NO;

        if (e->type == ButtonPress)
        {
            if (buttons_pressed (e->state) == 0)
            {
                /* First button press */

                if (pointer_state.client_grab)
                {
                    /* The press arrived here only because our active grab was still held after a missed release. */
                    end_drag ();
                    return;
                }

                end_drag ();

                /* FIXME: wrap around? */
                if (e->time - pointer_state.down_time < DOUBLE_CLICK_TIME)
                    pointer_state.click_count++;
                else
                    pointer_state.click_count = 1;

                /* A resize zone never shades or minimizes the window, and never starts a double click. */
                if (zone)
                    pointer_state.click_count = 0;

                pointer_state.down_location.x = e->x_root;
                pointer_state.down_location.y = e->y_root;
                pointer_state.down_id = e->window;
                pointer_state.down_time = e->time;
                /* A zone has no title-bar button under it: its shape leaves them out. */
                pointer_state.down_attrs = zone ? 0 : [w hit_test_frame:p];

                if ((pointer_state.down_attrs
                     & (w->_frame_attr & XP_FRAME_ATTRS_ANY_BUTTON)) != 0)
                {
                    pointer_state.clicking = YES;
                    XP_FRAME_ATTR_SET_CLICKED (w->_frame_attr,
                                               pointer_state.down_attrs
                                               & XP_FRAME_ATTRS_ANY_BUTTON);
                }
                else
                {
                    [w focus:e->time raise:!(e->state & x_meta_mod)];
                }
            }
        }
        else if (e->type == ButtonRelease)
        {
            if (buttons_pressed (e->state) == 1)
            {
                /* Releasing last button */

                if (pointer_state.dragging || pointer_state.resizing)
                {
                    end_drag ();
                }
                else if (pointer_state.clicking)
                {
                    unsigned int attrs;

                    /* Test the release location */
                    attrs = [w hit_test_frame:p];

                    /* Only if it went pressed the same button it came released on */
                    attrs &= pointer_state.down_attrs;

                    XP_FRAME_ATTR_UNSET_CLICKED (w->_frame_attr,
                                                 XP_FRAME_ATTRS_ANY_BUTTON);

                    /* Update prelight bit, we ignored tracking events
                     while clickiing. */
                    w->_frame_attr &= ~XP_FRAME_ATTR_PRELIGHT;
                    w->_frame_attr |= attrs & XP_FRAME_ATTR_PRELIGHT;

                    pointer_state.clicking = NO;
                    pointer_state.down_id = 0;

                    /* The close can run x_input_run, which can remove and release the window. */
                    [w retain];
                    retained = YES;

                    if (attrs & XP_FRAME_ATTR_CLOSE_BOX)
                        [w do_close:e->time user:YES];
                    else if (attrs & XP_FRAME_ATTR_COLLAPSE)
                        [w do_collapse];
                    else if (attrs & XP_FRAME_ATTR_ZOOM)
                        [w do_zoom];
                }
                else if (pointer_state.click_count == 2)
                {
                    if (w->_shadable && window_shading)
                        [w do_toggle_shaded:e->time];
                    else if ((w->_frame_attr & XP_FRAME_ATTR_COLLAPSE) &&
                             minimize_on_double_click)
                        [w do_collapse];
                }

                pointer_state.down_id = 0;
            }
        }

        if (!w->_removed && w->_frame_attr != old_attrs)
        {
            [w decorate];
        }

        if (retained)
            [w release];
    }
}

static void
x_event_motion_notify (XMotionEvent *e)
{
    x_window *w = x_get_window (e->window);

    if (w == nil || e->send_event)
        return;

#if 0
    if (e->window == w->_id)
    {
        XAllowEvents (x_dpy, ReplayPointer, e->time);
        XUngrabPointer (x_dpy, e->time);
    }
    else
#endif
        if (e->window == pointer_state.down_id)
        {
            X11Point p, wp;
            unsigned int old_attrs = w->_frame_attr, attrs;

            Window tem_w;
            unsigned int tem_i;
            int x, y, wx, wy;

            XQueryPointer (x_dpy, e->window, &tem_w, &tem_w,
                           &x, &y, &wx, &wy, &tem_i);

            p = X11PointMake(x, y);
            wp = X11PointMake(wx, wy);

            if (buttons_pressed (e->state) == 0)
            {
                /* We must have missed the button-release */
                end_drag ();
                reset_press (w);
                old_attrs = w->_frame_attr;
            }
            else if ((pointer_state.dragging || pointer_state.resizing) && w->_id != pointer_state.drag_id)
            {
                /* The drag belongs to another window. */
                end_drag ();
            }

            if (pointer_state.dragging)
            {
                move_step (w, p);
            }
            else if (pointer_state.resizing)
            {
                resize_step (w, p);
            }
            else if (pointer_state.clicking)
            {
                attrs = [w hit_test_frame:wp];

                if ((attrs & XP_FRAME_ATTRS_ANY_BUTTON)
                    != (pointer_state.down_attrs & XP_FRAME_ATTRS_ANY_BUTTON))
                {
                    /* Moved off the button we clicked on, change its state. */

                    XP_FRAME_ATTR_UNSET_CLICKED (w->_frame_attr, XP_FRAME_ATTRS_ANY_BUTTON);
                }
                else
                {
                    XP_FRAME_ATTR_SET_CLICKED (w->_frame_attr,
                                               pointer_state.down_attrs
                                               & XP_FRAME_ATTRS_ANY_BUTTON);
                }
            }
            else
            {
                /* See if we moved far enough to start dragging the window. */

                if ((e->state & BUTTON_MASK) != 0
                    && point_distance (pointer_state.down_location, p) >= DRAG_THRESHOLD)
                {
                    unsigned int edges = [w resize_edges_for_window:e->window];

                    if (edges != 0)
                    {
                        begin_resize (w, edges);
                        resize_step (w, p);
                    }
                    /* A title-bar press next to a top zone can pass over the zone before it starts the move. */
                    else if (e->window == w->_frame_id && w->_movable
                             && (e->subwindow == None || [w resize_edges_for_window:e->subwindow] != 0))
                    {
                        begin_move (w);
                        move_step (w, p);
                    }
                }
            }

            if (w->_frame_attr != old_attrs)
            {
                [w decorate];
            }
        }
}

static void
x_event_key (XKeyEvent *e)
{
    int grave_code = XKeysymToKeycode (x_dpy, XK_grave);

    /* quartz-wm gets a key only through its own grabs. */
    if (e->type == KeyPress && !e->send_event)
        x_note_user_time (e->time);

    if(grave_code != 0 && grave_code == (int) e->keycode && x_meta_mod != 0)
    {
        if(e->state == (ShiftMask | x_meta_mod)) {
            if(e->type == KeyPress)
                next_window (e->time, TRUE);
            XAllowEvents (x_dpy, AsyncKeyboard, e->time);
            return;
        } else if(e->state == x_meta_mod) {
            if(e->type == KeyPress)
                next_window (e->time, FALSE);
            XAllowEvents (x_dpy, AsyncKeyboard, e->time);
            return;
        }
    }
    XAllowEvents (x_dpy, ReplayKeyboard, e->time);
    XUngrabKeyboard (x_dpy, e->time);
}

static void
x_event_property_notify (XPropertyEvent *e)
{
    x_window *w;

    if (e->atom == atoms.net_wm_user_time)
    {
        x_window *a = x_get_active_window ();

        /* EWMH 5.15: the client that has the active window updates the value at each user action. A background
         * client or a forged event must not refuse the windows of other clients.
         */
        if (!e->send_event && e->state == PropertyNewValue && x_get_is_active () && a != nil && a->_focused
            && e->window == (a->_user_time_window != None ? a->_user_time_window : a->_id))
            x_note_window_user_time (e->window, e->time);
        return;
    }

    w = x_get_window (e->window);
    if (w == nil || e->window != w->_id)
        return;

    [w property_changed:e->atom];
}

static void x_event_client_message (XClientMessageEvent *e) {
    x_window *w;

    if (e->format != 32)
        return;

    /* EWMH 4.5: the client asks before it maps the window, so quartz-wm does not manage it yet. */
    if (e->message_type == atoms.net_request_frame_extents) {
        [x_window request_frame_extents:e->window];
        return;
    }

    /* EWMH 6.1: the client sends the ping back to the root. */
    if (e->message_type == atoms.wm_protocols && (Atom) e->data.l[0] == atoms.net_wm_ping
        && x_get_screen_with_root (e->window) != nil) {
        [x_window ping_reply:(Window) (uint32_t) e->data.l[2] time:(Time) (uint32_t) e->data.l[1]];
        return;
    }

    w = x_get_window(e->window);
    if (w == nil)
        return;

    if(e->message_type == atoms.wm_change_state) {
        if (e->data.l[0] == IconicState)
            [w do_collapse];
    } else if(e->message_type == atoms.net_active_window) {
        x_window *active = x_get_active_window ();
        BOOL from_active = x_get_is_active () && active != nil && active->_focused
            && e->data.l[2] != 0 && (Window) (uint32_t) e->data.l[2] == active->_id;
        qwm_activate d = qwm_user_time_activate (x_get_user_time (), e->data.l[0], (uint32_t) e->data.l[1],
                                                 from_active, x_get_is_active ());

        DB("_NET_ACTIVE_WINDOW 0x%lx source %ld time %u requestor 0x%lx decision %d", w->_id, e->data.l[0],
           (uint32_t) e->data.l[1], (unsigned long) (uint32_t) e->data.l[2], (int) d);
        if (d == QWM_ACTIVATE_HONOR)
            [w activate:x_current_timestamp ()];
        else
            [w set_demands_attention:YES];
    } else if(e->message_type == atoms.net_close_window) {
        /* EWMH 4.1: data.l[0] is the timestamp of the request. Any client can send it. */
        [w do_close:(Time) (uint32_t) e->data.l[0] user:NO];
    } else if(e->message_type == atoms.net_wm_moveresize) {
        start_client_drag (w, e);
    } else if(e->message_type == atoms.net_moveresize_window) {
        [w do_net_moveresize:e->data.l[0] x:e->data.l[1] y:e->data.l[2] width:e->data.l[3] height:e->data.l[4]];
    } else if(e->message_type == atoms.net_restack_window) {
        /* EWMH 4.4: data.l[0] = source, data.l[1] = sibling, data.l[2] = stack mode (client window IDs only). */
        Window sib = (Window) (uint32_t) e->data.l[1];
        x_window *s = sib != None ? x_get_window (sib) : nil;

        DB("_NET_RESTACK_WINDOW 0x%lx source %ld sibling 0x%lx mode %ld", e->window, e->data.l[0], sib, e->data.l[2]);
        if (e->window == w->_id && (sib == None || (s != nil && s->_id == sib)))
            [w->_screen restack_request:w sibling:s mode:e->data.l[2]];
    } else if(e->message_type == atoms.net_wm_state) {
        if (e->data.l[1] != 0)
            [w do_net_wm_state_change:e->data.l[0] atom:e->data.l[1]];
        if (e->data.l[2] != 0)
            [w do_net_wm_state_change:e->data.l[0] atom:e->data.l[2]];
    }
}

static void
x_event_destroy_notify (XDestroyWindowEvent *e)
{
    x_window *w;

    /* A managed client window can also be the user-time window of another client, and the client can reuse the id.
     * Any client can send a DestroyNotify to the root.
     */
    if (!e->send_event)
    {
        x_forget_user_time_window (e->window);
        x_forget_take_focus_zero (e->window);
    }

    w = x_get_window (e->window);
    if (w == nil || e->window != w->_id)
        return;

    [w->_screen remove_window:w];
}

/* Another window manager took WM_S<n>, so it manages the screen from now on. */
static void
x_event_selection_clear (XSelectionClearEvent *e)
{
    x_list *node;

    for (node = screen_list; node != NULL; node = node->next)
    {
        if ([(x_screen *) node->data owns_selection_window:e->window])
        {
            qwm_log_error("another window manager took over; exiting");
            x_shutdown ();
        }
    }
}

static void
x_event_selection_request (XSelectionRequestEvent *e)
{
    x_list *node;

    for (node = screen_list; node != NULL; node = node->next)
    {
        if ([(x_screen *) node->data owns_selection_window:e->owner])
        {
            [(x_screen *) node->data reply_selection_request:e];
            return;
        }
    }
}

static void
x_event_map_request (XMapRequestEvent *e)
{
    x_window *w = x_get_window (e->window);

    if (w == nil)
    {
        XWindowAttributes attr;
        x_screen *s;

        XGetWindowAttributes (x_dpy, e->window, &attr);
        s = x_get_screen (attr.screen);
        if (s == nil)
            return;

        [s adopt_window:e->window initializing:NO];
    }
    else
    {
        /* Remapping a window is the signal to make it become non-iconic. */
        qwm_map_focus decision = [w map_focus_decision];

        if (w->_removed)
            return;

        w->_unmapped = NO;
        if (decision == QWM_MAP_FOCUS)
            [w activate:CurrentTime];
        else
        {
            [w show];
            if (decision == QWM_MAP_REFUSE)
                [w set_demands_attention:YES];
        }
    }
}

static void
x_event_reparent_notify (XReparentEvent *e)
{
    x_window *w = x_get_window (e->window);

    if (w == nil || w->_id != e->window || w->_id != e->event)
        return;

    [w->_screen remove_window:w];

    XReparentWindow (x_dpy, e->window, e->parent, e->x, e->y);
}

static void
x_event_unmap_notify (XUnmapEvent *e)
{
    x_window *w = x_get_window (e->window);

    if (w == nil || w->_id != e->window
        || (e->event != w->_id && !e->send_event))
    {
        return;
    }

    w->_unmapped = YES;
    /* A destroyed window gives BadWindow here. x_error_handler handles it, as for the XDeleteProperty below. */
    [w clear_state_at_withdraw];
    [w->_screen remove_window:w];

    XDeleteProperty (x_dpy, e->window, atoms.wm_state);
}

static void
x_event_focus (XFocusChangeEvent *e)
{
    x_window *w = x_get_window (e->window);

    /* A keyboard grab (e.g., for a popup menu) does not move focus; real focus changes during a grab arrive as
     * NotifyWhileGrabbed.
     */
    if (e->detail == NotifyPointer || e->mode == NotifyGrab || e->mode == NotifyUngrab || w == nil)
        return;

    if (e->type == FocusIn)
    {
        [w x_focus_in];
    }
    else if (e->type == FocusOut)
    {
        if (e->detail != NotifyInferior)
        {
            [w x_focus_out];
        }
    }
}

static void
x_event_crossing (XCrossingEvent *e)
{
    x_window *w = x_get_window (e->window);

    if (w == nil)
        return;

    if (e->window == w->_tracking_id)
    {
        if (pointer_state.clicking)
            return;

        if (e->type == EnterNotify)
            w->_frame_attr |= XP_FRAME_ATTR_PRELIGHT;
        else if (e->type == LeaveNotify)
            w->_frame_attr &= ~XP_FRAME_ATTR_PRELIGHT;

        [w decorate];
    }
    else if (e->window == w->_frame_id && focus_follows_mouse)
    {
        if (e->type == EnterNotify)
            [w focus:e->time raise:NO];
    }
}

static void
x_event_configure_notify (XConfigureEvent *e)
{
    x_window *w;
    x_screen *s;

    if (e->send_event)
        return;

    w = x_get_window (e->window);

    if (w != nil)
    {
        X11Rect r = X11RectMake (e->x, e->y, e->width, e->height);

        if (e->window == w->_frame_id)
        {
            [w report_frame_size:r];
        }
    }
    else
    {
        s = x_get_screen_with_root (e->window);

        if (s != nil)
        {
            if(!XRRUpdateConfiguration((XEvent *)e)) {
                qwm_log_warning("XRRUpdateConfiguration failed.");
            }

            [s update_geometry];
            [s update_net_workarea];
            [s foreach_window:@selector (validate_position)];
        }
    }
}

static void x_event_configure_request(XConfigureRequestEvent *e) {
    x_window *w = x_get_window (e->window);

    XWindowChanges client_changes;

    /* Drop requests targeting WM-owned frames/zones and synthetic requests for unmanaged windows so clients cannot
     * abuse the XConfigureWindow pass-through below with quartz-wm's authority.
     */
    if (w != nil && e->window != w->_id) {
        DB("drop request for frame or zone 0x%lx of 0x%lx", e->window, w->_id);
        return;
    }
    if (w == nil && e->send_event) {
        DB("drop synthetic request for unmanaged window 0x%lx", e->window);
        return;
    }

    if(w == nil) {
        /* whatever.. */

        client_changes.stack_mode = e->detail;
        client_changes.sibling = e->above;
        client_changes.x = e->x;
        client_changes.y = e->y;
        client_changes.width = e->width;
        client_changes.height = e->height;

        XConfigureWindow (x_dpy, e->window, e->value_mask, &client_changes);

        return;
    }

    if(e->value_mask & CWBorderWidth)
        w->_xattr.border_width = e->border_width;

    //[w update_shaped];

    if(e->value_mask & (CWX | CWY | CWWidth | CWHeight)) {
        X11Rect client_rect = X11RectMake(w->_xattr.x, w->_xattr.y,
                                          w->_xattr.width, w->_xattr.height);
        if (e->value_mask & CWX)
            client_rect.x = e->x;
        if (e->value_mask & CWY)
            client_rect.y = e->y;
        if (e->value_mask & CWWidth)
            client_rect.width = e->width;
        if (e->value_mask & CWHeight)
            client_rect.height = e->height;

        [w resize_client:client_rect];
    }

    if (e->value_mask & CWStackMode) {
        x_window *sib = nil;

        if (e->value_mask & CWSibling) {
            sib = x_get_window (e->above);
            if (sib == nil || sib->_id != e->above || sib == w || sib->_removed || sib->_deleted ||
                sib->_screen != w->_screen)
                return;
        }
        [w->_screen restack_window:w sibling:sib mode:e->detail];
    }
}

static void
x_event_shape_notify (XShapeEvent *e)
{
    x_window *w = x_get_window (e->window);

    if (w == nil || w->_id != e->window || e->kind != ShapeBounding)
        return;

    w->_shaped = e->shaped ? YES : NO;
    w->_shaped_empty = (e->shaped && (e->width <= 0 || e->height <= 0));

    [w update_shape];
}

static void
x_event_expose (XExposeEvent *e)
{
    x_window *w = x_get_window (e->window);

    if (w == nil || w->_frame_id != e->window)
        return;

    if (e->count == 0)
        [w expose];
}

static void
x_event_colormap_notify (XColormapEvent *e)
{
    x_window *w = x_get_window (e->window);

    if (w == nil || w->_id != e->window || e->new == 0)
        return;

    if (w->_focused)
        [w install_colormaps];
}

static void
x_event_mapping_notify (XMappingEvent *e __unused)
{
    x_update_keymap ();
}

static void
x_event_apple_wm_notify (XAppleWMNotifyEvent *e)
{
    static const char *controller_kinds[] = {
        "Minimizewindow", "ZoomWindow", "CloseWindow",
        "BringAllToFront", "HideWindow", "HideAll", "ShowAll",
        "Unknown", "Unknown", "WindowMenuItem", "WindowMenuNotify",
        "NextWindow", "PreviousWindow", "ReopenApplication",
        "ForceQuitAccepted", "ForceQuitDeclined",
    };

    static const char *activation_kinds[] = {
        "IsActive", "IsInactive", "ReloadPreferences"
    };

    /* Another client can send these events with XSendEvent. Only the server may ask quartz-wm to act. */
    if (e->send_event)
        return;

    switch (e->type - x_apple_wm_event_base)
    {
        case AppleWMControllerNotify:
            if (e->kind >= 0 && e->kind < (int) (sizeof (controller_kinds)
                                                 / sizeof (controller_kinds[0])))
            {
                DB("kind %s arg %d", controller_kinds[e->kind], e->arg);
            }
            else
            {
                DB("kind %d arg %d", e->kind, e->arg);
            }

            /* A controller event comes from a user action in X11.app. X11.app also sends WindowMenuNotify after
             * each menu update, which no user action causes.
             */
            if (e->kind != AppleWMWindowMenuNotify)
                x_note_user_time (e->time);

            switch (e->kind)
        {
                x_window *w;

            case AppleWMMinimizeWindow:
            case AppleWMZoomWindow:
            case AppleWMCloseWindow:
            case AppleWMHideWindow:
                w = x_get_active_window ();
                if (w != nil)
                {
                    if (e->kind == AppleWMMinimizeWindow)
                        [w do_collapse];
                    else if (e->kind == AppleWMZoomWindow)
                        [w do_zoom];
                    else if (e->kind == AppleWMCloseWindow)
                        [w do_close:e->time user:YES];
                    else if (e->kind == AppleWMHideWindow)
                        [w do_hide];
                }
                break;

            case AppleWMBringAllToFront:
                x_show_all (e->time, NO);
                x_bring_all_to_front (e->time);
                break;

            case AppleWMHideAll:
                x_hide_all (e->time);
                break;

            case AppleWMShowAll:
                x_show_all (e->time, NO);
                break;

            case AppleWMWindowMenuItem:
                x_activate_window_in_menu (e->arg, e->time);
                break;

            case AppleWMWindowMenuNotify:
                /* FIXME: do something? */
                break;

            case AppleWMNextWindow:
                next_window (e->time, FALSE);
                break;

            case AppleWMPreviousWindow:
                next_window (e->time, TRUE);
                break;

            case AppleWMReopenApplication:
                x_reopen_application (e->time);
                break;

            case AppleWMForceQuitAccepted:
            case AppleWMForceQuitDeclined:
                qwm_force_quit_answered (e->arg, e->kind == AppleWMForceQuitAccepted);
                break;
        }
            break;

        case AppleWMActivationNotify:
            if (e->kind >= 0 && e->kind < (int) (sizeof (activation_kinds)
                                                 / sizeof (activation_kinds[0])))
            {
                DB("kind %s arg %d", activation_kinds[e->kind], e->arg);
            }
            else
            {
                DB("kind %d arg %d", e->kind, e->arg);
            }

            switch (e->kind)
        {
            case AppleWMIsActive:
                last_activation_time = e->time;
                x_note_user_time (e->time);
                x_set_is_active (YES);
                break;

            case AppleWMIsInactive:
                end_drag ();
                reset_press (pointer_state.down_id != None ? x_get_window (pointer_state.down_id) : nil);
                x_note_inactive_time (e->time);
                x_set_is_active (NO);
                break;

            case AppleWMReloadPreferences:
                prefs_reload = YES;
                break;
        }
            break;
    }
}

static const char *
event_name (int type)
{
    switch (type)
    {
        static char buf[64];

        case KeyPress: return "KeyPress";
        case KeyRelease: return "KeyRelease";
        case ButtonPress: return "ButtonPress";
        case ButtonRelease: return "ButtonRelease";
        case MotionNotify: return "MotionNotify";
        case EnterNotify: return "EnterNotify";
        case LeaveNotify: return "LeaveNotify";
        case FocusIn: return "FocusIn";
        case FocusOut: return "FocusOut";
        case KeymapNotify: return "KeymapNotify";
        case Expose: return "Expose";
        case GraphicsExpose: return "GraphicsExpose";
        case NoExpose: return "NoExpose";
        case VisibilityNotify: return "VisibilityNotify";
        case CreateNotify: return "CreateNotify";
        case DestroyNotify: return "DestroyNotify";
        case UnmapNotify: return "UnmapNotify";
        case MapNotify: return "MapNotify";
        case MapRequest: return "MapRequest";
        case ReparentNotify: return "ReparentNotify";
        case ConfigureNotify: return "ConfigureNotify";
        case ConfigureRequest: return "ConfigureRequest";
        case GravityNotify: return "GravityNotify";
        case ResizeRequest: return "ResizeRequest";
        case CirculateNotify: return "CirculateNotify";
        case CirculateRequest: return "CirculateRequest";
        case PropertyNotify: return "PropertyNotify";
        case SelectionClear: return "SelectionClear";
        case SelectionRequest: return "SelectionRequest";
        case SelectionNotify: return "SelectionNotify";
        case ColormapNotify: return "ColormapNotify";
        case ClientMessage: return "ClientMessage";
        case MappingNotify: return "MappingNotify";

        default:
            if (type == x_shape_event_base + ShapeNotify)
                return "ShapeNotify";
            else if (type == x_apple_wm_event_base + AppleWMControllerNotify)
                return "AppleWMControllerNotify";
            else if (x_sync_supported && type == x_sync_event_base + XSyncAlarmNotify)
                return "SyncAlarmNotify";
            sprintf (buf, "Unknown:%d", type);
            return buf;
    }
}

void
x_input_run (void)
{
    while (XPending (x_dpy) != 0)
    {
        XEvent e;

        XNextEvent (x_dpy, &e);

        DB("<%s window:%lx>", event_name (e.type), e.xany.window);

        switch (e.type)
        {
            case KeyPress:
            case KeyRelease:
                x_event_key (&e.xkey);
                break;

            case ButtonPress:
            case ButtonRelease:
                x_event_button (&e.xbutton);
                break;

            case MotionNotify:
                x_event_motion_notify (&e.xmotion);
                break;

            case FocusIn:
            case FocusOut:
                x_event_focus (&e.xfocus);
                break;

            case EnterNotify:
            case LeaveNotify:
                x_event_crossing (&e.xcrossing);
                break;

            case DestroyNotify:
                x_event_destroy_notify (&e.xdestroywindow);
                break;

            case UnmapNotify:
                x_event_unmap_notify (&e.xunmap);
                break;

            case MapRequest:
                x_event_map_request (&e.xmaprequest);
                break;

            case SelectionRequest:
                x_event_selection_request (&e.xselectionrequest);
                break;

            case SelectionClear:
                x_event_selection_clear (&e.xselectionclear);
                break;

            case ReparentNotify:
                x_event_reparent_notify (&e.xreparent);
                break;

            case ConfigureRequest:
                x_event_configure_request (&e.xconfigurerequest);
                break;

            case ConfigureNotify:
                x_event_configure_notify (&e.xconfigure);
                break;

            case PropertyNotify:
                x_event_property_notify (&e.xproperty);
                break;

            case ClientMessage:
                x_event_client_message (&e.xclient);
                break;

            case Expose:
                x_event_expose (&e.xexpose);
                break;

            case ColormapNotify:
                x_event_colormap_notify (&e.xcolormap);
                break;

            case MappingNotify:
                x_event_mapping_notify (&e.xmapping);
                break;

            default:
                if (e.type == x_shape_event_base + ShapeNotify)
                    x_event_shape_notify ((XShapeEvent *) &e);
                else if (e.type - x_apple_wm_event_base >= 0
                         && e.type - x_apple_wm_event_base < AppleWMNumberEvents)
                {
                    x_event_apple_wm_notify ((XAppleWMNotifyEvent *) &e);
                }
                else if (x_sync_supported && e.type == x_sync_event_base + XSyncAlarmNotify)
                    [x_window sync_alarm_notify:(XSyncAlarmNotifyEvent *) &e];
                break;
        }

#ifdef CHECK_WINDOWS
        x_check_windows ();
#endif
    }
}

static int
add_input_socket (int sock, CFOptionFlags callback_types,
                  CFSocketCallBack callback, const CFSocketContext *ctx,
                  CFRunLoopSourceRef *cf_source)
{
    CFSocketRef cf_sock;

    cf_sock = CFSocketCreateWithNative (kCFAllocatorDefault, sock,
                                        callback_types, callback, ctx);
    if (cf_sock == NULL)
    {
        close (sock);
        return FALSE;
    }

    *cf_source = CFSocketCreateRunLoopSource (kCFAllocatorDefault,
                                              cf_sock, 0);
    CFRelease (cf_sock);

    if (*cf_source == NULL)
        return FALSE;

    CFRunLoopAddSource (CFRunLoopGetCurrent (),
                        *cf_source, kCFRunLoopDefaultMode);
    return TRUE;
}

static void
x_input_callback (CFSocketRef sock __unused, CFSocketCallBackType type __unused,
                  CFDataRef address __unused, const void *data __unused,
                  void *info __unused)
{
    x_input_run ();
}

void
x_input_register (void)
{
    if (!add_input_socket (ConnectionNumber (x_dpy), kCFSocketReadCallBack,
                           x_input_callback, NULL, &x_dpy_source))
    {
        exit (1);
    }
}
