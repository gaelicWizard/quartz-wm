/* x-window.m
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
#import "x-window.h"
#include "frame.h"
#include "utils.h"
#include "names.h"
#import "client-process.h"
#import "force-quit.h"

#include <X11/Xutil.h>
#include <X11/Xatom.h>
#include <X11/cursorfont.h>
#include <X11/keysym.h>
#include <X11/extensions/applewm.h>

#define WINDOW_PLACE_DELTA_X 20
#define WINDOW_PLACE_DELTA_Y 20

@interface x_window (local)
- (void) update_wm_name;
- (void) update_wm_icon_name;
- (void) update_wm_protocols;
- (void) update_user_time_window;
- (void) update_sync_counter;
- (void) destroy_sync_alarm;
- (void) send_sync_request;
- (void) end_sync_wait;
- (void) sync_timed_out;
- (BOOL) release_sync_wait;
- (void) update_wm_hints;
- (void) update_icon;
- (void) schedule_icon_update:(NSTimeInterval)delay;
- (void) schedule_wm_hints_icon_update;
- (void) update_wm_hints_icon;
- (void) update_size_hints;
- (void) update_frame;
- (void) update_net_wm_type_hints;
- (void) update_net_wm_state_hints;
- (void) update_net_wm_state_property;
- (void) update_motif_hints;
- (void) update_parent;
- (void) update_group;
- (void) update_shape:(X11Rect)or;
- (void) decorate_rect:(X11Rect)or;
- (void) finish_frame_change;
- (xp_frame_class) get_xp_frame_class;
- (void) map_unmap_client;
- (BOOL) is_maximized;
- (BOOL) is_maximized_horz;
- (BOOL) is_maximized_vert;
- (void) maximize_axis:(BOOL)horz mode:(int)mode;
- (BOOL) is_maximized_rect:(X11Rect)r;
- (BOOL) can_shade;
- (BOOL) frame_rebuild_deferred;
- (void) apply_stale_frame_hints;
- (void) move_frame_for_title_height:(int)old_height maximized:(BOOL)was_maximized;
- (void) fit_client_to_frame;
- (void) relink_transients:(x_list *)children;
- (void) do_maximize;
- (void) do_fullscreen:(BOOL)flag;
- (void) do_uncollapse_and_tell_dock:(BOOL)tell_dock with_animation:(BOOL)anim;
- (x_list *) transient_group;
- (BOOL) ancestor_above;
- (BOOL) ancestor_blocks_below;
- (void) compute_layer;
- (BOOL) recompute_descendants;
- (void) layer_recompute:(int)old_level rank:(int)old_rank;
- (void) reevaluate_layer;
- (void) raise_layer_group;
- (void) layer_changed;
- (void) change_layer:(int)mode below:(BOOL)below;
- (void) restack_if_layer_changed;
- (void) collapse_transients;
- (void) uncollapse_transients;
- (NSString *) resizing_title;
- (NSString *) title;
- (void) title_changed;
- (NSString *) client_icon_name;
- (NSString *) dock_title;
- (X11Rect) validate_frame_rect:(X11Rect)r
                      from_user:(BOOL)uflag constrain:(BOOL)cflag;
- (X11Rect) frame_inner_rect:(X11Rect)or;
- (X11Rect) client_rect:(X11Rect)or;
- (X11Rect) client_rect:(X11Rect)or gravity:(int)gravity;
- (X11Rect) construct_frame_from_winrect:(X11Rect)winrect gravity:(int)gravity;
@end

static const char *gravity_type(int gravity) {
    switch(gravity) {
        case NorthWestGravity:
            return "NorthWestGravity";
        case NorthGravity:
            return "NorthGravity";
        case NorthEastGravity:
            return "NorthEastGravity";
        case WestGravity:
            return "WestGravity";
        case CenterGravity:
            return "CenterGravity";
        case EastGravity:
            return "EastGravity";
        case SouthWestGravity:
            return "SouthWestGravity";
        case SouthGravity:
            return "SouthGravity";
        case SouthEastGravity:
            return "SouthEastGravity";
        case StaticGravity:
            return "StaticGravity";
        default:
            return "NorthWestGravity";
    }
}

@implementation x_window

#undef TRACE
#define TRACE() DB("TRACE: id: 0x%lx frame_id: 0x%lx", _id, _frame_id)

#define DISABLE_EVENTS(wid, mask)				\
do {							\
x_grab_server (False);					\
XSelectInput (x_dpy, wid, mask);			\
} while (0)

#define ENABLE_EVENTS(wid, mask)				\
do {							\
XSelectInput (x_dpy, wid, mask);			\
x_ungrab_server ();					\
} while (0)

#define BEFORE_LOCAL_MAP \
DISABLE_EVENTS (_id, X_CLIENT_WINDOW_EVENTS & ~StructureNotifyMask)
#define AFTER_LOCAL_MAP \
ENABLE_EVENTS (_id, X_CLIENT_WINDOW_EVENTS)

- (Window) toplevel_id
{
    return _reparented ? _frame_id : _id;
}

- (void) grab_events
{
    int i, code;

    for (i = 1; i <= 3; i++)
    {
        XGrabButton (x_dpy, i, AnyModifier, _id, False,
                     X_CLIENT_BUTTON_GRAB_EVENTS, GrabModeSync,
                     GrabModeSync, None, None);
    }

    code = XKeysymToKeycode (x_dpy, XK_grave);
    if (code != 0 && x_meta_mod != 0)
    {
        // We can't use AnyModifier because of a bug replaying (eg, alt-` doesn't send dead_grave)
        XGrabKey (x_dpy, code, ShiftMask | x_meta_mod, _id,
                  False, GrabModeSync, GrabModeSync);
        XGrabKey (x_dpy, code, x_meta_mod, _id,
                  False, GrabModeSync, GrabModeSync);
    }
}

- (void) ungrab_events
{
    int i, code;

    for (i = 1; i <= 3; i++)
    {
        XUngrabButton (x_dpy, i, AnyModifier, _id);
    }

    code = XKeysymToKeycode (x_dpy, XK_grave);
    if (code != 0)
    {
        XUngrabKey (x_dpy, code, AnyModifier, _id);
    }
}

- (void) reparent_in
{
    if (_reparented)
        return;

    TRACE ();

    if (_frame_id == 0)
    {
        XSetWindowAttributes attr;
        unsigned long attr_mask = 0;

        attr.override_redirect = True;
        attr.colormap = _xattr.colormap;
        attr.border_pixel = 0;
        attr.bit_gravity = StaticGravity;

        attr_mask |= (CWOverrideRedirect | CWColormap
                      | CWBorderPixel | CWBitGravity);

        _frame_id = XCreateWindow (x_dpy, _screen->_root,
                                   _current_frame.x, _current_frame.y,
                                   _current_frame.width, _current_frame.height,
                                   0, _xattr.depth,
                                   InputOutput, _xattr.visual,
                                   attr_mask, &attr);

        XSelectInput (x_dpy, _frame_id, X_FRAME_WINDOW_EVENTS);
    }

    [self update_shape];

    BEFORE_LOCAL_MAP; // _frame_border_width
    XReparentWindow (x_dpy, _id, _frame_id, 0, _frame_title_height);
    XLowerWindow (x_dpy, _id);
    AFTER_LOCAL_MAP;

    XAddToSaveSet (x_dpy, _id);

    _reparented = YES;

    [self map_unmap_client];

    [self raise];
    [self grab_events];
}

- (void) reparent_out {
    X11Rect ir;
    if (!_reparented)
        return;

    TRACE ();

    x_input_end_drag (self);

    /* The window leaves its frame. The next update_frame reads every hint again. */
    _frame_hints_stale = NO;

    /* The frame goes away, so the unhide and uncollapse below must not restack it. The next frame gets its place
     * from the raise in reparent_in.
     */
    _layer_restack_pending = NO;

    if(_minimized) {
        [self do_uncollapse_and_tell_dock:YES with_animation:NO];
    }

    if(_collapsed_with_parent) {
        [self uncollapse_with_parent];
    }

    if(_shaded) {
        [self do_unshade:CurrentTime];
    }

    if(_hidden) {
        [self do_unhide];
    }

    [self ungrab_events];

    ir = [self frame_inner_rect:_current_frame];
    BEFORE_LOCAL_MAP;
    XReparentWindow(x_dpy, _id, _screen->_root, ir.x, ir.y);
    AFTER_LOCAL_MAP;

    XSetWindowBorderWidth(x_dpy, _id, _xattr.border_width);
    XRemoveFromSaveSet(x_dpy, _id);

    [self map_unmap_client];

    if(_frame_id != 0) {
        XDestroyWindow (x_dpy, _frame_id);
        _frame_id = 0;
        _tracking_id = 0;
        for (int i = 0; i < RESIZE_ZONE_COUNT; i++) {
            _resize_zone_id[i] = 0;
            _resize_zone_rect[i] = X11EmptyRect;
        }
        _resize_zone_clipped = 0;
        _osx_id = XP_NULL_NATIVE_WINDOW_ID;
    }

    /* Mark us as not transient of a parent */
    if(_transient_for) {
        _transient_for->_transients = x_list_remove(_transient_for->_transients, self);
        _transient_for = NULL;
    }

    /* Update our children to not be transient for us */
    if(_transients) {
        x_list *descendants = NULL, *node;

        /* We're about to stop being their parent, so nothing would restore
         * anything we left collapsed on our behalf. This walks the whole
         * subtree, not just our direct children.
         */
        if (!_rebuilding_frame) {
            descendants = [self transient_descendants];
            for (node = descendants; node != NULL; node = node->next)
                [(x_window *) node->data retain];
        }

        for(node = _transients; node; node = node->next) {
            x_window *child = node->data;
            child->_transient_for = NULL;
        }

        x_list_free(_transients);
        _transients = NULL;

        for (node = descendants; node != NULL; node = node->next) {
            x_window *child = node->data;
            if (!child->_removed && !child->_deleted) {
                [child reevaluate_layer];
                [child uncollapse_with_parent];
                [child apply_stale_frame_hints];
            }
            [child release];
        }

        x_list_free (descendants);
    }

    /* Cancel any pending sync wait before clearing frame-change state. */
    [self release_sync_wait];

    _reparented = NO;
    _decorated = NO;
    _pending_frame_change = NO;
    _queued_frame_change = NO;
}

- (void) send_configure {
    XEvent e;
    X11Rect ir;

    if(_reparented)
        ir = [self frame_inner_rect:_current_frame];

    TRACE ();

    e.type = ConfigureNotify;
    e.xconfigure.display = x_dpy;
    e.xconfigure.event = _id;
    e.xconfigure.window = _id;
    e.xconfigure.x = _reparented ? ir.x : _xattr.x;
    e.xconfigure.y = _reparented ? ir.y : _xattr.y;
    e.xconfigure.width = _xattr.width;
    e.xconfigure.height = _xattr.height;
    e.xconfigure.border_width = _xattr.border_width;
    e.xconfigure.above = _reparented ? _frame_id : _screen->_root;
    e.xconfigure.override_redirect = False;

    XSendEvent(x_dpy, _id, False, StructureNotifyMask, &e);
}

/* The server cuts the menu bar out of each head. Keep the top strip of a window on a head, so that the user can always
 * reach the title bar, including a client-drawn title bar.
 */
- (size_t) position_strip_height:(X11Rect)r
{
    return qwm_position_strip_height (_frame_title_height, _movable && !_fullscreen,
                                      frame_titlebar_height (XP_FRAME_CLASS_DECOR_LARGE), r.height);
}

/* The origin of the X screen moved by DELTA. Move the frame the other way, so that the window stays in place. */
- (void) shift_for_origin_change:(X11Point)delta
{
    X11Rect r;

    _unzoomed_frame.x -= delta.x;
    _unzoomed_frame.y -= delta.y;

    if (!_reparented || _frame_id == None)
        return;

    r = [self intended_frame];
    if (_shaded)
        r.height = _frame_height;

    r.x -= delta.x;
    r.y -= delta.y;
    [self resize_frame:r];
}

- (void) validate_position {
    X11Rect cur, r;

    TRACE();

    /* A frame change that is in flight has not reached _current_frame yet. */
    cur = [self intended_frame];
    r = [_screen validate_window_position:cur titlebar_height:[self position_strip_height:cur]];

    if(r.x != cur.x || r.y != cur.y) {
        XMoveWindow(x_dpy, _frame_id, r.x, r.y);
    }
}

- (void) place_window {
    x_list *group, *order;
    X11Rect r;

    TRACE();

    r = _current_frame;

    group = [self window_group];
    order = x_list_remove ([_screen stacking_order:group], self);
    x_list_free (group);

    if (_size_hints.flags & (USPosition | PPosition)) {
        /* Do nothing except check position is valid. */
        DB("USPosition | PPosition");
    } else if (_transient_for_id == _screen->_root) {
        X11Point p;

        DB("Transient for root");

        /* Convention is this is an unparented dialog. Center on head
         * of topmost window in group.
         */

        if (order == NULL)
            p = X11PointMake (0 - _screen->_x, 0 - _screen->_y);
        else
            p = X11RectOrigin(((x_window *) order->data)->_current_frame);

        p = [_screen center_on_head:p];

        r.x = p.x - _current_frame.width / 2.0;
        r.y = p.y - (_frame_height >> 1);
    } else if (_transient_for != NULL) {
        /* Dialog style placement. Try to center ourselves on top
         of the parent window. */

        DB("Transient for someone (not root).  Dialog placement");

        r.x =   _transient_for->_current_frame.x
        + (_transient_for->_current_frame.width / 2.0)
        - (_current_frame.width / 2.0);
        r.y = _transient_for->_current_frame.y +
        _transient_for->_frame_title_height;
    } else {
        DB("Document style placement.");

        /* Document style placement. Find the topmost document window
         * in the group, then place ourselves down and to the right of it.
         */
        if (order == NULL)
        {
            /* No group members. Place ourselves below the menubar. */
            X11Rect zoom_rect = [_screen zoomed_rect];
            r.x = zoom_rect.x;
            r.y = zoom_rect.y;

            /* But cascade from other windows here. */
            while ([_screen find_window_at:X11RectOrigin(r) slop:8] != nil)
            {
                r.x += WINDOW_PLACE_DELTA_X;
                r.y += WINDOW_PLACE_DELTA_Y;
            }

            DB("Check for room for r:(%d,%d %dx%d) zoom_rect:(%d,%d %dx%d)",
               r.x, r.y, r.width, r.height,
               zoom_rect.x, zoom_rect.y, zoom_rect.width, zoom_rect.height);

            /* No room */
            if(r.x + r.width > zoom_rect.width ||
               r.y + r.height > zoom_rect.height)
            {
                r.x = zoom_rect.x;
                r.y = zoom_rect.y;

                DB("Nope.  Now at the origin: r:(%d,%d %dx%d) zoom_rect:(%d,%d %dx%d)",
                   r.x, r.y, r.width, r.height,
                   zoom_rect.x, zoom_rect.y, zoom_rect.width, zoom_rect.height);

                /* Shrink if there still isn't room */
                if(r.x + r.width > zoom_rect.x +  zoom_rect.width)
                    r.width = zoom_rect.x + zoom_rect.width - r.x;
                if(r.y + r.height > zoom_rect.y + zoom_rect.height)
                    r.height = zoom_rect.y + zoom_rect.height - r.y;

            }
        }
        else
        {
            x_window *w = order->data;

            r.x = w->_current_frame.x + WINDOW_PLACE_DELTA_X;
            r.y = w->_current_frame.y + WINDOW_PLACE_DELTA_Y;

            /* Shrink if there isn't room */
            if(r.x + (int32_t) r.width > _screen->_width)
                r.width = _screen->_width - r.x;
            if(r.y + (int32_t) r.height > _screen->_height)
                r.height = _screen->_height - r.y;
        }
    }

    x_list_free (order);

    DB("r:(%d,%d %dx%d)", r.x, r.y, r.width, r.height);

    r = [self validate_frame_rect:r from_user:NO constrain:NO];
    [self resize_frame:r];
}

-(xp_frame_class) get_xp_frame_class {
    if(_fullscreen || _shaped_empty)
        return _frame_behavior | XP_FRAME_CLASS_DECOR_NONE;
    return _frame_behavior | _frame_decor;
}

- (int) win_gravity {
    return (_size_hints.flags & PWinGravity) ? _size_hints.win_gravity : NorthWestGravity;
}

/* Given the x/y/w/h from a ConfigureRequest, what is our frame's
 * rect considering the current gravity?
 */
- (X11Rect)construct_frame_from_winrect:(X11Rect) winrect {
    return [self construct_frame_from_winrect:winrect gravity:[self win_gravity]];
}

- (X11Rect) construct_frame_from_winrect:(X11Rect)winrect gravity:(int)gravity {
    int x = winrect.x;
    int y = winrect.y;
    int x_pad_r = 0; // _frame_border_width
    int x_pad_l = 0; // _frame_border_width
    int y_pad_t = _frame_title_height;
    int y_pad_b = 0; // _frame_border_width

    switch(gravity) {
        case NorthWestGravity:
            break;
        case NorthGravity:
            x -= (x_pad_l + x_pad_r) >> 1;
            break;
        case NorthEastGravity:
            x -= x_pad_l + x_pad_r;
            break;
        case WestGravity:
            y -= (y_pad_t + y_pad_b) >> 1;
            break;
        case CenterGravity:
            x -= (x_pad_l + x_pad_r) >> 1;
            y -= (y_pad_t + y_pad_b) >> 1;
            break;
        case EastGravity:
            x -= x_pad_l + x_pad_r;
            y -= (y_pad_t + y_pad_b) >> 1;
            break;
        case SouthWestGravity:
            y -= (y_pad_t + y_pad_b);
            break;
        case SouthGravity:
            x -= (x_pad_l + x_pad_r) >> 1;
            y -= (y_pad_t + y_pad_b);
            break;
        case SouthEastGravity:
            x -= x_pad_l + x_pad_r;
            y -= (y_pad_t + y_pad_b);
            break;
        case StaticGravity:
            x -= x_pad_l;
            y -= y_pad_t;
            break;
        default:
            break;
    }

    DB("Window %lx gravity: %s %d,%d %dx%d -> %d,%d %dx%d",
       (unsigned long)_id, gravity_type(gravity),
       (int)winrect.x, (int)winrect.y, (int)winrect.width, (int)winrect.height,
       x, y, (int)winrect.width + x_pad_l + x_pad_r, (int)winrect.height + y_pad_t + y_pad_b);

    return X11RectMake(x, y, (int)winrect.width + x_pad_l + x_pad_r, (int)winrect.height + y_pad_t + y_pad_b);
}

