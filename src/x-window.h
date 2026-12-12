/* x-window.h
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

#ifndef X_WINDOW_H
#define X_WINDOW_H 1

#import "x-screen.h"
#include "x-list.h"
#include "frame.h"
#include "moveresize.h"
#include "attention.h"
#include "usertime.h"
#include "layer.h"
#include "syncreq.h"

#include <X11/Xutil.h>

/* The InputOnly children of a frame that start a resize. */
enum resize_zone {
    RESIZE_ZONE_TOP, RESIZE_ZONE_BOTTOM, RESIZE_ZONE_LEFT, RESIZE_ZONE_RIGHT,
    RESIZE_ZONE_TOP_LEFT, RESIZE_ZONE_TOP_RIGHT, RESIZE_ZONE_BOTTOM_LEFT, RESIZE_ZONE_BOTTOM_RIGHT,
    RESIZE_ZONE_COUNT
};

/* Per-window _NET_WM_PING state. */
struct qwm_ping {
    unsigned supported :1;      /* WM_PROTOCOLS lists _NET_WM_PING */
    unsigned pending :1;
    unsigned not_responding :1;
    unsigned user :1;           /* close was initiated by direct user input */
    Time time;
    unsigned serial;            /* increments per ping so a timer only matches its own ping */
};

@interface x_window : NSObject
{
@public
    Window _id;
    Window _frame_id;
    Window _group_id;

    X11Rect _current_frame;

    Window _tracking_id;
    X11Rect _tracking_rect;

    /* Index with enum resize_zone. An id of 0 means that the zone does not exist. */
    Window _resize_zone_id[RESIZE_ZONE_COUNT];
    X11Rect _resize_zone_rect[RESIZE_ZONE_COUNT];	/* the last geometry sent to the server */
    unsigned _resize_zone_clipped;			/* zones with a shape cut around the title-bar buttons */

    x_screen *_screen;

    /*_xattr is for the Window _id, NOT _frame_id.  Note that this is also
     * contains the x/y from a ConfigureRequestEvent or XGetWindowAttributes
     * This is NOT the actual position (inner or outer) since these coordinates
     * need to go through a transformation based on the window's gravity setting.
     */
    XWindowAttributes _xattr;

    xp_frame_attr  _frame_attr;

    int _frame_title_height;

    int _level;

    unsigned _reparented :1;
    unsigned _shaped :1;
    unsigned _shaped_empty :1;
    unsigned _removed :1;
    unsigned _deleted :1;
    unsigned _focused :1;
    unsigned _minimized :1;

    /* Set when we were iconized as part of our WM_TRANSIENT_FOR ancestor's
     * group rather than in our own right. Such windows are unmapped and marked
     * IconicState, but have no Dock tile of their own; they are restored when
     * the ancestor that collapsed them is restored.
     */
    unsigned _collapsed_with_parent :1;

    unsigned _unmapped :1;
    unsigned _always_click_through :1;
    unsigned _movable :1;
    unsigned _shadable :1;

    /* Increases with each minimize, so the largest value is the most recently minimized window. */
    unsigned long _minimize_serial;

    NSString *_title;
    NSString *_icon_name;		/* _NET_WM_ICON_NAME, else WM_ICON_NAME, or nil */
    NSString *_visible_name;		/* last _NET_WM_VISIBLE_NAME written, nil for none */
    NSString *_visible_icon_name;	/* last _NET_WM_VISIBLE_ICON_NAME written, nil for none */
    unsigned _visible_names_known :1;	/* a visible name decision ran for this window */
    int _shortcut_index;		/* 0 for unset */

    /* Cached title bar icon: premultiplied ARGB, or NULL. */
    uint32_t *_icon_argb;
    unsigned short _icon_width, _icon_height;
    unsigned _icon_update_pending :1;
    unsigned _icon_net_dirty :1;
    unsigned _icon_hints_dirty :1;

