/* quartz-wm.h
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

#ifndef QUARTZ_WM_H
#define QUARTZ_WM_H 1

#include <AvailabilityMacros.h>

/*
 * ASL was deprecated in macOS 10.12 in favor of os_log(3).  Dispatch logging to
 * os_log when our deployment target is 10.12+ and keep the asl fallback for
 * older targets.
 */
#if defined(MAC_OS_X_VERSION_MIN_REQUIRED) && MAC_OS_X_VERSION_MIN_REQUIRED >= MAC_OS_X_VERSION_10_12
#include <os/log.h>

extern os_log_t qwm_log;

#define qwm_log_error(fmt, args...)   os_log_error(qwm_log, fmt, ##args)
#define qwm_log_warning(fmt, args...) os_log(qwm_log, fmt, ##args)
#else
#include <asl.h>

extern aslclient aslc;

#define qwm_log_error(fmt, args...)   asl_log(aslc, NULL, ASL_LEVEL_ERR, fmt, ##args)
#define qwm_log_warning(fmt, args...) asl_log(aslc, NULL, ASL_LEVEL_WARNING, fmt, ##args)
#endif

extern void qwm_log_init(const char *prefs_domain);


#define Cursor OSX_Cursor
#define Picture OSX_Picture
#import  <Foundation/Foundation.h>
#include <ApplicationServices/ApplicationServices.h>
#undef Picture
#undef Cursor

#undef _SHAPE_H_
#include <X11/Xlib.h>
#include <X11/extensions/shape.h>
#include <X11/extensions/sync.h>

#include "x-list.h"
#include "x11-geometry.h"
#include "dock-support.h"
#include "usertime.h"

#define X_ROOT_WINDOW_EVENTS				\
(SubstructureRedirectMask | SubstructureNotifyMask	\
| StructureNotifyMask)

#define X_CLIENT_WINDOW_EVENTS				\
(PropertyChangeMask | StructureNotifyMask		\
| ColormapChangeMask)

#define X_CLIENT_BUTTON_GRAB_EVENTS			\
(ButtonPressMask | ButtonReleaseMask)

#define X_FRAME_WINDOW_EVENTS				\
(ButtonPressMask | ButtonReleaseMask		\
| ButtonMotionMask | PointerMotionHintMask		\
| SubstructureRedirectMask | FocusChangeMask	\
| EnterWindowMask | LeaveWindowMask		\
| ExposureMask)

#define X_TRACKING_WINDOW_EVENTS			\
(EnterWindowMask | LeaveWindowMask)

#define X_RESIZE_ZONE_EVENTS				\
(ButtonPressMask | ButtonReleaseMask		\
| ButtonMotionMask | PointerMotionHintMask)

#define DRAG_THRESHOLD 3

/* The largest X window position, and the bound for a size that comes from a client hint. */
#define RESIZE_MAX_SIZE 32767

/* Resize zones. The frame has no border, so the left, right, and bottom zones lie over the client and must be thin.
 * The top zone lies over the top of the title bar.
 */
#define RESIZE_EDGE_WIDTH   6   /* left, right, bottom */
#define RESIZE_TOP_HEIGHT   3   /* top */
#define RESIZE_CORNER_SIZE 24   /* arm length of each L-shaped corner */

/* The narrowest frame that validate_window_size allows. */
#define MIN_FRAME_WIDTH 72

#define PREFS_FFM "wm_ffm"
#define PREFS_CLICK_THROUGH "wm_click_through"
#define PREFS_LIMIT_SIZE "wm_limit_size"
#define PREFS_FOCUS_ON_NEW_WINDOW "wm_focus_on_new_window"
#define PREFS_WINDOW_SHADING "wm_window_shading"
#define PREFS_ROOTLESS "rootless"
#define PREFS_AUTO_QUIT "wm_auto_quit"
#define PREFS_AUTO_QUIT_TIMEOUT "wm_auto_quit_timeout"
#define PREFS_PING_TIMEOUT "wm_ping_timeout"
#define PREFS_SYNC_REQUEST_TIMEOUT_MS "wm_sync_request_timeout_ms"
#define PREFS_FORCE_QUIT_HUNG "wm_force_quit_hung"
#define PREFS_URGENCY_CRITICAL "wm_urgency_critical"
#define PREFS_DOCK_ICON_NAME "wm_dock_icon_name"
#define PREFS_MINIMIZE_ON_DOUBLE_CLICK "AppleMiniaturizeOnDoubleClick"
#define PREFS_SHOW_SHORTCUT "wm_show_shortcut"
#define PREFS_ENABLE_KEY_EQUIVALENTS "enable_key_equivalents"