- (x_window *) init_with_id:(Window)xwindow_id screen:screen initializing:(BOOL)flag {
    qwm_map_focus decision;
    BOOL iconic;

    self = [super init];
    if (self == nil)
        return nil;

    _id = xwindow_id;
    _screen = screen;

    _drawn_frame_decor = 0;
    _current_frame = X11EmptyRect;

    _transient_for = NULL;
    _transient_for_id = _screen->_root;
    _transients = NULL;

    _fullscreen = NO;

    DB ("initializing: %s", flag ? "YES" : "NO");

    XSelectInput(x_dpy, _id, X_CLIENT_WINDOW_EVENTS);
    XShapeSelectInput(x_dpy, _id, ShapeNotifyMask);

    /* Get the initial attr of the child window */
    XGetWindowAttributes(x_dpy, _id, &_xattr);

    /* Get unmutable hints from attributes on the window */
    [self update_shaped];

    /* Set the window name */
    [self update_wm_name];
    [self update_wm_icon_name];

    /* Window grouping hints */
    [self update_parent];
    [self update_wm_hints];
    [self read_initial_state];
    /* Run the initial visible-name decision once initial name and attention properties are loaded,
     * clearing any stale value left by a previous window manager.
     */
    [self update_visible_names];
    /* An adopted window is read later, outside the server grab. Otherwise read
     * now, so that the first frame draw has the icon. */
    if (flag)
        [self schedule_icon_update:0];
    else
        [self update_icon];
    [self update_group];

    /* Get our colormap */
    [self update_colormaps];

    /* Update wm_protocols */
    [self update_wm_protocols];
    [self update_sync_counter];

    /* Select the user-time window before any read of the user time, so a change between the two is not lost. */
    [self update_user_time_window];

    /* An adopted window existed before this quartz-wm, and its process can differ from the one that created it. */
    if (!flag)
    {
        _client_pid = qwm_client_pid (_id);
        _client_pid_start = qwm_process_start (_client_pid);
    }

    /* Setup our look */
    _frame_attr = 0;
    /* Force an initial _NET_WM_STATE write to clear any stale value left by a previous WM. */
    _net_wm_state_n_atoms = -1;
    _net_frame_extents_top = -1;
    [self update_frame];
    XSetWindowBorderWidth (x_dpy, _id, 0);

    /* Figure out our frame dimensions from XGetWindowAttributes if it wasn't
     * set from other hints (fullscreen, maximized, etc)
     */
    if(X11RectEqualToRect(_current_frame, X11EmptyRect))
    	_current_frame = [self construct_frame_from_winrect:X11RectMake(_xattr.x, _xattr.y, _xattr.width, _xattr.height)];
    _frame_height = _current_frame.height;

    [self reparent_in];

    if(flag)
        [self validate_position];
    else
        [self place_window];

    XMapWindow(x_dpy, _id);
    if(_reparented)
        XMapWindow(x_dpy, _frame_id);

    if(_level != AppleWMWindowLevelNormal)
        XAppleWMSetWindowLevel(x_dpy, _reparented ? _frame_id : _id, _level);

    [self set_wm_state:NormalState];
    [self send_configure];

    /* The rules apply to a window that the client maps now. An adopted window existed before this quartz-wm. */
    decision = flag ? QWM_MAP_FOCUS : [self map_focus_decision];
    iconic = _wm_hints != NULL && (_wm_hints->flags & StateHint) && _wm_hints->initial_state == IconicState;

    if (iconic)
        [self do_collapse];
    else if (decision == QWM_MAP_FOCUS)
        [self focus:CurrentTime];

    if(_in_window_menu) {
        _shortcut_index = x_allocate_window_shortcut ();
        x_add_window_to_menu (self);
    }

    if (focus_on_new_window && decision == QWM_MAP_FOCUS)
        XAppleWMSetFrontProcess (x_dpy);

    /* The client asked to be seen, but the user acts somewhere else. This comes after the window joins the Window
     * menu, so the mark reaches its menu item.
     */
    if (!iconic && decision == QWM_MAP_REFUSE)
        [self set_demands_attention:YES];

    /* We need to do update_parent again here, since we now have the CGWindow */
    [self update_parent];

    return self;
}

- (void) do_resize:(X11Rect)r
{
    BOOL resized;

    /* _pending_frame_change should be false when this is called */
    assert (!_pending_frame_change);

    resized = !(_current_frame.width == r.width && _current_frame.height == r.height);

    DB("id: 0x%lx frame_id: 0x%lx resized: %d r:(%d,%d %dx%d) current_frame:(%d,%d %dx%d)",
       _id, _frame_id, resized, r.x, r.y, r.width, r.height,
       _current_frame.x, _current_frame.y, _current_frame.width, _current_frame.height);

    /* The window is not yet mapped, so just adjust _current_frame */
    if(!_reparented) {
        _current_frame = r;
        [self update_net_wm_state_property];
        return;
    }

    if (resized)
        [_screen disable_update];

    XMoveResizeWindow (x_dpy, _frame_id,
                       (int) r.x, (int) r.y,
                       (int) r.width, (int) r.height);
    _pending_frame = r;
    _pending_frame_change = YES;

    if (resized)
    {
        X11Rect or = X11RectMake(0, 0, r.width, r.height);

        [self update_shape:or];
        [self decorate_rect:or];

        [_screen reenable_update];

        /* we'll physically resize the client window when we receive
         the ConfigureNotify for the frame being resized, which
         will cause a real ConfigureNotify event to be sent. */
        _needs_configure_notify = NO;
    }

    [self update_net_wm_state_property];
}

- (void) resize_frame:(X11Rect)r force:(BOOL)flag {
    X11Rect fr;

    DB("id: 0x%lx frame_id: 0x%lx rect:(%d,%d %dx%d) force:%d", _id, _frame_id,
       r.x, r.y, r.width, r.height, flag);

    fr = r;

    if(_shaded) {
        fr.height = _frame_title_height;
        _frame_height = r.height;
    }

    if(!_pending_frame_change) {
        if(!flag && X11RectEqualToRect(_current_frame, fr))
            return;

        [self do_resize:fr];
        return;
    }

    if(!_queued_frame_change && !_sync.pending) {
        if(!flag && _pending_frame.width == r.width && _pending_frame.height == r.height) {
            if(_pending_frame.x == r.x && _pending_frame.y == r.y)
                return;

            /* Moves can be pipelined. */
            XMoveWindow(x_dpy, _frame_id, (int) r.x, (int) r.y);
            _pending_frame.x = r.x;
            _pending_frame.y = r.y;
            _needs_configure_notify = NO;
            [self update_net_wm_state_property];
            return;
        }
    }

    _queued_frame = r;
    _queued_frame_change = YES;
    [self update_net_wm_state_property];
}

- (void) resize_frame:(X11Rect)r
{
    [self resize_frame:r force:NO];
}

- (void) report_frame_size:(X11Rect)r
{
    BOOL moved = NO, resized = NO;

    TRACE ();

    if(_current_frame.x != r.x ||
       _current_frame.y != r.y) {

        _xattr.x = [self client_rect:r].x;
        _xattr.y = [self client_rect:r].y;

        moved = YES;
    }

    if(_current_frame.width  != r.width ||
       _current_frame.height != r.height) {
        if(!_shaded)
            _frame_height = r.height;

        _xattr.width = r.width; // (_frame_border_width << 1);
        _xattr.height = _frame_height - _frame_title_height;

        /* EWMH 6.2: send the sync request immediately before resizing the client. */
        [self send_sync_request];

        DISABLE_EVENTS(_id, 0);
        XResizeWindow(x_dpy, _id, _xattr.width, _xattr.height);
        ENABLE_EVENTS(_id, X_CLIENT_WINDOW_EVENTS);

        resized = YES;
    }

    _current_frame = r;
    [self update_net_wm_state_property];

    if(moved && !resized)
        [self send_configure];

    /* Keep the frame change in flight until the client replies, queuing later changes. */
    if (_sync.pending)
    {
        assert (_pending_frame_change);
        return;
    }

    if (_pending_frame_change)
        [self finish_frame_change];
    else if (_pending_decorate)
        [self decorate];
}

/* Complete an in-flight frame change (from ConfigureNotify or a sync reply). */
- (void) finish_frame_change
{
    _pending_frame_change = NO;

    if (_queued_frame_change) {
        X11Rect fr;

        fr = _queued_frame;

        if (_shaded) {
            fr.height = _frame_title_height;
            _frame_height = _queued_frame.height;
        }

        _queued_frame_change = NO;
        if (!X11RectEqualToRect(_current_frame, fr))
            [self do_resize:fr];
    }

    if (!_pending_frame_change && _pending_decorate)
        [self decorate];
}

- (void) resize_client:(X11Rect)r {
    X11Rect fr;

    TRACE ();

    if (!_reparented) {
        r = [self validate_frame_rect:r];

        _xattr.x = r.x;
        _xattr.y = r.y;
        _xattr.width = r.width;
        _xattr.height = r.height;

        XMoveResizeWindow(x_dpy, _id, _xattr.x, _xattr.y,
                          _xattr.width, _xattr.height);
        return;
    }

    /* Called from ConfigureRequest handler. */
    _needs_configure_notify = YES;

    fr = [self construct_frame_from_winrect:r];
    fr = [self validate_frame_rect:fr];

    if(_frame_id) {
        [self resize_frame:fr];
    } else {
        _frame_height = fr.height;
    }

    if (_needs_configure_notify) {
        [self send_configure];
        _needs_configure_notify = NO;
    }
}

/* _NET_MOVERESIZE_WINDOW flags: the gravity, and the values that the message sets */
#define NET_MOVERESIZE_GRAVITY_MASK 0xff
#define NET_MOVERESIZE_X            (1 << 8)
#define NET_MOVERESIZE_Y            (1 << 9)
#define NET_MOVERESIZE_WIDTH        (1 << 10)
#define NET_MOVERESIZE_HEIGHT       (1 << 11)

/* EWMH _NET_MOVERESIZE_WINDOW: a ConfigureRequest from a pager, with its own gravity. The flags select the values to
 * change. The others keep their current value for that gravity.
 */
- (void) do_net_moveresize:(long)flags x:(long)x y:(long)y width:(long)width height:(long)height {
    int gravity = flags & NET_MOVERESIZE_GRAVITY_MASK;
    X11Rect r;

    TRACE ();

    if (_minimized)
        return;
    if (gravity == 0)
        gravity = [self win_gravity];

    r = _reparented ? [self client_rect:_current_frame gravity:gravity]
                    : X11RectMake(_xattr.x, _xattr.y, _xattr.width, _xattr.height);
    if (flags & NET_MOVERESIZE_X)
        r.x = x;
    if (flags & NET_MOVERESIZE_Y)
        r.y = y;
    if (flags & NET_MOVERESIZE_WIDTH)
        r.width = width;
    if (flags & NET_MOVERESIZE_HEIGHT)
        r.height = height;

    if (!_reparented) {
        [self resize_client:r];
        return;
    }

    _needs_configure_notify = YES;
    r = [self validate_frame_rect:[self construct_frame_from_winrect:r gravity:gravity]];
    if (_frame_id)
        [self resize_frame:r];
    else
        _frame_height = r.height;

    if (_needs_configure_notify) {
        [self send_configure];
        _needs_configure_notify = NO;
    }
}

- (X11Rect) frame_outer_rect {
    return X11RectMake (0, 0, _current_frame.width, _current_frame.height);
}

- (X11Rect) frame_inner_rect:(X11Rect)or {
    int height = _shaded ? 0 : or.height - _frame_title_height;

    // _frame_border_width
    return X11RectMake(or.x,
                       or.y + _frame_title_height,
                       or.width, height);
}

/* Calculate the client rect that would be required to generate this outer
 * frame given the current gravity.
 */
- (X11Rect) client_rect:(X11Rect)or {
    return [self client_rect:or gravity:[self win_gravity]];
}

- (X11Rect) client_rect:(X11Rect)or gravity:(int)gravity {
    int x = or.x;
    int y = or.y;
    int x_pad_r = 0; // _frame_border_width
    int x_pad_l = 0; // _frame_border_width
    int y_pad_t = _frame_title_height;
    int y_pad_b = 0; // _frame_border_width
    int w, h;

    switch(gravity) {
        case NorthWestGravity:
            break;
        case NorthGravity:
            x += (x_pad_l + x_pad_r) >> 1;
            break;
        case NorthEastGravity:
            x += x_pad_l + x_pad_r;
            break;
        case WestGravity:
            y += (y_pad_t + y_pad_b) >> 1;
            break;
        case CenterGravity:
            x += (x_pad_l + x_pad_r) >> 1;
            y += (y_pad_t + y_pad_b) >> 1;
            break;
        case EastGravity:
            x += x_pad_l + x_pad_r;
            y += (y_pad_t + y_pad_b) >> 1;
            break;
        case SouthWestGravity:
            y += (y_pad_t + y_pad_b);
            break;
        case SouthGravity:
            x += (x_pad_l + x_pad_r) >> 1;
            y += (y_pad_t + y_pad_b);
            break;
        case SouthEastGravity:
            x += x_pad_l + x_pad_r;
            y += (y_pad_t + y_pad_b);
            break;
        case StaticGravity:
            x += x_pad_l;
            y += y_pad_t;
            break;
        default:
            break;
    }

    /* w and h are the easy ones */
    w = or.width - x_pad_r - x_pad_l;
    h = or.height - y_pad_t - y_pad_b;

    return X11RectMake(x, y, w, h);
}

static const struct {
    unsigned edges;
    unsigned int cursor_shape;
    int gravity;
} resize_zone_info[RESIZE_ZONE_COUNT] = {
    [RESIZE_ZONE_TOP]          = { RESIZE_EDGE_TOP, XC_top_side, NorthWestGravity },
    [RESIZE_ZONE_BOTTOM]       = { RESIZE_EDGE_BOTTOM, XC_bottom_side, SouthWestGravity },
    [RESIZE_ZONE_LEFT]         = { RESIZE_EDGE_LEFT, XC_left_side, NorthWestGravity },
    [RESIZE_ZONE_RIGHT]        = { RESIZE_EDGE_RIGHT, XC_right_side, NorthEastGravity },
    [RESIZE_ZONE_TOP_LEFT]     = { RESIZE_EDGE_TOP | RESIZE_EDGE_LEFT, XC_top_left_corner, NorthWestGravity },
    [RESIZE_ZONE_TOP_RIGHT]    = { RESIZE_EDGE_TOP | RESIZE_EDGE_RIGHT, XC_top_right_corner, NorthEastGravity },
    [RESIZE_ZONE_BOTTOM_LEFT]  = { RESIZE_EDGE_BOTTOM | RESIZE_EDGE_LEFT, XC_bottom_left_corner, SouthWestGravity },
    [RESIZE_ZONE_BOTTOM_RIGHT] = { RESIZE_EDGE_BOTTOM | RESIZE_EDGE_RIGHT, XC_bottom_right_corner, SouthEastGravity },
};

static XID resize_zone_cursor[RESIZE_ZONE_COUNT];

static XID
zone_cursor (int i)
{
    if (resize_zone_cursor[i] == 0)
        resize_zone_cursor[i] = XCreateFontCursor (x_dpy, resize_zone_info[i].cursor_shape);
    return resize_zone_cursor[i];
}

static void decode_size_hints (XSizeHints *hints, int base[2], int min[2], int max[2], int inc[2]);

/* Return the rect of zone Z in the frame OR. Without corner zones, the edge zones run the full length of the edge. */
static X11Rect
resize_zone_geometry (int z, X11Rect or, BOOL corners)
{
    const int e = RESIZE_EDGE_WIDTH, t = RESIZE_TOP_HEIGHT, c = RESIZE_CORNER_SIZE;
    const int w = or.width, h = or.height;
    const int inset = corners ? c : 0;
    X11Rect r;

    switch (z)
    {
        case RESIZE_ZONE_TOP:          r = X11RectMake (inset, 0, w - 2 * inset, t);     break;
        case RESIZE_ZONE_BOTTOM:       r = X11RectMake (inset, h - e, w - 2 * inset, e); break;
        case RESIZE_ZONE_LEFT:         r = X11RectMake (0, inset, e, h - 2 * inset);     break;
        case RESIZE_ZONE_RIGHT:        r = X11RectMake (w - e, inset, e, h - 2 * inset); break;
        case RESIZE_ZONE_TOP_LEFT:     r = X11RectMake (0, 0, c, c);             break;
        case RESIZE_ZONE_TOP_RIGHT:    r = X11RectMake (w - c, 0, c, c);         break;
        case RESIZE_ZONE_BOTTOM_LEFT:  r = X11RectMake (0, h - c, c, c);         break;
        default:                       r = X11RectMake (w - c, h - c, c, c);     break;
    }

    /* X rejects a window with no area. */
    r.width = MAX (r.width, 1);
    r.height = MAX (r.height, 1);

    return r;
}

/* Return the input region of zone Z in its own coordinates. A corner is an L of two strips, so that it takes no clicks
 * from the client inside the corner. An edge has no shape of its own; the window size bounds it.
 */
static Region
resize_zone_region (int z)
{
    const short e = RESIZE_EDGE_WIDTH, t = RESIZE_TOP_HEIGHT, c = RESIZE_CORNER_SIZE;
    XRectangle r[2];
    Region region = XCreateRegion ();

    switch (z)
    {
        case RESIZE_ZONE_TOP_LEFT:
            r[0] = (XRectangle) { 0, 0, c, t };
            r[1] = (XRectangle) { 0, 0, e, c };
            break;
        case RESIZE_ZONE_TOP_RIGHT:
            r[0] = (XRectangle) { 0, 0, c, t };
            r[1] = (XRectangle) { c - e, 0, e, c };
            break;
        case RESIZE_ZONE_BOTTOM_LEFT:
            r[0] = (XRectangle) { 0, c - e, c, e };
            r[1] = (XRectangle) { 0, 0, e, c };
            break;
        case RESIZE_ZONE_BOTTOM_RIGHT:
            r[0] = (XRectangle) { 0, c - e, c, e };
            r[1] = (XRectangle) { c - e, 0, e, c };
            break;
        default:
            r[0] = r[1] = (XRectangle) { 0, 0, RESIZE_MAX_SIZE, RESIZE_MAX_SIZE };
            break;
    }

    XUnionRectWithRegion (&r[0], region, region);
    XUnionRectWithRegion (&r[1], region, region);

    return region;
}

/* Return the edges that the size hints and the Motif functions hint let the user drag. An axis whose min and max
 * size are equal has no edge. The frame decorations do not count: a client that draws its own title bar can ask for a
 * resize with _NET_WM_MOVERESIZE.
 */
- (unsigned) allowed_resize_edges
{
    unsigned edges = RESIZE_EDGE_LEFT | RESIZE_EDGE_RIGHT | RESIZE_EDGE_TOP | RESIZE_EDGE_BOTTOM;
    int base[2], min[2], max[2], inc[2];

    if (!_resizable || !_user_resizable)
        return 0;

    /* A max of 0 means "not set". */
    decode_size_hints (&_size_hints, base, min, max, inc);
    if (max[0] > 0 && min[0] >= max[0])
        edges &= ~(RESIZE_EDGE_LEFT | RESIZE_EDGE_RIGHT);
    if (max[1] > 0 && min[1] >= max[1])
        edges &= ~(RESIZE_EDGE_TOP | RESIZE_EDGE_BOTTOM);

    return edges;
}

/* Return the edges that get a resize zone. Shaded or undecorated frames have no zones. */
- (unsigned) resizable_edges
{
    if (_shaded || ([self get_xp_frame_class] & XP_FRAME_CLASS_DECOR_MASK) == XP_FRAME_CLASS_DECOR_NONE)
        return 0;

    return [self allowed_resize_edges];
}