    /* Source of the icon. The ids are the WM_HINTS pixmap and mask last read,
     * or None.
     */
    unsigned _icon_from_net_wm :1;
    Pixmap _icon_pixmap_id, _icon_mask_id;

    struct qwm_ping _ping;
    struct qwm_sync _sync;

    /* The PID of the client connection and its start time, both from manage time. A start time of 0 is unknown. */
    pid_t _client_pid;
    uint64_t _client_pid_start;

    /* The window that holds _NET_WM_USER_TIME for this client window, or None for the client window itself. */
    Window _user_time_window;

    /* The X place of the window no longer matches the stacking list, while it is off screen. */
    unsigned _layer_restack_pending :1;

@private
    /* Attention state, and the level of this window at the last attention_changed: */
    struct qwm_attention _attention;
    qwm_attention_level _attention_published;

    struct qwm_layer _layer;            /* EWMH layer flags, owned by quartz-wm */
    int _type_level;                    /* the level that the window type gives */
    unsigned _set_shape :1;
    unsigned _decorated :1;
    unsigned _fullscreen :1;
    unsigned _resizable :1;
    unsigned _user_resizable :1;	/* the client lets the user resize with the mouse */
    unsigned _animating :1;		/* (by the dock) */
    unsigned _shaded :1;
    unsigned _hidden :1;
    unsigned _client_unmapped :1;
    unsigned _does_wm_take_focus :1;
    unsigned _does_wm_delete_window :1;
    unsigned _pending_frame_change :1;
    unsigned _queued_frame_change :1;
    unsigned _has_unzoomed_frame :1;
    unsigned _pending_decorate :1;
    unsigned _resizing_title :1;
    unsigned _needs_configure_notify :1;
    unsigned _modal :1;
    unsigned _in_window_menu :1;
    unsigned _skip_pager :1;        /* _NET_WM_STATE_SKIP_PAGER that a client asked for */
    unsigned _pending_raise :1;
    unsigned _motif_hides_zoom :1;
    unsigned _motif_hides_title :1;
    unsigned _frame_hints_stale :1; /* a hint changed while the window was away */
    unsigned _rebuilding_frame :1;
    unsigned _adopted :1;
    unsigned _in_below_layer :1;    /* sorts in the below layer */

    /* This differs from _current_frame.height in that it is the height
     * when the frame is not shaded.
     */
    int _frame_height;

    /* "pending" is new frame bounds we've dispatched to X server, but
     not yet seen come through in a configure-notify. "queued" is a
     new set of bounds we want to set, but won't until we've seen
     the configure-notify from the "pending" change. */

    X11Rect _pending_frame;
    X11Rect _queued_frame;
    X11Rect _unzoomed_frame;

    /* Stored result from XGetWMHints() and XGetWMNormalHints() */
    XWMHints *_wm_hints;

    /* Stored result from XGetWMNormalHints() */
    XSizeHints _size_hints;
    long _size_hints_supplied;

    xp_frame_class _frame_decor;
    xp_frame_class _frame_behavior;

    Window *_colormap_windows;
    int _n_colormap_windows;

    /* Store what our decorations were the last time we drew the frame.
     * This is different from _frame_decor because it may be NONE due
     * to _fullscreen.
     */
    xp_frame_class _drawn_frame_decor;

    /* Mac IDs corresponding to these windows */
    xp_native_window_id _osx_id;
    xp_native_window_id _minimized_osx_id;

    /* Transience tree */
    Window _transient_for_id;
    x_window *_transient_for;
    x_list *_transients;

    /* Stored _NET_WM_STATE (-1 before the first write) */
    long _net_wm_state_atoms[32];
    int _net_wm_state_n_atoms;

    /* Stored top of _NET_FRAME_EXTENTS, or -1 before the first write */
    int _net_frame_extents_top;
}