/* from main.m */
extern x_list *screen_list;
extern BOOL focus_follows_mouse, focus_click_through, limit_window_size, focus_on_new_window, window_shading, rootless, auto_quit, minimize_on_double_click, show_shortcut, enable_key_equivalents;
extern int auto_quit_timeout;
extern int ping_timeout;
extern int sync_request_timeout_ms;
extern BOOL force_quit_hung;
extern BOOL urgency_critical;
extern BOOL dock_icon_name;
extern void x_grab_server (Bool do_sync);
extern void x_ungrab_server (void);
extern void x_update_meta_modifier (void);
extern void x_update_keymap (void);
extern id x_get_screen (Screen *xs);
extern id x_get_screen_with_root (Window xwindow_id);
extern id x_get_window (Window xwindow_id);
extern id x_get_window_by_osx_id (xp_native_window_id osxwindow_id);
extern void x_set_active_window (id w);
extern id x_get_active_window (void);
extern void x_set_is_active (BOOL state);
extern BOOL x_get_is_active (void);
extern void x_bring_one_to_front (Time timestamp);
extern void x_bring_all_to_front (Time timestamp);
extern void x_hide_all (Time timestamp);
extern void x_show_all (Time timestamp, BOOL minimized);
extern void x_reopen_application (Time timestamp);
extern void x_update_window_in_menu (id w);
extern void x_add_window_to_menu (id w);
extern void x_remove_window_from_menu (id w);
extern void x_activate_window_in_menu (int n, Time timestamp);
extern void x_attention_asked (void);
extern void x_update_user_attention (void);
extern void x_change_window_count (int delta);
extern int x_allocate_window_shortcut (void);
extern void x_release_window_shortcut (int x);
extern Time x_current_timestamp (void);
_X_NORETURN extern void x_shutdown (void);
extern void x_note_user_time (Time t);
extern const struct qwm_user_time *x_get_user_time (void);
extern void x_note_inactive_time (Time t);
extern void x_note_take_focus_zero (Window xwindow_id);
extern BOOL x_took_focus_zero (Window xwindow_id);
extern void x_forget_take_focus_zero (Window xwindow_id);
extern BOOL x_is_wm_owned_window (Window xwindow_id);
extern void x_release_user_time_window (Window xwindow_id);
extern void x_forget_user_time_window (Window xwindow_id);
extern void x_note_window_user_time (Window xwindow_id, Time event_time);

extern Display *x_dpy;
extern unsigned int x_meta_mod;
extern int x_shape_event_base, x_shape_error_base;
extern int x_apple_wm_event_base, x_apple_wm_error_base;
extern int x_xinerama_event_base, x_xinerama_error_base;
/* The server gives the PID of a client connection (X-Resource 1.2). */
extern BOOL xres_client_ids;
/* The server has SYNC 3.0 or later: counters and alarms. */
extern BOOL x_sync_supported;
extern int x_sync_event_base, x_sync_error_base;
extern BOOL prefs_reload;

/* from x-input.m */
extern void x_input_register (void);
extern void x_input_run (void);
extern void x_input_end_drag (id window);
extern void x_input_window_destroyed (id window, Window xid);
extern BOOL x_input_resizing (id window);

/* Try to work with older libAppleWM for Codeweavers support */
typedef Bool (* XAppleWMSendPSNProcPtr)(Display *dpy);
extern XAppleWMSendPSNProcPtr _XAppleWMSendPSN;