/* Return YES when a client can start a move or resize of this window with _NET_WM_MOVERESIZE. */
- (BOOL) accepts_client_drag
{
    return _reparented && _frame_id != 0 && !_removed && !_deleted && !_minimized && !_animating
           && !_collapsed_with_parent && !_hidden && !_unmapped && !_fullscreen;
}

/* Return YES when a client can move this window with _NET_WM_MOVERESIZE. */
- (BOOL) client_can_move
{
    return [self accepts_client_drag] && _movable;
}

/* Return the part of EDGES that a client can resize with _NET_WM_MOVERESIZE. */
- (unsigned) client_resize_edges:(unsigned)edges
{
    if (![self accepts_client_drag] || _shaded)
        return 0;

    return edges & [self allowed_resize_edges];
}

/* Return the resize zone cursor for EDGES, or None when no zone resizes EDGES. */
- (XID) resize_cursor_for_edges:(unsigned)edges
{
    for (int i = 0; i < RESIZE_ZONE_COUNT; i++)
    {
        if (resize_zone_info[i].edges == edges)
            return zone_cursor (i);
    }

    return None;
}

/* Set the input shape of zone I at R, in frame coordinates. Cut out the title-bar buttons, so that a click on a
 * button reaches it.
 */
- (void) shape_resize_zone:(int)i rect:(X11Rect)r created:(BOOL)created
{
    Region buttons = frame_button_region ([self get_xp_frame_class]);
    BOOL corner = i >= RESIZE_ZONE_TOP_LEFT;
    BOOL clipped = XRectInRegion (buttons, r.x, r.y, r.width, r.height) != RectangleOut;
    BOOL was_clipped = (_resize_zone_clipped & (1u << i)) != 0;

    if (!clipped && !was_clipped && !(corner && created))
        return;

    if (clipped || corner)
    {
        Region shape = resize_zone_region (i);

        if (clipped)
        {
            Region cut = XCreateRegion ();

            XUnionRegion (buttons, cut, cut);
            XOffsetRegion (cut, -r.x, -r.y);
            XSubtractRegion (shape, cut, shape);
            XDestroyRegion (cut);
        }

        XShapeCombineRegion (x_dpy, _resize_zone_id[i], ShapeBounding, 0, 0, shape, ShapeSet);
        XDestroyRegion (shape);
    }
    else
    {
        XShapeCombineMask (x_dpy, _resize_zone_id[i], ShapeBounding, 0, 0, None, ShapeSet);
    }

    if (clipped)
        _resize_zone_clipped |= 1u << i;
    else
        _resize_zone_clipped &= ~(1u << i);
}

- (unsigned) resize_edges_for_window:(Window)xwindow_id
{
    if (xwindow_id == None || _deleted)
        return 0;

    for (int i = 0; i < RESIZE_ZONE_COUNT; i++)
    {
        if (_resize_zone_id[i] != 0 && _resize_zone_id[i] == xwindow_id)
            return resize_zone_info[i].edges;
    }

    return 0;
}

- (void) update_inner_windows:(BOOL)reposition outer:(X11Rect)or inner:(X11Rect)ir
{
    unsigned edges;
    BOOL corners, had_corners, relayout, corners_changed = NO;

    if (_frame_title_height > 0 && _tracking_id == 0)
    {
        XSetWindowAttributes attr;

        /* Initialize pointer tracking window for prelighting */
        _tracking_rect = frame_tracking_rect(or, ir, [self get_xp_frame_class]);
        attr.override_redirect = True;
        _tracking_id = XCreateWindow (x_dpy, _frame_id,
                                      _tracking_rect.x,
                                      _tracking_rect.y,
                                      _tracking_rect.width,
                                      _tracking_rect.height,
                                      0, 0, InputOnly, _xattr.visual,
                                      CWOverrideRedirect, &attr);
        XMapRaised (x_dpy, _tracking_id);
        XSelectInput (x_dpy, _tracking_id, X_TRACKING_WINDOW_EVENTS);
    }

    edges = [self resizable_edges];
    /* A corner needs one edge on each axis. */
    corners = (edges & (RESIZE_EDGE_LEFT | RESIZE_EDGE_RIGHT)) && (edges & (RESIZE_EDGE_TOP | RESIZE_EDGE_BOTTOM));
    had_corners = _resize_zone_id[RESIZE_ZONE_TOP_LEFT] != 0;
    /* The edge zones change length when the corner zones come or go. */
    relayout = reposition || corners != had_corners;

    for (int i = 0; i < RESIZE_ZONE_COUNT; i++)
    {
        BOOL want = (edges & resize_zone_info[i].edges) == resize_zone_info[i].edges;
        X11Rect r;

        if (!want)
        {
            if (_resize_zone_id[i] != 0)
            {
                Window zone_id = _resize_zone_id[i];

                XDestroyWindow (x_dpy, zone_id);
                _resize_zone_id[i] = 0;
                _resize_zone_rect[i] = X11EmptyRect;
                _resize_zone_clipped &= ~(1u << i);
                corners_changed |= i >= RESIZE_ZONE_TOP_LEFT;
                x_input_window_destroyed (self, zone_id);
            }
            continue;
        }

        r = resize_zone_geometry (i, or, corners);

        if (_resize_zone_id[i] == 0)
        {
            XSetWindowAttributes attr;

            /* The frame redirects the map of its children. */
            attr.override_redirect = True;
            attr.win_gravity = resize_zone_info[i].gravity;
            attr.cursor = zone_cursor (i);
            _resize_zone_id[i] = XCreateWindow (x_dpy, _frame_id, r.x, r.y, r.width, r.height,
                                                0, 0, InputOnly, CopyFromParent,
                                                CWOverrideRedirect | CWWinGravity | CWCursor, &attr);
            _resize_zone_rect[i] = r;
            [self shape_resize_zone:i rect:r created:YES];
            XSelectInput (x_dpy, _resize_zone_id[i], X_RESIZE_ZONE_EVENTS);
            /* Above the client and the tracking window. */
            XMapRaised (x_dpy, _resize_zone_id[i]);
            corners_changed |= i >= RESIZE_ZONE_TOP_LEFT;
        }
        else if (relayout && !X11RectEqualToRect (r, _resize_zone_rect[i]))
        {
            XMoveResizeWindow (x_dpy, _resize_zone_id[i], r.x, r.y, r.width, r.height);
            _resize_zone_rect[i] = r;
            [self shape_resize_zone:i rect:r created:NO];
        }
    }

    /* The frame shape of a shaped client holds the corner zones. update_shape rebuilds it after it calls us. */
    if (corners_changed && _shaped && !reposition)
        [self update_shape:or];
}

- (void) update_shaped
{
    int xws, yws, xbs, ybs;
    unsigned int wws, hws, wbs, hbs;
    int bounding, clip;

    XShapeQueryExtents (x_dpy, _id, &bounding, &xws, &yws,
                        &wws, &hws, &clip, &xbs, &ybs, &wbs, &hbs);

    _shaped = bounding ? YES : NO;
    _shaped_empty = (bounding && (wws <= 0 || hws <= 0));
}

- (void) update_shape:(X11Rect)or
{
    X11Rect ir;

    TRACE ();

    ir = [self frame_inner_rect:or];

    [self update_inner_windows:YES outer:or inner:ir];

    if (_shaped)
    {
        XRectangle title;

        title.x = 0;
        title.y = 0;
        title.width = or.width;
        title.height = _frame_title_height;

        XShapeCombineRectangles (x_dpy, _frame_id, ShapeBounding,
                                 0, 0, &title, 1, ShapeSet, Unsorted);

        XShapeCombineShape (x_dpy, _frame_id, ShapeBounding,
                            ir.x, ir.y, _id,
                            ShapeBounding, ShapeUnion);

        /* The frame shape clips its children. Keep the corner zones in it, so that a shaped client can still be
         * resized from its corners.
         */
        for (int i = RESIZE_ZONE_TOP_LEFT; i < RESIZE_ZONE_COUNT; i++)
        {
            if (_resize_zone_id[i] != 0)
            {
                XShapeCombineShape (x_dpy, _frame_id, ShapeBounding,
                                    _resize_zone_rect[i].x, _resize_zone_rect[i].y, _resize_zone_id[i],
                                    ShapeBounding, ShapeUnion);
            }
        }

        _set_shape = YES;
    }
    else if (_set_shape)
    {
        XShapeCombineMask (x_dpy, _frame_id, ShapeBounding,
                           0, 0, None, ShapeSet);

        _set_shape = NO;
    }
}

- (void) update_shape
{
    TRACE();
    [self update_shape:[self frame_outer_rect]];
}

- (xp_native_window_id) get_osx_id
{
    if (_osx_id == XP_NULL_NATIVE_WINDOW_ID) {
        Window xwindow_id = [self toplevel_id];
        long data;

        if (x_get_property (xwindow_id, atoms.native_window_id, &data, 1, 1))
            _osx_id = (xp_native_window_id) data;

        DB("Window 0x%lx with frame 0x%lx has a new _osx_id: %u", _id, _frame_id, _osx_id);
    }

    return _osx_id;
}

- (void) set_wm_state:(int)state
{
    long data[2];

    data[0] = state;
    data[1] = 0;			/* icon window */

    XChangeProperty (x_dpy, _id, atoms.wm_state, atoms.wm_state,
                     32, PropModeReplace, (unsigned char *) data, 2);
}

/* Don't allow us to close the window if there are modal windows
 * <rdar://problem/5880438> Close widget should be disabled if window has modal children
 */
- (BOOL) has_modal_descendents {
    if(_transients) {
        x_list *node;
        for(node = _transients; node; node = node->next) {
            x_window *child = node->data;
            if(child->_modal) {
                return YES;
            }
        }
    }

    return NO;
}

- (void) decorate_rect:(X11Rect)or
{
    X11Rect ir;
    unsigned frame_attr = _frame_attr;

    if (!_reparented || _hidden)
    {
        _pending_decorate = YES;
        return;
    }

    TRACE ();

    ir = [self frame_inner_rect:or];

    [self update_inner_windows:NO outer:or inner:ir];

    if ((frame_attr & XP_FRAME_ATTR_CLOSE_BOX) && [self has_modal_descendents]) {
        frame_attr &= ~XP_FRAME_ATTR_CLOSE_BOX;
    }

    /* The hit test and the mouse code rewrite _frame_attr, so the bit is added only here. */
    if (_attention_published != QWM_ATTENTION_NONE)
        frame_attr |= XP_FRAME_ATTR_URGENT;

    /* Save the *decoration* of our last draw */
    _drawn_frame_decor = [self get_xp_frame_class] & XP_FRAME_CLASS_DECOR_MASK;

    draw_frame (_screen->_id, _frame_id, or, ir, [self get_xp_frame_class],
                frame_attr, (CFStringRef) [self title], _shortcut_index,
                _icon_width, _icon_height, _icon_argb);

    _decorated = YES;
    _pending_decorate = NO;
}

- (void) decorate
{
    if (_pending_frame_change)
    {
        _pending_decorate = YES;
        return;
    }

    [self decorate_rect:[self frame_outer_rect]];
}

- (void) expose
{
    [self decorate];
}

/* The mark goes in front, because draw_frame and a narrow title bar cut the end of a long title. */
static NSString *
not_responding_title (NSString *title)
{
    NSString *s = [@"(Not Responding) " stringByAppendingString:title];

    return [s stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceCharacterSet]];
}

static NSString *
attention_title (NSString *title)
{
    NSString *s = [@"(Needs Attention) " stringByAppendingString:title];

    return [s stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceCharacterSet]];
}

/* One mark at a time. A hung window cannot answer the user, so "(Not Responding)" is the more useful mark. */
- (NSString *) marked_title:(NSString *)title
{
    if (_ping.not_responding)
        return not_responding_title (title);
    if (_attention_published != QWM_ATTENTION_NONE)
        return attention_title (title);
    return title;
}

- (NSString *) title
{
    NSString *resizing, *base;

    resizing = _resizing_title ? [self resizing_title] : nil;

    if (_title != nil && resizing != nil)
        base = [NSString stringWithFormat:@"%@ - %@", _title, resizing];
    else if (_title != nil)
        base = _title;
    else if (resizing != nil)
        base = resizing;
    else
        base = @"";

    return [self marked_title:base];
}

/* The status marks belong to the title bar and to _NET_WM_VISIBLE_NAME. The Window menu shows the name of the client. */
- (NSString *) menu_title
{
    return _title;
}

/* Include status marks (which pagers should show), but omit the live resize suffix and shortcut prefix. */
- (NSString *) visible_title
{
    return [self marked_title:_title != nil ? _title : @""];
}

/* Set or delete ATOM so it holds SHOWN when it differs from CLIENT; *PUBLISHED caches the last written value. */
static void
publish_visible_name (Window xwindow_id, Atom atom, BOOL known, NSString **published, NSString *client,
                      NSString *shown)
{
    const char *want = qwm_visible_name ([client UTF8String], [shown UTF8String]);

    switch (qwm_visible_name_op (known, [*published UTF8String], want))
    {
    case QWM_NAME_SET:
        x_set_utf8_property (xwindow_id, atom, want);
        [*published release];
        *published = [[NSString alloc] initWithUTF8String:want];
        DB ("w:%lx %s set", xwindow_id, str_for_atom (atom));
        break;

    case QWM_NAME_DELETE:
        x_set_utf8_property (xwindow_id, atom, NULL);
        [*published release];
        *published = nil;
        DB ("w:%lx %s delete", xwindow_id, str_for_atom (atom));
        break;

    case QWM_NAME_KEEP:
        break;
    }
}

- (void) update_visible_names
{
    /* A late event can arrive for a window already removed by the error handler. */
    if (_removed || _deleted)
        return;

    publish_visible_name (_id, atoms.net_wm_visible_name, _visible_names_known, &_visible_name, _title,
                          [self visible_title]);

    /* Publish the Dock tile label for pagers; with the default preference this is the title,
     * so a differing client icon name requires _NET_WM_VISIBLE_ICON_NAME.
     */
    publish_visible_name (_id, atoms.net_wm_visible_icon_name, _visible_names_known, &_visible_icon_name,
                          [self client_icon_name], [self dock_title]);
    _visible_names_known = YES;
}

- (void) clear_visible_names
{
    if (_visible_name != nil)
    {
        XDeleteProperty (x_dpy, _id, atoms.net_wm_visible_name);
        [_visible_name release];
        _visible_name = nil;
    }
    if (_visible_icon_name != nil)
    {
        XDeleteProperty (x_dpy, _id, atoms.net_wm_visible_icon_name);
        [_visible_icon_name release];
        _visible_icon_name = nil;
    }
    _visible_names_known = NO;
}

/* Redraw the frame and update the Window menu after a title or status mark change. */
- (void) title_changed
{
    [self decorate];
    x_update_window_in_menu (self);
    if (_visible_names_known)
        [self update_visible_names];
}

- (void) update_wm_name
{
    NSString *new_;

    /* A late event can arrive for a window already removed by the error handler. */
    if (_removed || _deleted)
    {
        DB ("w:%lx name event for removed window", _id);
        return;
    }

    new_ = x_get_window_name (_id, atoms.net_wm_name, atoms.wm_name);

    /* A BadWindow during the read removes the window reentrantly and returns nil. */
    if (_removed)
    {
        DB ("w:%lx name event for removed window", _id);
        return;
    }

    if (new_ == _title || (new_ != nil && [new_ isEqualToString:_title]))
        return;

    [_title release];
    _title = [new_ retain];

    [self title_changed];
}

- (void) update_wm_icon_name
{
    NSString *new_;

    /* A late event can arrive for a window already removed by the error handler. */
    if (_removed || _deleted)
    {
        DB ("w:%lx name event for removed window", _id);
        return;
    }

    new_ = x_get_window_name (_id, atoms.net_wm_icon_name, atoms.wm_icon_name);

    /* A BadWindow during the read removes the window reentrantly and returns nil. */
    if (_removed)
    {
        DB ("w:%lx name event for removed window", _id);
        return;
    }

    if (new_ == _icon_name || (new_ != nil && [new_ isEqualToString:_icon_name]))
        return;

    [_icon_name release];
    _icon_name = [new_ retain];

    if (_visible_names_known)
        [self update_visible_names];
}

/* Fall back to the title when a client sets an empty icon name. */
- (NSString *) client_icon_name
{
    return [_icon_name length] > 0 ? _icon_name : _title;
}

/* Match macOS by labeling minimized windows with their title by default (many clients never update
 * WM_ICON_NAME); wm_dock_icon_name opts into the ICCCM icon name.
 */
- (NSString *) dock_title
{
    NSString *base = dock_icon_name ? [self client_icon_name] : _title;

    return [self marked_title:base != nil ? base : @""];
}

- (void) update_wm_protocols
{
    Atom *protocols;
    int n, i;
    BOOL did_ping = _ping.supported;

    _does_wm_take_focus = NO;
    _does_wm_delete_window = NO;
    _ping.supported = NO;
    _sync.supported = NO;

    if (XGetWMProtocols (x_dpy, _id, &protocols, &n) != 0)
    {
        for (i = 0; i < n; i++)
        {
            if (protocols[i] == atoms.wm_take_focus)
                _does_wm_take_focus = YES;
            else if (protocols[i] == atoms.wm_delete_window)
                _does_wm_delete_window = YES;
            else if (protocols[i] == atoms.net_wm_ping)
                _ping.supported = YES;
            else if (protocols[i] == atoms.net_wm_sync_request)
                _sync.supported = YES;
        }
        XFree (protocols);
    }

    /* A client that drops the protocol never answers the pending ping. */
    if (did_ping && !_ping.supported && _ping.pending)
        [self ping_answered];

    /* Release any pending sync wait if the client drops the protocol. */
    if (!_sync.supported && [self release_sync_wait] && !_removed)
        [self finish_frame_change];
}

- (void) update_wm_hints
{
    int urgent;

    if (_wm_hints != NULL)
        XFree (_wm_hints);

    _wm_hints = XGetWMHints (x_dpy, _id);

    /* ICCCM gives the UrgencyHint bit to the client, so quartz-wm only reads it. */
    urgent = _wm_hints != NULL && (_wm_hints->flags & XUrgencyHint) != 0;
    qwm_attention_set_urgent (&_attention, urgent, [self has_attention_now]);
    [self attention_changed:NO];
}

/* WM_HINTS icon pixmap and mask ids, or None when the hint is not set. */
- (void) get_wm_hints_icon_pixmap:(Pixmap *)pixmap mask:(Pixmap *)mask
{
    *pixmap = None;
    *mask = None;

    if (_wm_hints == NULL)
        return;
    if (_wm_hints->flags & IconPixmapHint)
        *pixmap = _wm_hints->icon_pixmap;
    if (*pixmap != None && (_wm_hints->flags & IconMaskHint))
        *mask = _wm_hints->icon_mask;
}

- (uint32_t *) read_wm_hints_icon_width:(unsigned int *)w height:(unsigned int *)h
{
    struct qwm_icon_visual visuals[2];

    [self get_wm_hints_icon_pixmap:&_icon_pixmap_id mask:&_icon_mask_id];
    if (_icon_pixmap_id == None)
        return NULL;

    /* A pixmap of the root depth also works on a window with another visual. */
    visuals[0] = (struct qwm_icon_visual){ _xattr.visual, _xattr.depth, _xattr.colormap };
    visuals[1] = (struct qwm_icon_visual){ _screen->_visual, _screen->_depth, _screen->_colormap };

    return x_get_wm_hints_icon (_icon_pixmap_id, _icon_mask_id, visuals, 2,
                                QWM_TITLE_ICON_PIXELS, w, h);
}