- (Window) toplevel_id;
- (void) reparent_in;
- (void) reparent_out;
- (void) send_configure;
- (x_window *) init_with_id:(Window)xwindow_id screen:screen initializing:(BOOL)flag;
- (void) resize_frame:(X11Rect)r;
- (void) report_frame_size:(X11Rect)r;
- (void) resize_client:(X11Rect)r;
- (void) update_shaped;
- (void) update_shape;
- (void) expose;
- (void) decorate;
- (void) property_changed:(Atom)atom;
- (void) update_net_wm_action_property;
- (void) update_net_frame_extents:(BOOL)force;
+ (void) request_frame_extents:(Window)xwindow_id;
- (x_list *) window_group;
- (xp_native_window_id) get_osx_id;
- (BOOL) is_in_window_menu;
- (BOOL) is_animating;
- (void) set_wm_state:(int)state;
- (void) raise;
- (void) lower;
- (BOOL) my_dialog:(x_window *)w;
- (x_window *) transient_for;
- (x_list *) transient_descendants;
- (BOOL) on_screen;
- (void) clear_pending_raise;
- (int) layer_rank;
- (unsigned char) restack_flags;
- (BOOL) focus:(Time)timestamp;
- (BOOL) focus:(Time)timestamp raise:(BOOL)flag;
- (BOOL) focus:(Time)timestamp raise:(BOOL)raise force:(BOOL)force;
- (void) set_is_active:(BOOL)state;
- (void) show;
- (void) activate:(Time)timestamp;
- (void) x_focus_in;
- (void) x_focus_out;
- (unsigned) hit_test_frame:(X11Point)point;
- (size_t) position_strip_height:(X11Rect)r;
- (BOOL) client_can_move;
- (unsigned) client_resize_edges:(unsigned)edges;
- (XID) resize_cursor_for_edges:(unsigned)edges;
- (unsigned) resize_edges_for_window:(Window)xwindow_id;
- (void) do_close:(Time)timestamp user:(BOOL)user;
+ (void) ping_reply:(Window)xid time:(Time)timestamp;
- (void) cancel_ping;
- (void) update_visible_names;
- (void) clear_visible_names;
- (void) forget_sync_counter;
+ (void) sync_alarm_notify:(XSyncAlarmNotifyEvent *)e;
- (void) drop_user_time_window;
- (qwm_map_focus) map_focus_decision;
- (NSString *) menu_title;
- (qwm_attention_level) published_attention_level;
- (void) mark_adopted;
- (void) refresh_attention_level;
- (void) set_demands_attention:(BOOL)flag;
- (void) clear_state_at_withdraw;
- (void) clear_focused_state;
- (void) do_net_moveresize:(long)flags x:(long)x y:(long)y width:(long)width height:(long)height;
- (void) do_collapse;
- (void) do_uncollapse;
- (void) do_uncollapse_and_tell_dock:(BOOL)tell_dock;
- (void) collapse_with_parent;
- (void) uncollapse_with_parent;
- (void) do_zoom;
- (void) do_shade:(Time)timestamp;
- (void) do_unshade:(Time)timestamp;
- (void) do_toggle_shaded:(Time)timestamp;
- (void) do_hide;
- (void) do_unhide;
- (void) do_net_wm_state_change:(int)mode atom:(Atom)state;
- (X11Size) validate_window_size:(X11Rect)r;
- (X11Rect) validate_client_rect:(X11Rect)r;
- (X11Rect) validate_frame_rect:(X11Rect)r;
- (X11Rect) validate_frame_rect:(X11Rect)r from_user:(BOOL)flag;
- (void) shift_for_origin_change:(X11Point)delta;
- (X11Rect) intended_frame;
- (X11Rect) user_resize_rect:(X11Rect)start edges:(unsigned)edges delta:(X11Point)d;
- (void) set_resizing_title:(X11Rect)r;
- (void) remove_resizing_title;
- (void) clear_resizing_title;
- (void) error_shutdown;
- (void) update_colormaps;
- (void) install_colormaps;
- (void) collapse_finished:(BOOL)success;
- (void) uncollapse_finished:(BOOL)success;

@end

#endif /* X_WINDOW_H */