typedef Bool (* XAppleWMAttachTransientProcPtr)(Display *dpy, Window child, Window parent);
extern XAppleWMAttachTransientProcPtr _XAppleWMAttachTransient;

/* The server reports AppleWM 1.5 only when it can draw a title bar icon. */
extern BOOL frame_icon_supported;

/* The server reports AppleWM 1.5 or later when X11.app can show the force quit alert. */
extern BOOL force_quit_supported;

struct atoms_struct_t {
    Atom apple_no_order_in;
    Atom atom;
    Atom clipboard;
    Atom cstring;
    Atom motif_wm_hints;
    Atom multiple;
    Atom native_screen_origin;
    Atom native_window_id;
    Atom net_active_window;
    Atom net_close_window;
    Atom net_frame_extents;
    Atom net_moveresize_window;
    Atom net_request_frame_extents;
    Atom net_restack_window;
    Atom net_wm_action_above;
    Atom net_wm_action_below;
    Atom net_wm_action_close;
    Atom net_wm_action_fullscreen;
    Atom net_wm_action_maximize_horz;
    Atom net_wm_action_maximize_vert;
    Atom net_wm_action_minimize;
    Atom net_wm_action_move;
    Atom net_wm_action_resize;
    Atom net_wm_action_shade;
    Atom net_wm_allowed_actions;
    Atom net_wm_icon;
    Atom net_wm_icon_name;
    Atom net_wm_moveresize;
    Atom net_wm_name;
    Atom net_wm_pid;
    Atom net_wm_ping;
    Atom net_wm_state;
    Atom net_wm_state_above;
    Atom net_wm_state_below;
    Atom net_wm_state_demands_attention;
    Atom net_wm_state_focused;
    Atom net_wm_state_fullscreen;
    Atom net_wm_state_hidden;
    Atom net_wm_state_maximized_horz;
    Atom net_wm_state_maximized_vert;
    Atom net_wm_state_modal;
    Atom net_wm_state_shaded;
    Atom net_wm_state_skip_pager;
    Atom net_wm_state_skip_taskbar;
    Atom net_wm_state_sticky;
    Atom net_wm_sync_request;
    Atom net_wm_sync_request_counter;
    Atom net_wm_user_time;
    Atom net_wm_user_time_window;
    Atom net_wm_visible_icon_name;
    Atom net_wm_visible_name;
    Atom net_wm_window_type;
    Atom net_wm_window_type_combo;
    Atom net_wm_window_type_desktop;
    Atom net_wm_window_type_dialog;
    Atom net_wm_window_type_dropdown_menu;
    Atom net_wm_window_type_dnd;
    Atom net_wm_window_type_dock;
    Atom net_wm_window_type_menu;
    Atom net_wm_window_type_normal;
    Atom net_wm_window_type_notification;
    Atom net_wm_window_type_popup_menu;
    Atom net_wm_window_type_splash;
    Atom net_wm_window_type_toolbar;
    Atom net_wm_window_type_tooltip;
    Atom net_wm_window_type_utility;
    Atom primary;
    Atom string;
    Atom targets;
    Atom text;
    Atom utf8_string;
    Atom wm_change_state;
    Atom wm_client_machine;
    Atom wm_colormap_windows;
    Atom wm_delete_window;
    Atom wm_hints;
    Atom wm_icon_name;
    Atom wm_name;
    Atom wm_normal_hints;
    Atom wm_protocols;
    Atom wm_state;
    Atom wm_take_focus;
    Atom wm_transient_for;
};

extern struct atoms_struct_t atoms;

/* Dock Events */
#include "dock-support.h"
extern void dock_event_handler(xp_dock_event *event);

/* Debugging support */
extern void debug_printf (const char *fmt, ...) _X_ATTRIBUTE_PRINTF(1,2);
extern void debug_asl (const char *file, const char *function, int line, const char *fmt, ...) _X_ATTRIBUTE_PRINTF(4,5);
extern const char *str_for_atom(Atom atom);

#define DB(msg, args...) debug_asl(__FILE__, __FUNCTION__, __LINE__, msg, ##args);
#define TRACE() DB("TRACE")

#endif /* QUARTZ_WM_H */