- (void) set_icon:(uint32_t *)argb width:(unsigned int)w height:(unsigned int)h
{
    /* A BadWindow from the read can remove the window. */
    if (_removed) {
        free (argb);
        return;
    }
    if (argb == NULL && _icon_argb == NULL)
        return;
    if (argb != NULL && _icon_argb != NULL && w == _icon_width && h == _icon_height
        && memcmp (argb, _icon_argb, (size_t)w * h * sizeof (*argb)) == 0) {
        free (argb);
        return;
    }

    free (_icon_argb);
    _icon_argb = argb;
    _icon_width = w;
    _icon_height = h;

    [self decorate];
}

/* Icon reads are deferred to the run loop. That keeps them out of a server
 * grab, and a client that rewrites its icon in a loop costs at most one read
 * per QWM_ICON_UPDATE_DELAY.
 */
#define QWM_ICON_UPDATE_DELAY 0.1

- (void) schedule_icon_work:(NSTimeInterval)delay
{
    if (_icon_update_pending)
        return;

    _icon_update_pending = YES;
    [self performSelector:@selector(run_icon_update) withObject:nil afterDelay:delay];
}

- (void) schedule_icon_update:(NSTimeInterval)delay
{
    /* No read when nothing can show the icon. */
    if (!frame_icon_supported)
        return;

    _icon_net_dirty = YES;
    [self schedule_icon_work:delay];
}

- (void) schedule_wm_hints_icon_update
{
    if (!frame_icon_supported)
        return;

    _icon_hints_dirty = YES;
    [self schedule_icon_work:QWM_ICON_UPDATE_DELAY];
}

- (void) run_icon_update
{
    _icon_update_pending = NO;
    if (_removed)
        return;

    if (_icon_net_dirty) {
        _icon_net_dirty = NO;
        _icon_hints_dirty = NO;
        [self update_icon];
    } else if (_icon_hints_dirty) {
        _icon_hints_dirty = NO;
        [self update_wm_hints_icon];
    }

    /* Flush the draw, and handle events that the reads queued, as the socket source does not see them. */
    x_input_run ();
}

/* Prefer _NET_WM_ICON. Use the WM_HINTS icon pixmap only when it is absent or invalid. */
- (void) update_icon
{
    unsigned int w = 0, h = 0;
    uint32_t *argb;

    if (!frame_icon_supported)
        return;

    argb = x_get_net_wm_icon (_id, QWM_TITLE_ICON_PIXELS, &w, &h);
    _icon_from_net_wm = argb != NULL;
    if (argb == NULL && !_removed)
        argb = [self read_wm_hints_icon_width:&w height:&h];

    [self set_icon:argb width:w height:h];
}

/* ICCCM gives no signal when a client draws into the same pixmap, so re-read
 * only when the ids change. Otherwise each WM_HINTS change, such as an urgency
 * toggle, would read the whole pixmap again. A failed read is also not retried.
 */
- (void) update_wm_hints_icon
{
    Pixmap pixmap, mask;
    unsigned int w = 0, h = 0;
    uint32_t *argb;

    if (_icon_from_net_wm)
        return;

    [self get_wm_hints_icon_pixmap:&pixmap mask:&mask];
    if (pixmap == _icon_pixmap_id && mask == _icon_mask_id)
        return;

    argb = [self read_wm_hints_icon_width:&w height:&h];
    [self set_icon:argb width:w height:h];
}

- (void) update_size_hints
{
    XGetWMNormalHints (x_dpy, _id, &_size_hints, &_size_hints_supplied);

    if ((_size_hints.flags & (PMinSize | PMaxSize)) == (PMinSize | PMaxSize) &&
        _size_hints.min_width >= _size_hints.max_width &&
        _size_hints.min_height >= _size_hints.max_height) {
        _resizable = NO;
    }
}

static const struct qwm_window_type *
window_type_table (int *n)
{
    static struct qwm_window_type table[14];

    if (table[0].atom == 0)
    {
        int i = 0;

        table[i++] = (struct qwm_window_type) { atoms.net_wm_window_type_combo, QWM_WINDOW_KIND_POPUP };
        table[i++] = (struct qwm_window_type) { atoms.net_wm_window_type_dnd, QWM_WINDOW_KIND_POPUP };
        table[i++] = (struct qwm_window_type) { atoms.net_wm_window_type_dropdown_menu, QWM_WINDOW_KIND_POPUP };
        table[i++] = (struct qwm_window_type) { atoms.net_wm_window_type_notification, QWM_WINDOW_KIND_POPUP };
        table[i++] = (struct qwm_window_type) { atoms.net_wm_window_type_popup_menu, QWM_WINDOW_KIND_POPUP };
        table[i++] = (struct qwm_window_type) { atoms.net_wm_window_type_tooltip, QWM_WINDOW_KIND_POPUP };
        table[i++] = (struct qwm_window_type) { atoms.net_wm_window_type_desktop, QWM_WINDOW_KIND_DESKTOP };
        table[i++] = (struct qwm_window_type) { atoms.net_wm_window_type_dialog, QWM_WINDOW_KIND_DIALOG };
        table[i++] = (struct qwm_window_type) { atoms.net_wm_window_type_dock, QWM_WINDOW_KIND_DOCK };
        table[i++] = (struct qwm_window_type) { atoms.net_wm_window_type_normal, QWM_WINDOW_KIND_NORMAL };
        table[i++] = (struct qwm_window_type) { atoms.net_wm_window_type_splash, QWM_WINDOW_KIND_SPLASH };
        table[i++] = (struct qwm_window_type) { atoms.net_wm_window_type_menu, QWM_WINDOW_KIND_TORN_OFF };
        table[i++] = (struct qwm_window_type) { atoms.net_wm_window_type_toolbar, QWM_WINDOW_KIND_TORN_OFF };
        table[i++] = (struct qwm_window_type) { atoms.net_wm_window_type_utility, QWM_WINDOW_KIND_UTILITY };
    }

    *n = (int) (sizeof (table) / sizeof (table[0]));
    return table;
}

- (void) update_net_wm_type_hints
{
    const struct qwm_window_type *table;
    long _atoms[32];
    int n, n_table;
    qwm_window_kind kind;

    n = x_get_property (_id, atoms.net_wm_window_type, _atoms, 32, 0);
    table = window_type_table (&n_table);
    kind = qwm_window_kind_for_types (_atoms, n, table, n_table, _transient_for != NULL);

    switch (kind) {
        case QWM_WINDOW_KIND_POPUP:
            /* _NET_WM_WINDOW_TYPE_COMBO should be used on the windows that are
             * popped up by combo boxes. An example is a window that appears
             * below a text field with a list of suggested completions. This
             * property is typically used on override-redirect windows.
             */

            /* _NET_WM_WINDOW_TYPE_DND indicates that the window is being
             * dragged. Clients should set this hint when the window in
             * question contains a representation of an object being dragged
             * from one place to another. An example would be a window
             * containing an icon that is being dragged from one file manager
             * window to another. This property is typically used on
             * override-redirect windows.
             */

            /* _NET_WM_WINDOW_TYPE_DROPDOWN_MENU indicates that the window in
             * question is a dropdown menu, ie., the kind of menu that
             * typically appears when the user clicks on a menubar, as opposed
             * to a popup menu which typically appears when the user
             * right-clicks on an object. This property is typically used on
             * override-redirect windows.
             */

            /* _NET_WM_WINDOW_TYPE_NOTIFICATION indicates a notification. An
             * example of a notification would be a bubble appearing with
             * informative text such as "Your laptop is running out of power"
             * etc. This property is typically used on override-redirect
             * windows.
             */

            /* _NET_WM_WINDOW_TYPE_POPUP_MENU indicates that the window in
             * question is a popup menu, ie., the kind of menu that typically
             * appears when the user right clicks on an object, as opposed to a
             * dropdown menu which typically appears when the user clicks on a
             * menubar. This property is typically used on override-redirect
             * windows.
             */

            /* _NET_WM_WINDOW_TYPE_TOOLTIP indicates that the window in
             * question is a tooltip, ie., a short piece of explanatory text
             * that typically appear after the mouse cursor hovers over an
             * object for a while. This property is typically used on
             * override-redirect windows.
             */

            /* We should not be here because this type should be used for
             * override-redirect windows.  Just draw withour decoration.
             */

            _always_click_through = YES;
            _frame_behavior = XP_FRAME_CLASS_BEHAVIOR_TRANSIENT;
            _in_window_menu = NO;
            _skip_pager = YES;
            _level = AppleWMWindowLevelTornOff;
            _movable = NO;
            _resizable = NO;
            _shadable = NO;

            break;
        case QWM_WINDOW_KIND_DESKTOP:
            /* _NET_WM_WINDOW_TYPE_DESKTOP indicates a desktop feature. This
             * can include a single window containing desktop icons with the
             * same dimensions as the screen, allowing the desktop environment
             * to have full control of the desktop, without the need for
             * proxying root window clicks.
             */

            _always_click_through = YES;
            _frame_behavior = XP_FRAME_CLASS_BEHAVIOR_TRANSIENT;
            _in_window_menu = NO;
            _skip_pager = YES;
            _level = AppleWMWindowLevelDesktop;
            _movable = NO;
            _resizable = NO;
            _shadable = NO;

            break;
        case QWM_WINDOW_KIND_DIALOG:
            /* _NET_WM_WINDOW_TYPE_DIALOG indicates that this is a dialog
             * window. If _NET_WM_WINDOW_TYPE is not set, then windows with
             * WM_TRANSIENT_FOR set MUST be taken as this type.
             */

            _in_window_menu = NO;
            _skip_pager = YES;

            break;
        case QWM_WINDOW_KIND_DOCK:
            /* _NET_WM_WINDOW_TYPE_DOCK indicates a dock or panel feature.
             * Typically a Window Manager would keep such windows on top of
             * all other windows.
             */

            /* Old versions of KDE had issues, so we used to leave dock windows
             * at the normal level, but that should not be the case any more.
             * <rdar://problem/3205836> tooltips from KDE kicker show behind the kicker
             */
            _always_click_through = YES;
            _frame_behavior = XP_FRAME_CLASS_BEHAVIOR_TRANSIENT;
            _in_window_menu = NO;
            _skip_pager = YES;
            _level = AppleWMWindowLevelDock;
            _movable = NO;
            _resizable = NO;
            _shadable = NO;

            break;
        case QWM_WINDOW_KIND_NORMAL:
            /* _NET_WM_WINDOW_TYPE_NORMAL indicates that this is a normal,
             * top-level window. Windows with neither _NET_WM_WINDOW_TYPE nor
             * WM_TRANSIENT_FOR set MUST be taken as this type.
             */

            /* We do this by default, so nothing to do here. */

            break;
        case QWM_WINDOW_KIND_SPLASH:
            /* _NET_WM_WINDOW_TYPE_SPLASH indicates that the window is a splash
             * screen displayed as an application is starting up.
             */

            _always_click_through = YES;
            _frame_behavior = XP_FRAME_CLASS_BEHAVIOR_TRANSIENT;
            _in_window_menu = NO;
            _skip_pager = YES;
            _level = AppleWMWindowLevelFloating;
            _movable = NO;
            _resizable = NO;
            _shadable = NO;

            break;
        case QWM_WINDOW_KIND_TORN_OFF:
            /* _NET_WM_WINDOW_TYPE_TOOLBAR and _NET_WM_WINDOW_TYPE_MENU
             * indicate toolbar and pinnable menu windows, respectively
             * (i.e. toolbars and menus "torn off" from the main application).
             * Windows of this type may set the WM_TRANSIENT_FOR hint
             * indicating the main application window. Note that the
             * _NET_WM_WINDOW_TYPE_MENU should be set on torn-off managed
             * windows, where _NET_WM_WINDOW_TYPE_DROPDOWN_MENU and
             * _NET_WM_WINDOW_TYPE_POPUP_MENU are typically used on
             * override-redirect windows.
             */

            _always_click_through = YES;
            _frame_behavior = XP_FRAME_CLASS_BEHAVIOR_TRANSIENT;
            _in_window_menu = NO;
            _skip_pager = YES;
            _level = AppleWMWindowLevelTornOff;
            _resizable = NO;
            _shadable = NO;

            break;
        case QWM_WINDOW_KIND_UTILITY:
            /* _NET_WM_WINDOW_TYPE_UTILITY indicates a small persistent utility
             * window, such as a palette or toolbox. It is distinct from type
             * TOOLBAR because it does not correspond to a toolbar torn off from
             * the main application. It's distinct from type DIALOG because it
             * isn't a transient dialog, the user will probably keep it open
             * while they're working. Windows of this type may set the
             * WM_TRANSIENT_FOR hint indicating the main application window.
             */

            _frame_behavior = XP_FRAME_CLASS_BEHAVIOR_TRANSIENT;
            _level = AppleWMWindowLevelFloating;
            _in_window_menu = NO;
            _skip_pager = YES;
            _always_click_through = YES;
            _resizable = NO;
            _shadable = NO;

            break;
    }

    _frame_decor = frame_class_for_decor (qwm_frame_decor (kind, _motif_hides_title));
    if (!qwm_allows_zoom (kind, _motif_hides_zoom))
        _frame_attr &= ~XP_FRAME_ATTR_ZOOM;
}

- (void) update_net_wm_state_hints {
    long _atoms[32];
    int i, n;
    BOOL shaded = NO;
    BOOL maximized_horz = NO;
    BOOL maximized_vert = NO;
    BOOL fullscreen = NO;

    n = x_get_property (_id, atoms.net_wm_state, _atoms, 32, 0);

    for (i = 0; i < n; i++)  {
        if ((Atom)_atoms[i] == atoms.net_wm_state_modal)
            _modal = YES;
        else if ((Atom)_atoms[i] == atoms.net_wm_state_shaded)
            shaded = YES;
        else if ((Atom)_atoms[i] == atoms.net_wm_state_skip_taskbar)
            _in_window_menu = NO;
        else if ((Atom)_atoms[i] == atoms.net_wm_state_skip_pager)
            _skip_pager = YES;
        else if ((Atom)_atoms[i] == atoms.net_wm_state_fullscreen)
            fullscreen = YES;
        else if ((Atom)_atoms[i] == atoms.net_wm_state_maximized_horz)
            maximized_horz = YES;
        else if ((Atom)_atoms[i] == atoms.net_wm_state_maximized_vert)
            maximized_vert = YES;
        else if ((Atom)_atoms[i] == atoms.net_wm_state_sticky)
            _frame_behavior = XP_FRAME_CLASS_BEHAVIOR_STATIONARY;
    }

    if(_frame_attr & XP_FRAME_ATTR_ZOOM) {
        if(fullscreen)
            [self do_fullscreen:YES]; // Can set !_shadable
        else
        {
            if (maximized_horz)
                [self maximize_axis:YES mode:1];
            if (maximized_vert)
                [self maximize_axis:NO mode:1];
        }
    }

    if (_shaded && !shaded)
        [self do_unshade:CurrentTime];
    else if (!_shaded && shaded && _shadable && window_shading)
        [self do_shade:CurrentTime];
}

- (void) update_net_wm_state_property
{
    long _atoms[32];
    int n_atoms = 0;

    TRACE();

    if(_modal)
        _atoms[n_atoms++] = atoms.net_wm_state_modal;
    if(_minimized || _collapsed_with_parent)
        _atoms[n_atoms++] = atoms.net_wm_state_hidden;
    if(_shaded)
        _atoms[n_atoms++] = atoms.net_wm_state_shaded;
    if(_skip_pager)
        _atoms[n_atoms++] = atoms.net_wm_state_skip_pager;
    if(!_in_window_menu)
        _atoms[n_atoms++] = atoms.net_wm_state_skip_taskbar;
    if(_fullscreen)
        _atoms[n_atoms++] = atoms.net_wm_state_fullscreen;
    if([self is_maximized_horz])
        _atoms[n_atoms++] = atoms.net_wm_state_maximized_horz;
    if([self is_maximized_vert])
        _atoms[n_atoms++] = atoms.net_wm_state_maximized_vert;
    if(_frame_behavior == XP_FRAME_CLASS_BEHAVIOR_STATIONARY)
        _atoms[n_atoms++] = atoms.net_wm_state_sticky;
    if(_layer.above)
        _atoms[n_atoms++] = atoms.net_wm_state_above;
    if(_layer.below)
        _atoms[n_atoms++] = atoms.net_wm_state_below;
    if(_attention.demands)
        _atoms[n_atoms++] = atoms.net_wm_state_demands_attention;
    /* EWMH ties _NET_WM_STATE_FOCUSED to active frame appearance, which requires XQuartz to be active. */
    if(_frame_attr & XP_FRAME_ATTR_ACTIVE)
        _atoms[n_atoms++] = atoms.net_wm_state_focused;

    if (n_atoms == _net_wm_state_n_atoms &&
        !memcmp(_atoms, _net_wm_state_atoms, n_atoms * sizeof(_atoms[0])))
        return;
    memcpy(_net_wm_state_atoms, _atoms, n_atoms * sizeof(_atoms[0]));
    _net_wm_state_n_atoms = n_atoms;

    XChangeProperty (x_dpy, _id, atoms.net_wm_state,
                     atoms.atom, 32, PropModeReplace, (unsigned char *) _atoms,
                     n_atoms);
}

/* Return nonzero when the property ATOM of XWINDOW_ID holds VALUE among its first 32 items. */
static int
property_head_holds (Window xwindow_id, Atom atom, long value)
{
    long data[32];
    int i, n;

    n = x_get_property_head (xwindow_id, atom, data, 32, 0);
    for (i = 0; i < n; i++)
    {
        if (data[i] == value)
            return 1;
    }

    return 0;
}

/* EWMH keeps a transient above the window it belongs to. The cap bounds the walk on a long chain and ends a cycle. */
- (BOOL) ancestor_above
{
    x_window *w;
    int steps;

    for (w = _transient_for, steps = 0; w != nil && steps < 32; w = w->_transient_for, steps++)
    {
        if (w->_layer.above)
            return YES;
    }
    return NO;
}

- (BOOL) ancestor_blocks_below
{
    x_window *w;
    int steps;

    for (w = _transient_for, steps = 0; w != nil && steps < 32; w = w->_transient_for, steps++)
    {
        if ([w layer_rank] >= 0)
            return YES;
    }
    return NO;
}

/* Apply the layer state. update_frame and a layer change both use it, so both give the same level. */
- (void) compute_layer
{
    _level = qwm_layer_level (_type_level, _layer, [self ancestor_above]);
    _in_below_layer = qwm_layer_in_below (_type_level, _layer, [self ancestor_blocks_below]);
}

- (int) layer_rank
{
    return qwm_layer_rank (_level, _in_below_layer);
}

/* Give each transient descendant the layer of its ancestors. Return YES when the rank of one changed. */
- (BOOL) recompute_descendants
{
    x_list *descendants, *node;
    BOOL changed = NO;

    descendants = [self transient_descendants];
    for (node = descendants; node != NULL; node = node->next)
    {
        x_window *w = node->data;
        int old_level = w->_level, old_rank = [w layer_rank];

        if (w->_removed || w->_deleted)
            continue;

        [w compute_layer];
        if (w->_reparented && w->_frame_id != 0 && w->_level != old_level)
            XAppleWMSetWindowLevel (x_dpy, w->_frame_id, w->_level);
        if ([w layer_rank] != old_rank)
        {
            changed = YES;
            if (![w on_screen])
                w->_layer_restack_pending = YES;
        }
    }
    x_list_free (descendants);

    return changed;
}

/* Raise the window and its descendants on screen, without the parent: raise also moves the parent of a dialog. An
 * off-screen descendant keeps its place at the tail of the list until it comes back.
 */
- (void) raise_layer_group
{
    x_list *descendants, *on_screen = NULL, *order, *node;
    x_window **array;
    size_t n = 0;

    descendants = [self transient_descendants];
    for (node = descendants; node != NULL; node = node->next)
    {
        if ([(x_window *) node->data on_screen])
            on_screen = x_list_prepend (on_screen, node->data);
    }
    x_list_free (descendants);

    order = [_screen stacking_order:on_screen];
    x_list_free (on_screen);

    array = alloca (sizeof (x_window *) * (x_list_length (order) + 1));
    for (node = order; node != NULL; node = node->next)
        array[n++] = node->data;
    array[n++] = self;
    x_list_free (order);

    [_screen raise_windows:array count:n];
}

/* Send the new level and restack after a change that can move the layer. The caller saved the old values and called
 * compute_layer.
 */
- (void) layer_recompute:(int)old_level rank:(int)old_rank
{
    BOOL rank_changed, descendants_changed;

    /* remove_window:safe: removes a _removed window later, and its frame must not move. */
    if (_removed || _deleted)
        return;

    /* The manage path sets the level after the first map. */
    if (!_reparented || _frame_id == 0)
        return;

    if (_level != old_level)
        XAppleWMSetWindowLevel (x_dpy, _frame_id, _level);

    descendants_changed = [self recompute_descendants];
    rank_changed = [self layer_rank] != old_rank;
    if (!rank_changed && !descendants_changed)
        return;

    /* A window off screen takes its place when it comes back. */
    if (![self on_screen])
    {
        if (rank_changed)
            _layer_restack_pending = YES;
        if (descendants_changed)
            [_screen restack_layers];
        return;
    }

    /* At a higher level the server puts the frame in front of its peers, so a raise adds no jump. Any other change
     * only sorts, because a restack of the topmost X window brings it in front of all applications.
     */
    if (_level != old_level && qwm_layer_rank (_level, 0) > qwm_layer_rank (old_level, 0))
        [self raise_layer_group];
    else
        [_screen restack_layers];
}

/* Compute the layer again after a change that quartz-wm does not see in update_frame, such as a removed parent. */
- (void) reevaluate_layer
{
    int old_level = _level, old_rank = [self layer_rank];

    [self compute_layer];
    [self layer_recompute:old_level rank:old_rank];
}

- (void) layer_changed
{
    if (_removed || _deleted)
        return;

    DB ("window 0x%lx above %u below %u", _id, _layer.above, _layer.below);

    [self update_net_wm_state_property];
    [self reevaluate_layer];
}

- (void) change_layer:(int)mode below:(BOOL)below
{
    /* The type of the window already sets its layer. */
    if (!qwm_layer_allowed (_type_level))
    {
        DB ("window 0x%lx cannot change layer", _id);
        return;
    }

    if (qwm_layer_change (&_layer, below, mode))
        [self layer_changed];
}

/* quartz-wm gives X focus to a new window also while XQuartz is inactive, so X focus alone does not prove that the
 * user saw the window.
 */
- (BOOL) has_attention_now
{
    return _focused && x_get_is_active ();
}

- (qwm_attention_level) attention_level
{
    return qwm_attention_level_of (&_attention, urgency_critical);
}

- (qwm_attention_level) published_attention_level
{
    return _attention_published;
}

- (void) mark_adopted
{
    _adopted = 1;
}

/* Recompute _attention_published after a preference reload. Toggling urgency_critical only changes between
 * informational and critical, never to or from none, so decoration and menu title do not change.
 */
- (void) refresh_attention_level
{
    if (_removed || _deleted)
        return;
    _attention_published = [self attention_level];
}

/* Attention changes no frame geometry, so this never calls update_frame. */
- (void) attention_changed:(BOOL)demands_changed
{
    qwm_attention_level level;

    /* A late event can reach a window that the error handler already removes. */
    if (_removed || _deleted)
        return;

    if (demands_changed)
        [self update_net_wm_state_property];

    level = [self attention_level];
    if (level == _attention_published)
        return;
    if (_attention_published == QWM_ATTENTION_NONE)
        x_attention_asked ();
    _attention_published = level;

    DB("window 0x%lx attention level %d", _id, (int) level);
    [self title_changed];
    if (_adopted)
        x_update_user_attention ();
}

- (void) attention_seen
{
    [self attention_changed:qwm_attention_seen (&_attention)];
}

- (void) set_demands_attention:(BOOL)flag
{
    [self attention_changed:qwm_attention_change_demands (&_attention,
                                                          flag ? QWM_NET_WM_STATE_ADD : QWM_NET_WM_STATE_REMOVE,
                                                          [self has_attention_now])];
}

/* EWMH honors the state of a window that asks to be mapped. update_net_wm_state_hints runs at each frame rebuild
 * and then sees quartz-wm's own writes, so the state is read here, once. Read before the first update_frame, which
 * writes _NET_WM_STATE from the flags.
 */
- (void) read_initial_state
{
    long state[32];
    int i, n;
    BOOL demands = NO;

    n = x_get_property_head (_id, atoms.net_wm_state, state, 32, 0);
    for (i = 0; i < n; i++)
    {
        if ((Atom) state[i] == atoms.net_wm_state_above)
            qwm_layer_change (&_layer, 0, QWM_NET_WM_STATE_ADD);
        else if ((Atom) state[i] == atoms.net_wm_state_below)
            qwm_layer_change (&_layer, 1, QWM_NET_WM_STATE_ADD);
        else if ((Atom) state[i] == atoms.net_wm_state_demands_attention)
            demands = YES;
    }

    if (demands)
    {
        qwm_attention_change_demands (&_attention, QWM_NET_WM_STATE_ADD, 0);
        [self attention_changed:NO];
    }
}

/* EWMH asks the WM to remove the state when the window is withdrawn, so that a remap does not ask again.
 * remove_window:safe: publishes the attention level.
 */
- (void) clear_state_at_withdraw
{
    if (_removed || _deleted)
        return;
    if (!qwm_attention_change_demands (&_attention, QWM_NET_WM_STATE_REMOVE, 0) && !_layer.above && !_layer.below)
        return;
    _layer.above = 0;
    _layer.below = 0;
    [self update_net_wm_state_property];
}

/* Clear _NET_WM_STATE_FOCUSED when unmanaging a window, since FocusOut may arrive after removal or not at all.
 * Always call update_net_wm_state_property even if XP_FRAME_ATTR_ACTIVE is already clear, because set_is_active:
 * skips property updates once _removed is set.
 */
- (void) clear_focused_state
{
    _frame_attr &= ~XP_FRAME_ATTR_ACTIVE;
    [self update_net_wm_state_property];
}

/* quartz-wm adds only a title bar, so the frame has no left, right, or bottom extent. */
static void
set_net_frame_extents (Window xwindow_id, int top)
{
    long data[4] = { 0, 0, top, 0 };

    XChangeProperty (x_dpy, xwindow_id, atoms.net_frame_extents, XA_CARDINAL, 32, PropModeReplace,
                     (unsigned char *) data, 4);
}

/* Write _NET_FRAME_EXTENTS when the title bar height changed. With FORCE, write it even when unchanged, because a
 * client that sent _NET_REQUEST_FRAME_EXTENTS waits for the PropertyNotify.
 */
- (void) update_net_frame_extents:(BOOL)force
{
    if (!force && _net_frame_extents_top == _frame_title_height)
        return;

    _net_frame_extents_top = _frame_title_height;
    set_net_frame_extents (_id, _frame_title_height);
}

/* EWMH 4.5: estimate the extents of a window that is not mapped yet. Use the rules of update_frame, so that the
 * estimate matches the value at manage time.
 */
static int
estimate_title_height (Window xwindow_id)
{
    const struct qwm_window_type *table;
    long motif[4] = { 0, 0, 0, 0 };
    long types[32], transient_for;
    int n_types, n_table, transient = 0;
    int bounding = 0, clip = 0, xws = 0, yws = 0, xbs = 0, ybs = 0;
    unsigned int wws = 1, hws = 1, wbs = 1, hbs = 1;
    qwm_window_kind kind;
    qwm_decor decor;

    x_get_property_head (xwindow_id, atoms.motif_wm_hints, motif, 4, 1);
    n_types = x_get_property_head (xwindow_id, atoms.net_wm_window_type, types, 32, 0);

    /* update_parent counts a window as transient only for a managed parent. */
    if (x_get_property_head (xwindow_id, atoms.wm_transient_for, &transient_for, 1, 1) && transient_for != 0)
    {
        x_window *parent_w = x_get_window ((Window) transient_for);
        transient = parent_w != nil && parent_w->_id == (Window) transient_for &&
                    !parent_w->_removed && !parent_w->_deleted;
    }

    table = window_type_table (&n_table);
    kind = qwm_window_kind_for_types (types, n_types, table, n_table, transient);
    decor = qwm_frame_decor (kind, qwm_motif_hides_title (motif));

    if (decor != QWM_DECOR_NONE && qwm_allows_zoom (kind, qwm_motif_hides_zoom (motif)) &&
        property_head_holds (xwindow_id, atoms.net_wm_state, atoms.net_wm_state_fullscreen))
        decor = QWM_DECOR_NONE;

    if (decor != QWM_DECOR_NONE &&
        XShapeQueryExtents (x_dpy, xwindow_id, &bounding, &xws, &yws, &wws, &hws, &clip, &xbs, &ybs, &wbs, &hbs) &&
        bounding && (wws == 0 || hws == 0))
        decor = QWM_DECOR_NONE;

    return frame_titlebar_height (frame_class_for_decor (decor));
}

/* Answer _NET_REQUEST_FRAME_EXTENTS. Any client can send it, even an untrusted one that cannot change the properties of
 * other clients. Write only on an unmapped top-level window that can get a frame, and only the estimate.
 */
+ (void) request_frame_extents:(Window)xwindow_id
{
    XWindowAttributes attr;
    Window root, parent, *children = NULL;
    unsigned int n_children;
    x_window *w;

    w = x_get_window (xwindow_id);
    if (w != nil)
    {
        /* Ignore the frame and zone windows of quartz-wm. */
        if (w->_id == xwindow_id)
            [w update_net_frame_extents:YES];
        return;
    }

    if (!XGetWindowAttributes (x_dpy, xwindow_id, &attr) || attr.class == InputOnly ||
        attr.override_redirect || attr.map_state != IsUnmapped || xwindow_id == attr.root)
        return;

    if (!XQueryTree (x_dpy, xwindow_id, &root, &parent, &children, &n_children))
        return;
    if (children != NULL)
        XFree (children);
    if (parent != attr.root)
        return;

    set_net_frame_extents (xwindow_id, estimate_title_height (xwindow_id));
}

- (void) do_net_wm_state_change:(int)mode atom:(Atom)state
{
    /* _NET_WM_STATE_REMOVE        0    remove/unset property
     * _NET_WM_STATE_ADD           1    add/set property
     * _NET_WM_STATE_TOGGLE        2    toggle property
     */

    DB("Atom: %s Action: %s", str_for_atom(state), mode ? (mode == 1 ? "_NET_WM_STATE_ADD" : "_NET_WM_STATE_TOGGLE") : "_NET_WM_STATE_REMOVE");

    /* Return before update_frame: attention changes no frame geometry. */
    if (state == atoms.net_wm_state_demands_attention) {
        [self attention_changed:qwm_attention_change_demands (&_attention, mode, [self has_attention_now])];
        return;
    }

    /* Return before update_frame: a layer change needs no frame rebuild. */
    if (state == atoms.net_wm_state_above || state == atoms.net_wm_state_below) {
        [self change_layer:mode below:(state == atoms.net_wm_state_below)];
        return;
    }

    /* _NET_WM_STATE_FOCUSED is read-only for clients per EWMH. */
    if (state == atoms.net_wm_state_focused) {
        DB("window 0x%lx: a client cannot change _NET_WM_STATE_FOCUSED", _id);
        return;
    }

    if(state == atoms.net_wm_state_shaded) {
        if (mode == 0 || (mode == 2 && _shaded))
            [self do_unshade:CurrentTime];
        else
            [self do_shade:CurrentTime];
    } else if (state == atoms.net_wm_state_skip_taskbar) {
        BOOL skip = (mode == 1 || (mode == 2 && _in_window_menu));

        _in_window_menu = !skip;
        if (_in_window_menu)
            x_add_window_to_menu (self);
        else
            x_remove_window_from_menu (self);
    } else if (state == atoms.net_wm_state_skip_pager) {
        /* The type of the window and its modal state set this flag again at each frame build. */
        _skip_pager = (mode == 1 || (mode == 2 && !_skip_pager));
    } else if (state == atoms.net_wm_state_hidden) {
        /* EWMH leaves HIDDEN to the window manager, but a pager or a taskbar asks for it as for an iconify. The
         * collapse and the uncollapse write the state themselves.
         */
        if (mode == 1 || (mode == 2 && !_minimized))
            [self do_collapse];
        else if (_minimized)
            [self do_uncollapse];
        return;
    } else if(state == atoms.net_wm_state_maximized_horz ||
              state == atoms.net_wm_state_maximized_vert) {
        [self maximize_axis:state == atoms.net_wm_state_maximized_horz mode:mode];
    } else if(state == atoms.net_wm_state_sticky) {
        if(mode == 1 || (mode == 2 && _frame_behavior != XP_FRAME_CLASS_BEHAVIOR_STATIONARY))
            _frame_behavior = XP_FRAME_CLASS_BEHAVIOR_STATIONARY;
        else
            _frame_behavior = XP_FRAME_CLASS_BEHAVIOR_MANAGED;
        // We don't care about the TRANSIENT case because we'll update it in update_frame:
    } else if(state == atoms.net_wm_state_fullscreen) {
        [self do_fullscreen:(mode == 1 || (mode == 2 && !_fullscreen))];
    } else if(state == atoms.net_wm_state_modal) {
        _modal = (mode == 1 || (mode == 2 && !_modal));
    }

    DB("update_net_wm_state_property from do_net_wm_state_change");
    [self update_net_wm_state_property];
    [self update_frame];
}

/* A shaded frame shows only the title bar, so a frame without one cannot shade. Check the frame class because
 * update_frame shades from _NET_WM_STATE before updating _frame_title_height.
 */
- (BOOL) can_shade
{
    return ([self get_xp_frame_class] & XP_FRAME_CLASS_DECOR_MASK) != XP_FRAME_CLASS_DECOR_NONE;
}

- (void) update_net_wm_action_property
{
    long _atoms[32];
    int n_atoms = 0;

    if (_movable)
        _atoms[n_atoms++] = atoms.net_wm_action_move;
    if ([self allowed_resize_edges] != 0)
        _atoms[n_atoms++] = atoms.net_wm_action_resize;
    if (_frame_attr & XP_FRAME_ATTR_COLLAPSE)
        _atoms[n_atoms++] = atoms.net_wm_action_minimize;
    if (_shadable && window_shading && [self can_shade])
        _atoms[n_atoms++] = atoms.net_wm_action_shade;
    if (_frame_attr & XP_FRAME_ATTR_ZOOM)
    {
        _atoms[n_atoms++] = atoms.net_wm_action_maximize_horz;
        _atoms[n_atoms++] = atoms.net_wm_action_maximize_vert;
        _atoms[n_atoms++] = atoms.net_wm_action_fullscreen;
    } else if (_fullscreen) {
        // We strip XP_FRAME_ATTR_ZOOM while in fullscreen
        _atoms[n_atoms++] = atoms.net_wm_action_fullscreen;
    }
    if ((_frame_attr & XP_FRAME_ATTR_CLOSE_BOX) && ![self has_modal_descendents]) {
        _atoms[n_atoms++] = atoms.net_wm_action_close;
    }
    if (qwm_layer_allowed (_type_level)) {
        _atoms[n_atoms++] = atoms.net_wm_action_above;
        _atoms[n_atoms++] = atoms.net_wm_action_below;
    }

    XChangeProperty (x_dpy, _id, atoms.net_wm_allowed_actions, atoms.atom,
                     32, PropModeReplace, (unsigned char *) _atoms, n_atoms);
}

- (void) update_motif_hints
{
    long hints[4];
    int n;

    memset (hints, 0, sizeof (hints));
    n = x_get_property (_id, atoms.motif_wm_hints, hints, 4, 1);

    if(n == 0)
        return;

    if (hints[0] & 1)
    {
        /* hints[1] = functional hints */

        if (!(hints[1] & 3))
            _user_resizable = NO;
        if (!(hints[1] & 9))
            _frame_attr &= ~XP_FRAME_ATTR_COLLAPSE;
        if (!(hints[1] & 33))
            _frame_attr &= ~XP_FRAME_ATTR_CLOSE_BOX;
    }
    _motif_hides_zoom = qwm_motif_hides_zoom (hints);
    _motif_hides_title = qwm_motif_hides_title (hints);
    if (hints[3] != 0)
    {
        /* hints[3] = input class */

        switch (hints[3])
        {
            case 1:
            case 2:
            case 3:
                _modal = YES;
        }
    }
}

static size_t
adjust_frame_height (size_t height, int delta, int min_height)
{
    int h = (int) height + delta;
    return (size_t) (h > min_height ? h : min_height);
}

/* A decoration change must not move or resize the client. Before the rebuild, put the frame at its final rect, so that
 * reparent_out and reparent_in never give the client an interim position. A maximized window stays maximized.
 */
- (void) move_frame_for_title_height:(int)old_height maximized:(BOOL)was_maximized
{
    int delta = _frame_title_height - old_height;
    int min_height = _frame_title_height + 1;
    X11Rect r;

    /* reparent_out unshades too, but only after it reads the frame rect. */
    if (_shaded)
        [self do_unshade:CurrentTime];

    r = _current_frame;
    r.height = _frame_height;

    if (was_maximized)
    {
        r = [self validate_frame_rect:[_screen zoomed_rect:X11RectOrigin (r)]];
    }
    else
    {
        r.y -= delta;
        r.height = adjust_frame_height (r.height, delta, min_height);
        r = [_screen validate_window_position:r titlebar_height:[self position_strip_height:r]];
    }

    if (_has_unzoomed_frame)
    {
        _unzoomed_frame.y -= delta;
        _unzoomed_frame.height = adjust_frame_height (_unzoomed_frame.height, delta, min_height);
    }

    _current_frame = r;
    _frame_height = r.height;
}

/* Fit the client to the frame rect that move_frame_for_title_height:maximized: set, and tell the client where it is.
 * The server sends no ConfigureNotify for a resize to the same size (ICCCM 4.1.5).
 */
- (void) fit_client_to_frame
{
    X11Rect ir = [self frame_inner_rect:_current_frame];
    X11Rect cr = [self client_rect:_current_frame];

    if ((int) ir.width != _xattr.width || (int) ir.height != _xattr.height)
    {
        _xattr.width = ir.width;
        _xattr.height = ir.height;

        DISABLE_EVENTS(_id, 0);
        XResizeWindow(x_dpy, _id, _xattr.width, _xattr.height);
        ENABLE_EVENTS(_id, X_CLIENT_WINDOW_EVENTS);
    }

    _xattr.x = cr.x;
    _xattr.y = cr.y;
    [self send_configure];
}

/* reparent_out drops the transient links. Find them again, because WM_TRANSIENT_FOR did not change. CHILDREN holds
 * a reference to each window. This function releases it and frees the list.
 */
- (void) relink_transients:(x_list *)children
{
    x_list *node;

    _transient_for_id = 0;
    [self update_parent];

    for (node = children; node != NULL; node = node->next)
    {
        x_window *child = node->data;

        if (!child->_removed && !child->_deleted)
        {
            child->_transient_for_id = 0;
            [child update_parent];
            [child apply_stale_frame_hints];
        }
        [child release];
    }

    x_list_free (children);
}

/* A rebuild of the frame brings a minimized or hidden window back, and a rebuild during a Dock animation replaces the
 * frame that the Dock moves. Wait until the window is back.
 */
- (BOOL) frame_rebuild_deferred
{
    return _minimized || _collapsed_with_parent || _hidden || _animating;
}

/* Wait while our parent is rebuilding its frame or being removed; relink_transients: or reparent_out applies our
 * stale hints once the parent settles.
 */
- (void) apply_stale_frame_hints
{
    if (!_frame_hints_stale || !_reparented || _removed || _deleted || [self frame_rebuild_deferred])
        return;
    if (_transient_for != nil && (_transient_for->_rebuilding_frame || _transient_for->_removed))
        return;

    [self update_frame];
}

- (void) update_frame
{
    int old_level = _level;
    int old_rank = [self layer_rank];
    int old_title_height = _frame_title_height;
    BOOL was_maximized = NO;

    TRACE();

    if (_reparented && [self frame_rebuild_deferred]) {
        _frame_hints_stale = YES;
        return;
    }

    _frame_hints_stale = NO;

    /* Read before the hints change the state that the test uses. A shaded frame has the height of its title bar. */
    if (_reparented) {
        X11Rect r = [self intended_frame];

        if (_shaded)
            r.height = _frame_height;
        was_maximized = [self is_maximized_rect:r];
    }

    /* Start with the default set. */
    _always_click_through = NO;
    _frame_attr  |= (XP_FRAME_ATTR_CLOSE_BOX | XP_FRAME_ATTR_COLLAPSE | XP_FRAME_ATTR_ZOOM);
    _frame_behavior = XP_FRAME_CLASS_BEHAVIOR_MANAGED;
    _motif_hides_zoom = NO;
    _motif_hides_title = NO;
    _in_window_menu = YES;
    _skip_pager = NO;
    _level = AppleWMWindowLevelNormal;
    _modal = NO;
    _movable = YES;
    _resizable = YES;
    _user_resizable = YES;
    _shadable = YES;

    [self update_size_hints]; // Can set !_resizable
    [self update_motif_hints];
    [self update_net_wm_type_hints];

    /* The type of the window can now set its layer, and then the flags would contradict the level. */
    _type_level = _level;
    if (!qwm_layer_allowed (_type_level)) {
        _layer.above = 0;
        _layer.below = 0;
    }
    [self compute_layer];

    [self update_net_wm_state_hints];

    /* Handle determined properties */
    if(_modal) {
        _in_window_menu = NO;
        _skip_pager = YES;
        _frame_attr &= ~(XP_FRAME_ATTR_ZOOM | XP_FRAME_ATTR_COLLAPSE);
    }

    if(!_resizable) {
        _frame_attr &= ~XP_FRAME_ATTR_ZOOM;
    }

    _frame_title_height = frame_titlebar_height([self get_xp_frame_class]);
    [self update_net_frame_extents:NO];

    /* Notify listeners about our updated properties */
    [self update_net_wm_action_property];

    /* Only adjust if we're already reparented */
    if(_reparented) {
        xp_frame_class pending_frame_decor = [self get_xp_frame_class] & XP_FRAME_CLASS_DECOR_MASK;

        DB("id: 0x%lx frame_id: 0x%lx old decor: 0x%x new decor: 0x%x%s", _id,
           _frame_id, _drawn_frame_decor, pending_frame_decor,
           (pending_frame_decor == _drawn_frame_decor) ? "" : " FRAME CHANGE");

        /* Handle difficult task of dealing with XP_FRAME_CLASS_DECOR changing */
        if(pending_frame_decor != _drawn_frame_decor) {
            BOOL need_resize_frame = (_pending_frame_change || _queued_frame_change);
            BOOL keep_client = !need_resize_frame && _frame_title_height != old_title_height;
            X11Rect new_frame_size;

            x_list *transients, *node;

            if(_queued_frame_change)
                new_frame_size = _queued_frame;
            else if(_pending_frame_change)
                new_frame_size = _pending_frame;

            if(keep_client)
                [self move_frame_for_title_height:old_title_height maximized:was_maximized];

            /* reparent_out frees the list. */
            transients = x_list_copy(_transients);
            for(node = transients; node; node = node->next)
                [(x_window *) node->data retain];

            _rebuilding_frame = YES;
            [self reparent_out];
            [self reparent_in];
            _rebuilding_frame = NO;

            if(need_resize_frame)
                [self resize_frame:new_frame_size force:YES];
            else if(keep_client)
                [self fit_client_to_frame];

            [self map_unmap_client];
            if(_reparented)
                XMapWindow(x_dpy, _frame_id);

            /* If we are focused, we need to re-acquire input focus after changing fullscreen
             * status because we have a new frame_id */
            if(_focused)
                [self focus:CurrentTime raise:YES force:YES];

            XAppleWMSetWindowLevel(x_dpy, _frame_id, _level);

            [self relink_transients:transients];

            /* reparent_in raised this window at its new rank. The transients follow its layer. */
            if ([self recompute_descendants])
                [_screen restack_layers];
        } else {
            [self layer_recompute:old_level rank:old_rank];
        }

        [self decorate];
    }

    DB("update_net_wm_state_property from update_frame");
    [self update_net_wm_state_property];
}

- (void) update_parent
{
    long data;
    Window wm_transient_for = 0;

    if(x_get_property(_id, atoms.wm_transient_for, &data, 1, 1))
        wm_transient_for = data;

    if(wm_transient_for != _transient_for_id) {
        /* We have a change */

        /* Remove this window from the parent's transient list */
        if(_transient_for) {
            _transient_for->_transients = x_list_remove(_transient_for->_transients, self);
        }

        /* Set our local state */
        _transient_for_id = wm_transient_for;
        if(_transient_for_id == 0 ||
           (_transient_for = x_get_window(_transient_for_id)) == NULL ||
           _transient_for->_removed || _transient_for->_deleted) {

            /* Not transient */
            _transient_for_id = 0;
            _transient_for = NULL;
        } else {
            /* Update the parent's transients */
            _transient_for->_transients = x_list_prepend(_transient_for->_transients, self);
        }
    }

    /* We do this outside of the change-check since get_osx_id can be NULL during init or
     * can change when we change XP_FRAME_CLASS_DECOR.
     */
    if([self get_osx_id] != XP_NULL_NATIVE_WINDOW_ID) {
        if(_XAppleWMAttachTransient) {
            Window transient_frame_id = _transient_for ? _transient_for->_frame_id : 0;
            _XAppleWMAttachTransient(x_dpy, _frame_id, transient_frame_id);
        }
    }

    /* Don't leave a dialog stranded on screen when the window it belongs to is
     * already iconized. Guarded on _reparented because the first update_parent
     * during init runs before we have a frame.
     */
    if(_reparented && _transient_for &&
       (_transient_for->_minimized || _transient_for->_collapsed_with_parent)) {
        [self collapse_with_parent];
    }
}

- (void) update_group
{
    if (_wm_hints != NULL && (_wm_hints->flags & WindowGroupHint) != 0)
        _group_id = _wm_hints->window_group;
    else if (_transient_for)
        _group_id = _transient_for->_group_id;
    else
        _group_id = _id;
}

- (void) property_changed:(Atom)atom
{
    DB("Atom: %s %ld", str_for_atom(atom), atom);

    if(atom == atoms.wm_name ||
       atom == atoms.net_wm_name) {
        [self update_wm_name];
    } else if (atom == atoms.net_wm_icon_name || atom == atoms.wm_icon_name) {
        [self update_wm_icon_name];
    } else if (atom == atoms.wm_transient_for) {
        [self update_parent];
        [self update_group];
        [self update_frame];
    } else if(atom == atoms.wm_hints) {
        [self update_wm_hints];
        [self update_group];
        [self schedule_wm_hints_icon_update];
    } else if (atom == atoms.net_wm_icon) {
        [self schedule_icon_update:QWM_ICON_UPDATE_DELAY];
    } else if(atom == atoms.wm_normal_hints) {
        [self update_frame]; // calls [self update_size_hints]
    } else if(atom == atoms.motif_wm_hints || atom == atoms.net_wm_window_type) {
        [self update_frame];
    } else if(atom == atoms.wm_protocols) {
        [self update_wm_protocols];
    } else if (atom == atoms.net_wm_sync_request_counter) {
        [self update_sync_counter];
    } else if (atom == atoms.net_wm_user_time_window) {
        [self update_user_time_window];
    } else if (atom == atoms.native_window_id) {
        _osx_id = XP_NULL_NATIVE_WINDOW_ID;

        /* XAppleWMAttachTransient needs to be called again when the native_window_id changes
         *
         * TODO: Handle this in the server? Xplugin?
         */
        [self update_parent];
        if(_transients) {
            x_list *node;
            for(node = _transients; node; node = node->next) {
                x_window *child = node->data;
                [child update_parent];
            }
        }
    } else if (atom == atoms.wm_colormap_windows) {
        [self update_colormaps];
    }
}

- (BOOL) my_dialog:(x_window *)w {
    x_window *ptr, *next;
    x_list *seen = NULL;
    BOOL ret = NO;

    for (ptr = w; ptr != NULL && ptr->_transient_for; ptr = next) {
        if (ptr->_transient_for == self) {
            ret = YES;
            break;
        }

        if(x_list_find(seen, ptr))
            break;

        seen = x_list_prepend (seen, ptr);
        next = ptr->_transient_for;
    }

    x_list_free(seen);
    return ret;
}

- (x_list *) transient_group {
    x_list *group, *node, *ptr;
    BOOL again;

    /* FIXME: this "algorithm" sucks */

    group = x_list_prepend(NULL, self);

    do {
        again = NO;

        for(node = _screen->_window_list; node != NULL; node = node->next) {
            x_window *w = node->data;

            if(x_list_find(group, w))
                continue;

            if(w->_transient_for && x_list_find(group, w->_transient_for)) {
                group = x_list_prepend(group, w);
                again = YES;
            } else {
                for (ptr = group; ptr != NULL; ptr = ptr->next) {
                    x_window *p = ptr->data;
                    if(p->_transient_for == w) {
                        group = x_list_prepend(group, w);
                        again = YES;
                        break;
                    }
                }
            }
        }
    } while (again);

    return group;
}

/* Collect our transient descendants, nearest first, excluding self.
 *
 * Unlike transient_group this only walks *down* the WM_TRANSIENT_FOR tree, so
 * iconizing a dialog doesn't drag its parent along with it. Clients can leave
 * cycles in the tree, so keep track of what we've already visited.
 */
- (x_list *) transient_descendants
{
    x_list *pending, *seen, *node;

    /* self is only in "seen" as a cycle sentinel; it's removed on the way out. */
    seen = x_list_prepend (NULL, self);
    pending = x_list_copy (_transients);

    while (pending != NULL)
    {
        x_window *w;

        pending = x_list_pop (pending, (void **) &w);

        if (w == NULL || x_list_find (seen, w))
            continue;

        seen = x_list_append (seen, w);

        for (node = w->_transients; node != NULL; node = node->next)
        {
            if (!x_list_find (seen, node->data))
                pending = x_list_append (pending, node->data);
        }
    }

    return x_list_remove (seen, self);
}

- (x_list *) window_group
{
    x_list *group, *node;

    group = NULL;

    for (node = _screen->_window_list; node != NULL; node = node->next)
    {
        x_window *w = node->data;

        if (w->_group_id == _group_id)
        {
            group = x_list_prepend (group, w);
        }
    }

    return group;
}

/* The frame of a window that the window manager or the Dock took off screen does not count as an X sibling. */
- (x_window *) transient_for
{
    return _transient_for;
}

- (void) clear_pending_raise
{
    _pending_raise = NO;
}

- (BOOL) on_screen
{
    return _reparented && _frame_id != 0 && !_removed && !_minimized && !_collapsed_with_parent && !_hidden &&
           !_animating;
}

- (unsigned char) restack_flags
{
    /* The Dock owns an animating frame, and reparent_out destroys the frame before it clears _reparented. */
    if (_animating || (_reparented && _frame_id == 0))
        return QWM_RS_SKIP;
    return [self on_screen] ? QWM_RS_MAPPED : 0;
}

- (void) raise
{
    x_list *group, *order, *node;
    x_window **ids;
    size_t out;

    if (_removed)
        return;

    _pending_raise = NO;
    _layer_restack_pending = NO;

    group = [self transient_group];
    order = x_list_remove ([_screen stacking_order:group], self);
    x_list_free (group);

    if (order == NULL)
    {
        /* Simple case, we're the only group member. */

        [_screen raise_windows:&self count:1];
        return;
    }

    /* Harder case. Work down the list until we find a window that's
     not a dialog for us. That's where we insert ourselves. */

    ids = alloca (sizeof (x_window *) * (x_list_length (order) + 1));
    out = 0;

    for (node = order; node != NULL; node = node->next)
    {
        x_window *w = node->data;

        if (![self my_dialog:w])
        {
            /* Found our insertion point. */
            ids[out++] = self;
            break;
        }

        ids[out++] = w;
    }

    if (node == NULL)
    {
        ids[out++] = self;
    }
    else
    {
        for (; node != NULL; node = node->next)
            ids[out++] = node->data;
    }

    [_screen raise_windows:ids count:out];

    x_list_free (order);
}

- (void) lower
{
    x_list *group, *order, *node;
    x_window **ids;
    size_t n = 0;

    if (_removed || _deleted)
        return;

    group = [self transient_group];
    order = [_screen stacking_order:group];
    x_list_free (group);

    if (order == NULL)
    {
        [_screen lower_windows:&self count:1];
        return;
    }

    ids = alloca (sizeof (x_window *) * x_list_length (order));
    for (node = order; node != NULL; node = node->next)
        ids[n++] = node->data;
    x_list_free (order);

    [_screen lower_windows:ids count:n];
}

- (BOOL) focus:(Time)timestamp raise:(BOOL)do_raise force:(BOOL)force
{
    BOOL changed;

    TRACE ();

    if (_removed)
        return NO;

    if (do_raise)
    {
        if (x_get_is_active ())
            [self raise];
        else
            _pending_raise = YES;
    }

    if (!force && _focused)		/* FIXME: race condition? */
        return NO;

    changed = NO;

    if (_wm_hints == NULL
        || (_wm_hints->flags & InputHint) == 0
        || _wm_hints->input != 0)
    {
        XSetInputFocus (x_dpy, !_shaded ? _id : _frame_id,
                        RevertToNone, timestamp);
        changed = YES;
    }

    if (!_shaded && _does_wm_take_focus)
    {
        XEvent e;

        memset (&e, 0, sizeof e);
        e.xclient.type = ClientMessage;
        e.xclient.window = _id;
        e.xclient.message_type = atoms.wm_protocols;
        e.xclient.format = 32;
        e.xclient.data.l[0] = atoms.wm_take_focus;
        e.xclient.data.l[1] = timestamp;

        XSendEvent (x_dpy, _id, False, 0, &e);
        if (timestamp == CurrentTime)
            x_note_take_focus_zero (_id);
        else
            x_forget_take_focus_zero (_id);

        changed = YES;
    }

    return changed;
}

- (BOOL) focus:(Time)timestamp raise:(BOOL)do_raise
{
    return [self focus:timestamp raise:do_raise force:NO];
}

- (BOOL) focus:(Time)timestamp
{
    return [self focus:timestamp raise:YES force:NO];
}

- (void) set_is_active:(BOOL)state
{
    unsigned int orig_attr = _frame_attr;

    if (state)
        _frame_attr |= XP_FRAME_ATTR_ACTIVE;
    else
        _frame_attr &= ~XP_FRAME_ATTR_ACTIVE;

    if (_frame_attr != orig_attr)
    {
        [self decorate];
        /* Sync _NET_WM_STATE_FOCUSED with XP_FRAME_ATTR_ACTIVE; _active_window or the reactivation timer can still
         * reference a removed window.
         */
        if (!_removed && !_deleted)
            [self update_net_wm_state_property];
    }

    if (_pending_raise)
        [self raise];
}

- (void) show
{
    TRACE ();

    if (_removed)
        return;

    /* Clear our own flag before asking our parent, so a client-supplied
     * WM_TRANSIENT_FOR cycle can't send us around this loop forever. */
    if (_collapsed_with_parent)
    {
        [self uncollapse_with_parent];

        /* Whoever collapsed us owns the Dock tile for the group, so restoring
         * the group means restoring them. */
        if (_transient_for != NULL)
            [_transient_for show];
    }

    [self do_unhide];

    if (_minimized)
        [self do_uncollapse_and_tell_dock:YES with_animation:YES];
}

- (void) activate:(Time)timestamp
{
    TRACE ();

    [self show];

    [self focus:timestamp raise:YES];
}

- (void) x_focus_in
{
    long data;

    TRACE ();

    if (_focused)
        return;

    _focused = YES;
    [self install_colormaps];

    x_set_active_window (self);
    if (x_get_is_active ())
        [self attention_seen];

    data = _id;
    [_screen set_root_property:"_NET_ACTIVE_WINDOW"
                          type:"WINDOW" length:1 data:&data];
}

- (void) x_focus_out
{
    TRACE ();

    _pending_raise = NO;

    if (!_focused)
        return;

    _focused = NO;

    x_set_active_window (nil);
}

- (void) update_state:(NSTimer *)timer
{
    BOOL state;

    if (_deleted)
        return;

    state = x_get_is_active () && x_get_active_window () == self;
    [self set_is_active:state];

    /* A window that got X focus while XQuartz was inactive gets no new FocusIn when XQuartz becomes active. */
    if (state)
        [self attention_seen];

    if (state && !_focused)
        [self focus:CurrentTime raise:NO];

    if (_pending_raise)
        [self raise];

    XFlush (x_dpy);
}

- (void) dealloc {
    TRACE ();

    if(_wm_hints != NULL)
        XFree (_wm_hints);

    free (_icon_argb);

    if(_title != NULL)
        [_title release];
    [_visible_name release];
    [_visible_icon_name release];
    [_icon_name release];

    if(_n_colormap_windows > 0)
        XFree (_colormap_windows);

    if(_shortcut_index != 0)
        x_release_window_shortcut (_shortcut_index);

    if(_transients)
        x_list_free(_transients);

    [super dealloc];
}

- (unsigned) hit_test_frame:(X11Point)p {
    X11Rect or, ir;
    unsigned int attr;

    or = [self frame_outer_rect];
    ir = [self frame_inner_rect:or];

    attr = frame_hit_test(or, ir, [self get_xp_frame_class], p);

    /* Only return buttons that we actually have */
    attr &= _frame_attr;

    if([self has_modal_descendents])
        attr &= ~XP_FRAME_ATTR_CLOSE_BOX;
    if (_tracking_id != 0 && X11RectContainsPoint (_tracking_rect, p))
        attr |= XP_FRAME_ATTR_PRELIGHT;

    return attr;
}

- (void) map_unmap_client
{
    BOOL unmapped = _shaded || _hidden || _minimized || _collapsed_with_parent || _unmapped;

    if (unmapped && !_client_unmapped)
    {
        BEFORE_LOCAL_MAP;
        XUnmapWindow (x_dpy, _id);
        AFTER_LOCAL_MAP;
    }
    else if (!unmapped && _client_unmapped)
    {
        BEFORE_LOCAL_MAP;
        XMapWindow (x_dpy, _id);
        AFTER_LOCAL_MAP;
    }

    _client_unmapped = unmapped;
}

- (void) send_ping:(Time)timestamp user:(BOOL)user
{
    XEvent e;

    memset (&e, 0, sizeof e);
    e.xclient.type = ClientMessage;
    e.xclient.window = _id;
    e.xclient.message_type = atoms.wm_protocols;
    e.xclient.format = 32;
    e.xclient.data.l[0] = atoms.net_wm_ping;
    e.xclient.data.l[1] = timestamp;
    e.xclient.data.l[2] = _id;

    XSendEvent (x_dpy, _id, False, NoEventMask, &e);

    _ping.pending = YES;
    _ping.time = timestamp;
    _ping.user = user;
    _ping.serial++;

    /* The perform request retains the window until it runs or cancel_ping cancels it. */
    [self performSelector:@selector(ping_timed_out) withObject:nil afterDelay:ping_timeout];

    DB("w:%lx ping time:%lu", _id, (unsigned long) timestamp);
}

- (void) ping_timed_out
{
    unsigned serial = _ping.serial;

    /* The perform request still holds the window here. */
    if (_removed || !_ping.pending)
        return;

    /* x_input_run can remove and release the window. */
    [self retain];

    /* The run loop does not order this timer and the X socket. Read a reply that already waits first. A queued close
     * can then send a new ping, which has its own timer.
     */
    x_input_run ();

    if (!_removed && _ping.pending && _ping.serial == serial)
    {
        _ping.not_responding = YES;
        [self title_changed];

        DB("w:%lx does not respond", _id);

        qwm_force_quit_offer (self, _ping.user);

        /* The requests above can leave events in the Xlib queue, where the socket source does not see them. */
        x_input_run ();
    }

    [self release];
}

- (void) ping_answered
{
    [NSObject cancelPreviousPerformRequestsWithTarget:self selector:@selector(ping_timed_out) object:nil];
    _ping.pending = NO;
    _ping.user = NO;

    if (_ping.not_responding && !_removed)
    {
        _ping.not_responding = NO;
        qwm_force_quit_cancel (_id);
        [self title_changed];
        DB("w:%lx responds again", _id);
    }
}

- (void) cancel_ping
{
    [NSObject cancelPreviousPerformRequestsWithTarget:self selector:@selector(ping_timed_out) object:nil];
    _ping.pending = NO;
    _ping.user = NO;
    _ping.not_responding = NO;
    qwm_force_quit_cancel (_id);
}

/* Clear _sync.alarm first so any in-flight events for it match no window. */
- (void) destroy_sync_alarm
{
    XSyncAlarm alarm = _sync.alarm;

    if (alarm == 0)
        return;

    _sync.alarm = 0;
    XSyncDestroyAlarm (x_dpy, alarm);
}

- (void) update_sync_counter
{
    long data[2];
    unsigned long counter = 0;
    BOOL was_waiting;

    if (_removed || _deleted)
        return;

    /* Read only the basic counter (first XID). */
    if (x_sync_supported && xres_client_ids
        && x_get_property_head (_id, atoms.net_wm_sync_request_counter, data, 2, 1) > 0)
        counter = (unsigned long) (uint32_t) data[0];

    if (_removed || _deleted)
        return;

    /* _sync.counter only stores a validated counter. */
    if (counter == _sync.counter)
        return;

    /* Only accept a counter owned by this window's client before writing to it. */
    if (counter != 0 && !qwm_same_client (_id, counter))
    {
        DB("w:%lx refuses _NET_WM_SYNC_REQUEST_COUNTER 0x%lx of another client", _id, counter);
        counter = 0;
    }

    if (_removed || _deleted || counter == _sync.counter)
        return;

    /* Release any pending sync wait on the previous counter. */
    was_waiting = [self release_sync_wait];

    [self destroy_sync_alarm];
    qwm_sync_set_counter (&_sync, counter);

    /* EWMH 6.2: initialize the counter on manage so it starts below the next request value. */
    if (counter != 0)
    {
        XSyncValue value;

        XSyncIntsToValue (&value, qwm_sync_low (_sync.serial), qwm_sync_high (_sync.serial));
        XSyncSetCounter (x_dpy, counter, value);
    }

    if (was_waiting)
        [self finish_frame_change];
}

/* Callers keeping the window must finish any pending frame change themselves. */
- (void) forget_sync_counter
{
    [self release_sync_wait];
    [self destroy_sync_alarm];
    qwm_sync_set_counter (&_sync, 0);
}

/* Send _NET_WM_SYNC_REQUEST during interactive resizes to pace frame updates to client redraws. */
- (void) send_sync_request
{
    XSyncAlarmAttributes attr;
    XEvent e;
    int64_t serial;

    /* Only request sync while a visible interactive frame change is in flight. */
    if (!x_sync_supported || sync_request_timeout_ms <= 0 || !qwm_sync_can_request (&_sync) || _removed
        || !x_input_resizing (self) || !_reparented || _shaded || !_pending_frame_change)
        return;

    serial = qwm_sync_begin (&_sync);

    /* Arm the alarm before sending the request; delta 1 ensures Inactive only on counter loss or overflow. */
    memset (&attr, 0, sizeof attr);
    XSyncIntsToValue (&attr.trigger.wait_value, qwm_sync_low (serial), qwm_sync_high (serial));
    if (_sync.alarm == 0)
    {
        attr.trigger.counter = _sync.counter;
        attr.trigger.value_type = XSyncAbsolute;
        attr.trigger.test_type = XSyncPositiveComparison;
        XSyncIntToValue (&attr.delta, 1);
        attr.events = True;
        _sync.alarm = XSyncCreateAlarm (x_dpy, XSyncCACounter | XSyncCAValueType | XSyncCAValue | XSyncCATestType
                                        | XSyncCADelta | XSyncCAEvents, &attr);
    }
    else
    {
        XSyncChangeAlarm (x_dpy, _sync.alarm, XSyncCAValue, &attr);
    }

    memset (&e, 0, sizeof e);
    e.xclient.type = ClientMessage;
    e.xclient.window = _id;
    e.xclient.message_type = atoms.wm_protocols;
    e.xclient.format = 32;
    e.xclient.data.l[0] = atoms.net_wm_sync_request;
    e.xclient.data.l[1] = x_current_timestamp ();
    e.xclient.data.l[2] = qwm_sync_low (serial);
    e.xclient.data.l[3] = qwm_sync_high (serial);
    XSendEvent (x_dpy, _id, False, NoEventMask, &e);

    /* The perform request retains the window until it runs or release_sync_wait cancels it. */
    [self performSelector:@selector(sync_timed_out) withObject:nil afterDelay:sync_request_timeout_ms / 1000.0];

    DB("w:%lx sync request %lld", _id, (long long) serial);
}

/* Complete the sync wait and dispatch any queued frame change. */
- (void) end_sync_wait
{
    [NSObject cancelPreviousPerformRequestsWithTarget:self selector:@selector(sync_timed_out) object:nil];

    if (_pending_frame_change)
        [self finish_frame_change];
}

/* Timeout resumes resizing without marking a slow-drawing client as not responding. */
- (void) sync_timed_out
{
    int64_t serial = _sync.serial;

    /* The perform request still holds the window here. */
    if (_removed || !_sync.pending)
        return;

    /* x_input_run can remove and release the window. */
    [self retain];

    /* Drain pending X events first in case a reply arrived before this timer fired. */
    x_input_run ();

    if (!_removed && qwm_sync_timeout (&_sync, serial))
    {
        DB("w:%lx sync request %lld timed out", _id, (long long) serial);
        [self end_sync_wait];

        /* Drain any events Xlib buffered while flushing the requests above. */
        x_input_run ();
    }

    [self release];
}

/* Cancel a pending sync wait and return YES if one was active so the caller finishes only that frame change. */
- (BOOL) release_sync_wait
{
    if (!_sync.pending)
        return NO;

    [NSObject cancelPreviousPerformRequestsWithTarget:self selector:@selector(sync_timed_out) object:nil];
    qwm_sync_release (&_sync);
    return YES;
}

+ (void) sync_alarm_notify:(XSyncAlarmNotifyEvent *)e
{
    x_list *node, *wnode;
    x_window *w = nil;
    qwm_sync_result r;

    /* Ignore synthetic events, invalid alarms, and notifications for alarms we destroyed. */
    if (e->send_event || e->alarm == None || e->state == XSyncAlarmDestroyed)
        return;

    for (node = screen_list; node != NULL && w == nil; node = node->next)
    {
        x_screen *s = node->data;

        for (wnode = s->_window_list; wnode != NULL; wnode = wnode->next)
        {
            x_window *candidate = wnode->data;

            if (candidate->_sync.alarm == e->alarm)
            {
                w = candidate;
                break;
            }
        }
    }

    if (w == nil || w->_removed)
        return;

    /* finish_frame_change can reach code that removes the window. */
    [w retain];

    r = qwm_sync_alarm (&w->_sync, qwm_sync_value (XSyncValueHigh32 (e->counter_value),
                                                   XSyncValueLow32 (e->counter_value)));
    if (r == QWM_SYNC_ANSWERED)
    {
        [w end_sync_wait];
    }
    else if (r == QWM_SYNC_CAUGHT_UP)
    {
        DB("w:%lx sync requests start again", w->_id);
    }

    /* Counter was destroyed or overflowed INT64_MAX. */
    if (!w->_removed && e->state == XSyncAlarmInactive)
    {
        BOOL was_waiting;

        DB("w:%lx sync counter 0x%lx is gone", w->_id, w->_sync.counter);
        was_waiting = [w release_sync_wait];
        [w forget_sync_counter];
        if (was_waiting)
            [w finish_frame_change];
    }

    [w release];
}

/* EWMH 5.16: the client keeps _NET_WM_USER_TIME on a separate window, so a key press does not wake every client that
 * watches the toplevel.
 */
- (void) update_user_time_window
{
    long data;
    Window utw = None, old = _user_time_window;

    if (_removed || _deleted)
        return;

    if (x_get_property_head (_id, atoms.net_wm_user_time_window, &data, 1, 1) == 1)
        utw = (Window) (uint32_t) data;

    if (_removed || _deleted)
        return;

    /* XSelectInput replaces the mask that quartz-wm set, so a client must not make it reselect its own windows. The
     * client window already has PropertyChangeMask.
     */
    if (utw == _id || (utw != None && x_is_wm_owned_window (utw)))
        utw = None;

    if (utw == old)
        return;

    _user_time_window = utw;
    DB("window 0x%lx user time window 0x%lx", _id, utw);

    if (old != None)
        x_release_user_time_window (old);

    /* The error handler ignores a BadWindow for an id that x_get_window does not know. */
    if (utw != None)
        XSelectInput (x_dpy, utw, PropertyChangeMask | StructureNotifyMask);
}

- (BOOL) read_user_time:(uint32_t *)t
{
    long data;
    Window xwindow_id = _user_time_window != None ? _user_time_window : _id;

    if (x_get_property_head (xwindow_id, atoms.net_wm_user_time, &data, 1, 1) != 1)
        return NO;

    *t = (uint32_t) data;
    return YES;
}

- (qwm_map_focus) map_focus_decision
{
    uint32_t t = 0;
    BOOL has = [self read_user_time:&t];
    qwm_map_focus d = qwm_user_time_map (x_get_user_time (), has, t, x_took_focus_zero (_id), x_get_is_active ());

    DB("window 0x%lx user time %s%u decision %d", _id, has ? "" : "none ", t, (int) d);
    return d;
}

- (void) drop_user_time_window
{
    Window old = _user_time_window;

    if (old == None)
        return;

    _user_time_window = None;
    x_release_user_time_window (old);
}

/* A reply only clears the state of a pending ping, so a forged reply cannot start any action. */
+ (void) ping_reply:(Window)xid time:(Time)timestamp
{
    x_list *node, *wnode;
    x_window *w, *match;

    if (xid != None)
    {
        w = x_get_window (xid);
        if (w != nil && w->_id == xid && w->_ping.pending && (uint32_t) w->_ping.time == (uint32_t) timestamp)
            [w ping_answered];
        return;
    }

    /* EWMH 6.1: older clients do not keep data.l[2]. Match the timestamp, but only if one window fits. */
    match = nil;
    for (node = screen_list; node != NULL; node = node->next)
    {
        x_screen *s = node->data;

        for (wnode = s->_window_list; wnode != NULL; wnode = wnode->next)
        {
            w = wnode->data;
            /* Xlib sign-extends a 32-bit client message value, but not the time of an event. */
            if (w->_ping.pending && (uint32_t) w->_ping.time == (uint32_t) timestamp)
            {
                if (match != nil)
                    return;
                match = w;
            }
        }
    }

    if (match != nil)
        [match ping_answered];
}

- (void) do_close:(Time)timestamp user:(BOOL)user
{
    TRACE ();

    if (timestamp == CurrentTime)
        timestamp = x_current_timestamp ();

    if (_does_wm_delete_window)
    {
        XEvent e;

        memset (&e, 0, sizeof e);
        e.xclient.type = ClientMessage;
        e.xclient.window = _id;
        e.xclient.message_type = atoms.wm_protocols;
        e.xclient.format = 32;
        e.xclient.data.l[0] = atoms.wm_delete_window;
        e.xclient.data.l[1] = timestamp;

        XSendEvent (x_dpy, _id, False, 0, &e);

        /* ICCCM 4.2.8.1 allows a second WM_DELETE_WINDOW. It does not start the timer again. */
        if (_ping.pending)
        {
            if (user)
                _ping.user = YES;

            /* A user close shows the alert again at once. A close from any client waits for the cool-down. */
            if (_ping.not_responding)
                qwm_force_quit_offer (self, user);
        }
        else if (_ping.supported && ping_timeout > 0)
        {
            [self send_ping:timestamp user:user];
        }
    }
    else
    {
        XKillClient (x_dpy, _id);
    }
}

- (void) collapse_finished:(BOOL)success
{
    _animating = NO;

    DB("success:%s", success ? "YES" : "NO");

    if (!success) {
        _minimized = NO;
        _minimized_osx_id = XP_NULL_NATIVE_WINDOW_ID;
        [self restack_if_layer_changed];
        [self apply_stale_frame_hints];
        return;
    }

    x_input_end_drag (self);

    XUnmapWindow (x_dpy, _frame_id);
    [self set_wm_state:IconicState];
    [self update_net_wm_state_property];
    [self map_unmap_client];

    [self collapse_transients];

    [_screen window_hidden:self];
}

/* Iconize our transient descendants along with us.
 *
 * The native window attachment set up by XAppleWMAttachTransient orders the
 * children out with their parent the first time, but that relationship does not
 * survive the parent's frame being unmapped here and remapped on restore, so we
 * can't rely on it to keep a group together. <https://github.com/XQuartz/XQuartz/issues/192>
 */
- (void) collapse_transients
{
    x_list *descendants, *node;

    descendants = [self transient_descendants];

    for (node = descendants; node != NULL; node = node->next)
        [(x_window *) node->data collapse_with_parent];

    x_list_free (descendants);
}

- (void) uncollapse_transients
{
    x_list *descendants, *node;

    descendants = [self transient_descendants];

    for (node = descendants; node != NULL; node = node->next)
        [(x_window *) node->data uncollapse_with_parent];

    x_list_free (descendants);
}

/* Iconize because an ancestor was iconized. Deliberately does not talk to the
 * Dock: the group gets a single tile, owned by the window the user acted on.
 */
- (void) collapse_with_parent
{
    if (_collapsed_with_parent || _minimized || _removed)
        return;

    TRACE ();

    _collapsed_with_parent = YES;

    x_input_end_drag (self);

    if (_reparented)
        XUnmapWindow (x_dpy, _frame_id);

    [self set_wm_state:IconicState];
    [self map_unmap_client];

    DB ("update_net_wm_state_property from collapse_with_parent");
    [self update_net_wm_state_property];

    [_screen window_hidden:self];
}

- (void) uncollapse_with_parent
{
    if (!_collapsed_with_parent)
        return;

    TRACE ();

    _collapsed_with_parent = NO;

    [self map_unmap_client];

    /* _hidden and _minimized are independent of us and still hold the window
     * down if they're set; leave the frame unmapped for whoever owns them. */
    if (_reparented && !_minimized && !_hidden)
    {
        XMapWindow (x_dpy, _frame_id);
        [self decorate];
        [self restack_if_layer_changed];
    }

    [self set_wm_state:NormalState];
    [self send_configure];

    DB ("update_net_wm_state_property from uncollapse_with_parent");
    [self update_net_wm_state_property];

    [self apply_stale_frame_hints];
}

- (void) do_collapse
{
    xp_native_window_id wid;
    OSStatus err;
    char *title_c;

    DB ("_minimized: %s _animating: %s", _minimized ? "YES" : "NO", _animating ? "YES" : "NO");

    /* A client can ask us to iconize a window we already iconized along with its
     * parent; it has no Dock tile of its own to genie into, so there's nothing
     * to do. */
    if (_minimized || _animating || _collapsed_with_parent)
        return;

    wid = [self get_osx_id];
    if (wid == XP_NULL_NATIVE_WINDOW_ID)
        return;

    /* The frame stays mapped during the genie, so no unmap ends the drag. End it before the Dock starts. */
    x_input_end_drag (self);

    title_c = strdup([[self dock_title] UTF8String]);
    assert(title_c);
    DB ("w:%lx dock title: %s", _id, title_c);

    err = qwm_dock_minimize_item_with_title_async (wid, title_c);
    free(title_c);

    if (err == noErr)
    {
        static unsigned long minimize_serial;

        _animating = YES;
        _minimized = YES;
        _minimized_osx_id = wid;
        _minimize_serial = ++minimize_serial;
    }
    else
    {
        qwm_log_warning("couldn't minimize window: %d", (int) err);
    }
}

- (void) uncollapse_finished:(BOOL)success
{
    _animating = NO;
    _minimized = !success;

    DB("success:%s", success ? "YES" : "NO");
    [self update_net_wm_state_property];

    XDeleteProperty (x_dpy, _frame_id, atoms.apple_no_order_in);

    if(success) {
        [self apply_stale_frame_hints];
        [self uncollapse_transients];
        [self raise];
    }
}

- (void) do_uncollapse_and_tell_dock:(BOOL)tell_dock with_animation:(BOOL)anim
{
    OSStatus err = noErr;
    long data = 1;

    DB ("tell_dock: %s with_animation: %s _animating: %s", tell_dock ? "YES" : "NO", anim ? "YES" : "NO", _animating ? "YES" : "NO");

    if (!_minimized || (anim && _animating))
        return;

    _minimized = NO;

    if (_minimized_osx_id == XP_NULL_NATIVE_WINDOW_ID) {
        [self apply_stale_frame_hints];
        return;
    }

    [self map_unmap_client];

    /* Need to map the frame here, so that it has content when genieing.
     But we don't want the physical window ordered in yet, since that
     will cause flicker if it beats the Dock to its first animation
     state. So we have a hack in the X server to check for this
     property when restacking windows. */

    XChangeProperty (x_dpy, _frame_id, atoms.apple_no_order_in,
                     atoms.apple_no_order_in, 32,
                     PropModeReplace, (unsigned char *) &data, 1);
    XMapWindow (x_dpy, _frame_id);

    if(tell_dock) {
        if (anim)
            err = qwm_dock_restore_item_async (_minimized_osx_id);
        else
            err = qwm_dock_remove_item (_minimized_osx_id);
    }

    if (err == noErr) {
        _animating = YES;
        _minimized_osx_id = XP_NULL_NATIVE_WINDOW_ID;
        [self set_wm_state:NormalState];
        [self send_configure];

        if (!(tell_dock && anim))
            [self uncollapse_finished:YES];
    } else {
        qwm_log_warning("couldn't restore window: %d", (int) err);

        _minimized = YES;

        [self map_unmap_client];
        XUnmapWindow (x_dpy, _frame_id);
    }
}

- (void) do_uncollapse_and_tell_dock:(BOOL)tell_dock
{
    /* If we don't want to tell the dock, we don't want to animate either */
    [self do_uncollapse_and_tell_dock:tell_dock with_animation:tell_dock];
}

- (void) do_uncollapse
{
    [self do_uncollapse_and_tell_dock:TRUE with_animation:TRUE];
}

- (void) error_shutdown
{
    /* Called when we're terminating abnormally. Can't make any
     X protocol requests. */

    if (_minimized_osx_id != XP_NULL_NATIVE_WINDOW_ID)
    {
        qwm_dock_remove_item (_minimized_osx_id);
        _minimized_osx_id = XP_NULL_NATIVE_WINDOW_ID;
    }
}

- (void) do_shade:(Time)timestamp
{
    X11Rect r;

    if (_shaded || ![self can_shade])
        return;

    TRACE ();

    x_input_end_drag (self);

    _shaded = YES;
    _frame_attr |= XP_FRAME_ATTR_SHADED;

    r = _current_frame;
    r.height = _frame_height;
    [self resize_frame:r force:YES];

    [self map_unmap_client];

    if (_focused)
        [self focus:timestamp raise:YES force:YES];

    DB("update_net_wm_state_property from do_shade");
    [self update_net_wm_state_property];
}

- (void) do_unshade:(Time)timestamp
{
    X11Rect r;

    if (!_shaded)
        return;

    TRACE ();

    _shaded = NO;
    _frame_attr &= ~XP_FRAME_ATTR_SHADED;

    [self map_unmap_client];

    r = _current_frame;
    r.height = _frame_height;
    [self resize_frame:r force:YES];

    if (_focused)
        [self focus:timestamp raise:YES force:NO];

    DB("update_net_wm_state_property from do_unshade");
    [self update_net_wm_state_property];
}

- (void) do_toggle_shaded:(Time)timestamp
{
    if (!_shaded)
        [self do_shade:timestamp];
    else
        [self do_unshade:timestamp];
}

- (BOOL) is_in_window_menu
{
    return _in_window_menu;
}

- (BOOL) is_animating
{
    return _animating;
}

- (BOOL) is_maximized_rect:(X11Rect)r
{
    return X11RectEqualToRect(r, [self validate_frame_rect:[_screen zoomed_rect:X11RectOrigin(r)]]);
}

- (BOOL) is_maximized
{
    return [self is_maximized_rect:[self intended_frame]];
}

/* The frame that a zoom gives, for the screen that holds the origin of the frame R. */
- (X11Rect) zoomed_frame_for:(X11Rect)r
{
    return [self validate_frame_rect:[_screen zoomed_rect:X11RectOrigin(r)]];
}

- (BOOL) is_maximized_horz
{
    X11Rect r = [self intended_frame], z = [self zoomed_frame_for:r];

    return r.x == z.x && r.width == z.width;
}

- (BOOL) is_maximized_vert
{
    X11Rect r = [self intended_frame], z = [self zoomed_frame_for:r];

    return r.y == z.y && r.height == z.height;
}

/* EWMH keeps the two axes apart: HORZ and VERT can each be set alone. The frame before the first maximized axis is
 * the frame that a change back restores.
 */
- (void) maximize_axis:(BOOL)horz mode:(int)mode
{
    X11Rect r = [self intended_frame], z = [self zoomed_frame_for:r], n = r;
    BOOL on = horz ? [self is_maximized_horz] : [self is_maximized_vert];
    BOOL want = (mode == 1 || (mode == 2 && !on));

    if (want == on)
        return;

    x_input_end_drag (self);
    if (want) {
        if (![self is_maximized_horz] && ![self is_maximized_vert]) {
            _unzoomed_frame = r;
            _has_unzoomed_frame = YES;
        }
        if (horz) {
            n.x = z.x;
            n.width = z.width;
        } else {
            n.y = z.y;
            n.height = z.height;
        }
    } else {
        X11Rect u = _has_unzoomed_frame ? _unzoomed_frame : r;

        if (horz) {
            n.x = u.x;
            n.width = u.width;
        } else {
            n.y = u.y;
            n.height = u.height;
        }
    }
    [self resize_frame:[self validate_frame_rect:n]];
}

- (void) do_zoom {
    X11Rect r;
    X11Rect new_rect;

    TRACE ();

    x_input_end_drag (self);
    r = [self intended_frame];

    if (!_has_unzoomed_frame) {
        _unzoomed_frame = r;
        _has_unzoomed_frame = YES;
    }

    if([self is_maximized]) {
        new_rect = [self validate_frame_rect:_unzoomed_frame];
    } else {
        new_rect = [self validate_frame_rect:[_screen zoomed_rect:X11RectOrigin(r)]];
        if (![self is_maximized_horz] && ![self is_maximized_vert])
            _unzoomed_frame = r;
    }

    [self resize_frame:new_rect];
}

- (void) do_maximize {

    TRACE ();

    x_input_end_drag (self);

    if(![self is_maximized]) {
        X11Rect r = [self intended_frame];
        X11Rect maximized_rect = [self validate_frame_rect:[_screen zoomed_rect:X11RectOrigin(r)]];

        _unzoomed_frame = r;
        _has_unzoomed_frame = YES;

        [self resize_frame:maximized_rect];
    }
}

/* This is purely X11-focused.  We don't do anything with OSX's presentation
 * mode.  After calling this, we need to reparent_out and reparent_in to update
 * the actual frame for Xplugin (done in update_frame).
 */
- (void) do_fullscreen:(BOOL) flag {

    DB("id: 0x%lx frame_id: 0x%lx currently: %d requested: %d", _id, _frame_id, _fullscreen, flag);

    if(flag) {
        x_input_end_drag (self);
        _movable = NO;
        _resizable = NO;
        _shadable = NO;
        if(_shaded)
            [self do_unshade:CurrentTime];
    }

    if(_fullscreen == flag)
        return;

    if(flag) {
        X11Rect r = [self intended_frame];
        X11Rect maximized_rect = [self validate_frame_rect:[_screen zoomed_rect:X11RectOrigin(r)]];

        _unzoomed_frame = r;
        _has_unzoomed_frame = YES;

        [self resize_frame:maximized_rect force:YES];
    } else {
        [self resize_frame:[self validate_frame_rect:_unzoomed_frame] force:YES];
    }

    _fullscreen = flag;

    DB("update_net_wm_state_property from do_fullscreen");
    [self update_net_wm_state_property];
}

- (void) do_hide
{
    if (_hidden)
        return;

    TRACE ();

    _hidden = YES;

    x_input_end_drag (self);

    if (_reparented)
    {
        XUnmapWindow (x_dpy, _frame_id);
    }

    [self map_unmap_client];
}

/* The frame is back after a layer change. A raise of another window can sort it into place in the list while it is
 * away, so force it into the restack. A client can also bring a window back, so it comes in front only while XQuartz
 * is active.
 */
- (void) restack_if_layer_changed
{
    if (!_layer_restack_pending)
        return;
    _layer_restack_pending = NO;
    [_screen restack_layers_forcing:self raise:x_get_is_active ()];
}

- (void) do_unhide
{
    if (!_hidden)
        return;

    TRACE ();

    _hidden = NO;

    [self map_unmap_client];

    if (_reparented && !_minimized && !_collapsed_with_parent)
    {
        XMapWindow (x_dpy, _frame_id);
        [self decorate];
        [self restack_if_layer_changed];
    }

    [self apply_stale_frame_hints];
}

static int
constrain_1 (int x, int base, int minimum, int maximum, int inc)
{
    int bottom = base ? base : minimum ? minimum : 1;

    if (inc > 1 && (x - bottom) % inc != 0)
    {
        x = bottom + (((x - bottom) / inc)) * inc;
    }

    if (x < minimum)
        x = minimum;
    else if (maximum > 0 && x > maximum)
        x = maximum;

    return x;
}

static int
get_logical_1 (int x, int base, int minimum, int inc)
{
    int bottom = base ? base : minimum ? minimum : 1;

    if (inc <= 1)
        return x - bottom;
    else
        return (x - bottom) / inc;
}

/* The client sets the hints. Bound them so that the arithmetic in constrain_1 cannot overflow. 0 means "not set". */
static int
clamp_hint (int value)
{
    return value < 0 ? 0 : MIN (value, RESIZE_MAX_SIZE);
}

static void
decode_size_hints (XSizeHints *hints, int base[2], int min[2],
                   int max[2], int inc[2])
{
    if (hints->flags & PMinSize)
    {
        min[0] = clamp_hint (hints->min_width);
        min[1] = clamp_hint (hints->min_height);
    }
    else
        min[0] = min[1] = 0;

    if (hints->flags & PMaxSize)
    {
        max[0] = clamp_hint (hints->max_width);
        max[1] = clamp_hint (hints->max_height);
    }
    else
        max[0] = max[1] = 0;

    if (hints->flags & PBaseSize)
    {
        base[0] = clamp_hint (hints->base_width);
        base[1] = clamp_hint (hints->base_height);
    }
    else
        base[0] = base[1] = 0;

    if (hints->flags & PResizeInc)
    {
        inc[0] = clamp_hint (hints->width_inc);
        inc[1] = clamp_hint (hints->height_inc);
    }
    else
        inc[0] = inc[1] = 0;
}

- (X11Size) validate_window_size:(X11Rect)r
                       from_user:(BOOL)uflag constrain:(BOOL)cflag
{
    int base[2], min[2], max[2], inc[2];

    decode_size_hints (&_size_hints, base, min, max, inc);

    DB("w1: %d base: %d min: %d max: %d inc: %d", r.width, base[0], min[0], max[0], inc[0]);
    DB("h1: %d base: %d min: %d max: %d inc: %d", r.height, base[1], min[1], max[1], inc[1]);

    if (!uflag)
    {
        X11Size s;
        /* Constrain maximum size to head dimensions. */

        if (limit_window_size)
            s = X11RectSize([_screen zoomed_rect:X11RectOrigin(r)]);
        else
            s = X11SizeMake(_screen->_width, _screen->_height);

        DB("limit_window_size: %d s: %dx%d", limit_window_size, s.width, s.height);

        // _frame_border_width
        max[0] = (max[0] > 0 ? MIN (max[0], s.width)
                  : s.width);
        max[1] = (max[1] > 0 ? MIN (max[1], s.height)
                  : s.height - _frame_title_height);
    }

    if (!cflag)
    {
        inc[0] = inc[1] = 1;
    }

    r.width = constrain_1 (r.width, base[0],
                           min[0], max[0], inc[0]);
    r.height = constrain_1 (r.height, base[1],
                            min[1], max[1], inc[1]);

    DB("w2: %d base: %d min: %d max: %d inc: %d", r.width, base[0], min[0], max[0], inc[0]);
    DB("h2: %d base: %d min: %d max: %d inc: %d", r.height, base[1], min[1], max[1], inc[1]);

    r.width = MAX (MIN_FRAME_WIDTH, r.width);
    r.height = MAX (16, r.height);

    return X11RectSize(r);
}

- (X11Size) validate_window_size:(X11Rect)r
{
    return [self validate_window_size:r from_user:NO constrain:YES];
}

- (X11Rect) validate_client_rect:(X11Rect)r
{
    X11Size s = [self validate_window_size:r];
    r.width = s.width;
    r.height = s.height;
    return [_screen validate_window_position:r titlebar_height:[self position_strip_height:r]];
}

- (X11Rect) validate_frame_rect:(X11Rect)r
                      from_user:(BOOL)uflag constrain:(BOOL)cflag
{
    X11Size s;

    r.height -= _frame_title_height;
    s = [self validate_window_size:r from_user:uflag constrain:cflag];
    r.width = s.width;
    r.height = s.height + _frame_title_height;

    DB("r:(%d,%d %dx%d)", r.x, r.y, r.width, r.height);
    return [_screen validate_window_position:r titlebar_height:[self position_strip_height:r]];
}

- (X11Rect) validate_frame_rect:(X11Rect)r from_user:(BOOL)flag
{
    return [self validate_frame_rect:r from_user:flag constrain:YES];
}

- (X11Rect) validate_frame_rect:(X11Rect)r
{
    return [self validate_frame_rect:r from_user:NO constrain:YES];
}

/* Apply the size hints to the frame size of R, for a resize by the user. */
- (X11Rect) user_resize_size:(X11Rect)r
{
    X11Size s;

    r.height -= _frame_title_height;
    s = [self validate_window_size:r from_user:YES constrain:YES];
    r.width = MIN (s.width, RESIZE_MAX_SIZE);
    r.height = MIN (s.height + _frame_title_height, RESIZE_MAX_SIZE);

    return r;
}

/* Return the frame rect for an interactive resize that moves EDGES of START by D. The edges that are not in EDGES
 * stay where they are.
 */
- (X11Rect) user_resize_rect:(X11Rect)start edges:(unsigned)edges delta:(X11Point)d
{
    int right = start.x + start.width;
    int bottom = start.y + start.height;
    X11Rect r = start, v;
    BOOL start_valid;

    /* validate_window_position moves a window because of where the whole window is, not because of the dragged
     * edge. A window that starts in such a place moves into a valid place, as in a move.
     */
    v = [_screen validate_window_position:start titlebar_height:[self position_strip_height:start]];
    start_valid = v.x == start.x && v.y == start.y;

    if (edges & RESIZE_EDGE_LEFT)
        r.width -= d.x;
    if (edges & RESIZE_EDGE_RIGHT)
        r.width += d.x;
    if (edges & RESIZE_EDGE_TOP)
        r.height -= d.y;
    if (edges & RESIZE_EDGE_BOTTOM)
        r.height += d.y;

    r = [self user_resize_size:r];

    /* Anchor after the size hints, so that rounding to an increment does not move the fixed edge. */
    if (edges & RESIZE_EDGE_LEFT)
        r.x = right - r.width;
    if (edges & RESIZE_EDGE_TOP)
        r.y = bottom - r.height;

    /* X positions are 16-bit. A huge min size on a head at negative coordinates can push the anchor past that. */
    if (r.x < -RESIZE_MAX_SIZE || r.y < -RESIZE_MAX_SIZE)
        return [self intended_frame];

    v = [_screen validate_window_position:r titlebar_height:[self position_strip_height:r]];
    if (!start_valid)
        return v;

    /* The title bar must stay on a head and out of the Dock. Stop the top edge there and keep the bottom edge. */
    if ((edges & RESIZE_EDGE_TOP) && v.y != r.y)
    {
        r.y = v.y;
        r.height = bottom - r.y;
        r = [self user_resize_size:r];
        r.y = bottom - r.height;
        v = [_screen validate_window_position:r titlebar_height:[self position_strip_height:r]];
    }

    /* Any other shift moves a fixed edge. Keep the last valid rect. */
    if (v.x != r.x || v.y != r.y)
        return [self intended_frame];

    return v;
}

- (NSString *) resizing_title
{
    X11Rect r;
    int base[2], min[2], max[2], inc[2];
    int w, h;

    if ((_size_hints.flags & PResizeInc) == 0)
        return nil;

    r = _pending_frame_change ? _pending_frame : _current_frame;
    r.height -= _frame_title_height;

    decode_size_hints (&_size_hints, base, min, max, inc);

    w = get_logical_1 (r.width, base[0], min[0], inc[0]);
    h = get_logical_1 (r.height, base[1], min[1], inc[1]);

    return [NSString stringWithFormat:@"%dx%d", (int)w, (int)h];
}

- (void) set_resizing_title:(X11Rect)r
{
    if (!_resizing_title)
    {
        _resizing_title = YES;
        [self decorate];
    }
}

- (void) clear_resizing_title
{
    _resizing_title = NO;
}

- (void) remove_resizing_title
{
    if (_resizing_title)
    {
        _resizing_title = NO;
        if (!_removed && !_deleted && _frame_id != 0)
            [self decorate];
    }
}

- (void) update_colormaps
{
    if (_n_colormap_windows > 0)
        XFree (_colormap_windows);

    if (!XGetWMColormapWindows (x_dpy, _id, &_colormap_windows,
                                &_n_colormap_windows))
    {
        _n_colormap_windows = 0;
    }

    if (_focused)
        [self install_colormaps];
}

- (void) install_colormaps
{
    BOOL done_this_one = NO;
    XWindowAttributes attr;
    int i;

    if (_n_colormap_windows > 0)
    {
        for (i = _n_colormap_windows - 1; i >= 0; i--)
        {
            XGetWindowAttributes (x_dpy, _colormap_windows[i], &attr);
            XInstallColormap (x_dpy, attr.colormap);

            if (_colormap_windows[i] == _id)
                done_this_one = YES;
        }
    }

    if (!done_this_one)
    {
        XGetWindowAttributes (x_dpy, _id, &attr);
        XInstallColormap (x_dpy, attr.colormap);
    }
}

- (NSString *)description
{
    if (_title != nil)
        return [NSString stringWithFormat:@"{x-window %@}", _title];
    else
        return [NSString stringWithFormat:@"{x-window 0x%lx}", _id];
}

- (X11Rect) intended_frame
{
    X11Rect r;

    if (_queued_frame_change)
        r = _queued_frame;
    else if (_pending_frame_change)
        r = _pending_frame;
    else
        r = _current_frame;

    return r;
}

@end
