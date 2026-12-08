/* main.m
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
#include "attention.h"
#include "x-list.h"
#include "frame.h"
#include "utils.h"
#include "names.h"
#include "winmenu.h"
#import "x-screen.h"
#import "x-window.h"
#import "force-quit.h"

#include <pthread.h>
#include <stdlib.h>
#include <dlfcn.h>
#include <assert.h>
#include <stdio.h>

#include <X11/keysym.h>
#include <X11/extensions/applewm.h>
#include <X11/extensions/Xinerama.h>
#include <X11/extensions/XRes.h>

Display *x_dpy;
unsigned int x_meta_mod;
int x_shape_event_base, x_shape_error_base;
int x_apple_wm_event_base, x_apple_wm_error_base;
int x_xinerama_event_base, x_xinerama_error_base;
BOOL xres_client_ids;
BOOL x_sync_supported;
int x_sync_event_base, x_sync_error_base;

struct atoms_struct_t atoms;

static int x_grab_count;
static Bool x_grab_synced;

x_list *screen_list;

static x_window *_active_window;
static BOOL _is_active = YES;		/* FIXME: should query server */

static int _window_count;

BOOL focus_follows_mouse = NO;
BOOL focus_click_through = NO;
BOOL limit_window_size   = NO;
BOOL focus_on_new_window = YES;
BOOL window_shading = NO;
BOOL rootless = YES;
BOOL auto_quit = NO;
int auto_quit_timeout = 3;   /* Seconds to wait before auto-quiting */
int ping_timeout = 5;        /* Seconds to wait for a _NET_WM_PING reply, 0 for no ping */
int sync_request_timeout_ms = 200; /* Milliseconds to wait for a resize step, 0 for none */
BOOL force_quit_hung = YES;  /* Offer to force quit a client that does not answer its ping */
BOOL urgency_critical = NO;  /* UrgencyHint asks for a critical Dock request */
BOOL dock_icon_name = NO;    /* Label the Dock tile of a minimized window with its icon name */
BOOL minimize_on_double_click = YES;
BOOL show_shortcut = NO;
BOOL enable_key_equivalents = YES; /* quartz-wm doesn't use this per
                                    * se, but it queries it so it knows
                                    * not to display shortcuts when key
                                    * equivalents are disabled. */

#if defined(MAC_OS_X_VERSION_MIN_REQUIRED) && MAC_OS_X_VERSION_MIN_REQUIRED >= MAC_OS_X_VERSION_10_12
os_log_t qwm_log;
#else
aslclient aslc;
#endif

XAppleWMSendPSNProcPtr _XAppleWMSendPSN;
XAppleWMAttachTransientProcPtr _XAppleWMAttachTransient;
BOOL frame_icon_supported = NO;
BOOL force_quit_supported = NO;
static BOOL user_attention_supported = NO;

/* X11 code */
_X_NORETURN
static void x_error_shutdown(void);

static const char *app_prefs_domain = BUNDLE_ID_PREFIX".X11";
static CFStringRef app_prefs_domain_cfstr = NULL;

void
x_grab_server (Bool do_sync)
{
    if (x_grab_count++ == 0)
    {
        XGrabServer (x_dpy);
    }

    if (do_sync && !x_grab_synced)
    {
        XSync (x_dpy, False);
        x_grab_synced = True;
    }
}

void
x_ungrab_server (void)
{
    if (--x_grab_count == 0)
    {
        XUngrabServer (x_dpy);
        XFlush (x_dpy);
        x_grab_synced = False;
    }
}

static int
x_init_error_handler (Display *dpy __unused, XErrorEvent *e __unused)
{
    qwm_log_error("another window manager is running; exiting");
    exit(EXIT_FAILURE);
}

#ifdef __clang__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wformat-nonliteral"
#endif

static int
x_error_handler (Display *dpy, XErrorEvent *e)
{
    char bufferA[512];
    char bufferB[512];
    x_window *w;

    XGetErrorText(dpy, e->error_code, bufferB, sizeof(bufferB));
    XGetErrorDatabaseText(dpy, "XlibMessage", "XError", "X Error", bufferA, sizeof(bufferA));
    DB ("%s: %s", bufferA, bufferB);

    XGetErrorDatabaseText(dpy, "XlibMessage", "MajorCode", "Request Major code %d", bufferB, sizeof(bufferB));
    snprintf(bufferA, sizeof(bufferA), bufferB, e->request_code);

    if (e->request_code < 128) {
        char number[32];
        sprintf(number, "%d", e->request_code);
        XGetErrorDatabaseText(dpy, "XRequest", number, "", bufferB, sizeof(bufferB));
        DB("%s (%s)", bufferA, bufferB);
    } else {
        DB("%s", bufferA);

        XGetErrorDatabaseText(dpy, "XlibMessage", "MinorCode", "Request Minor code %d", bufferA, sizeof(bufferA));
        DB(bufferA, e->minor_code);
    }

    if (e->resourceid == 0)
        return 0;

    if (e->error_code == BadWindow || e->error_code == BadDrawable)
    {
        if (e->error_code == BadWindow)
            x_forget_user_time_window (e->resourceid);

        w = x_get_window (e->resourceid);

        if (w != nil && ! w->_removed)
            [w->_screen remove_window:w safe:NO];
    }

    return 0;
}

#ifdef __clang__
#pragma clang diagnostic pop
#endif

void
x_update_meta_modifier (void)
{
    int min_code, max_code;
    XModifierKeymap *mods;
    int syms_per_code, row, col, code_col, sym;
    KeySym *syms;
    KeyCode code;

    x_meta_mod = 0;

    XDisplayKeycodes (x_dpy, &min_code, &max_code);

    syms = XGetKeyboardMapping (x_dpy, min_code, max_code - min_code + 1,
                                &syms_per_code);
    mods = XGetModifierMapping (x_dpy);

    for (row = 3; row < 8; row++)
    {
        for (col = 0; col < mods->max_keypermod; col++)
        {
            code = mods->modifiermap[(row * mods->max_keypermod) + col];
            if(code == 0)
                continue;
            for (code_col = 0; code_col < syms_per_code; code_col++)
            {
                sym = syms[((code - min_code) * syms_per_code) + code_col];
                if (sym == XK_Meta_L || sym == XK_Meta_R)
                {
                    x_meta_mod = 1 << row;
                    goto done;
                }
            }
        }
    }

done:
    XFree((char *)syms);
    XFreeModifiermap(mods);
}

void
x_update_keymap (void)
{
    x_list *node;

    for (node = screen_list; node != NULL; node = node->next)
    {
        x_screen *s = node->data;
        [s foreach_window:@selector(ungrab_events)];
    }

    x_update_meta_modifier ();

    for (node = screen_list; node != NULL; node = node->next)
    {
        x_screen *s = node->data;
        [s foreach_window:@selector(grab_events)];
    }
}

static int
x_io_error_handler (Display *dpy __unused)
{
    /* We lost our connection to the server. */

    TRACE ();

	x_error_shutdown ();

    return 0;
}

static void
x_init (void)
{
    int i;
    int AppleWMMajorVersion = 0, AppleWMMinorVersion = 0, AppleWMPatchVersion = 0;
    Bool have_applewm_version;
    int xres_event_base, xres_error_base, xres_major = 0, xres_minor = 0;
    int sync_major = 0, sync_minor = 0;
    x_list *node;
    unsigned applewm_mask;

    x_dpy = XOpenDisplay (NULL);
    if (x_dpy == NULL)
    {
        qwm_log_error("can't open default display");
        exit(EXIT_FAILURE);
    }

    XSetErrorHandler (x_error_handler);
    XSetIOErrorHandler (x_io_error_handler);

    atoms.apple_no_order_in = XInternAtom (x_dpy, "_APPLE_NO_ORDER_IN", False);
    atoms.atom = XInternAtom (x_dpy, "ATOM", False);
    atoms.clipboard = XInternAtom (x_dpy, "CLIPBOARD", False);
    atoms.cstring = XInternAtom (x_dpy, "CSTRING", False);
    atoms.motif_wm_hints = XInternAtom (x_dpy, "_MOTIF_WM_HINTS", False);
    atoms.multiple = XInternAtom (x_dpy, "MULTIPLE", False);
    atoms.native_screen_origin = XInternAtom (x_dpy, "_NATIVE_SCREEN_ORIGIN", False);
    atoms.native_window_id = XInternAtom (x_dpy, "_NATIVE_WINDOW_ID", False);
    atoms.net_active_window = XInternAtom (x_dpy, "_NET_ACTIVE_WINDOW", False);
    atoms.net_close_window = XInternAtom (x_dpy, "_NET_CLOSE_WINDOW", False);
    atoms.net_frame_extents = XInternAtom (x_dpy, "_NET_FRAME_EXTENTS", False);
    atoms.net_moveresize_window = XInternAtom (x_dpy, "_NET_MOVERESIZE_WINDOW", False);
    atoms.net_request_frame_extents = XInternAtom (x_dpy, "_NET_REQUEST_FRAME_EXTENTS", False);
    atoms.net_restack_window = XInternAtom (x_dpy, "_NET_RESTACK_WINDOW", False);
    atoms.net_wm_action_above = XInternAtom (x_dpy, "_NET_WM_ACTION_ABOVE", False);
    atoms.net_wm_action_below = XInternAtom (x_dpy, "_NET_WM_ACTION_BELOW", False);
    atoms.net_wm_action_close = XInternAtom (x_dpy, "_NET_WM_ACTION_CLOSE", False);
    atoms.net_wm_action_fullscreen = XInternAtom (x_dpy, "_NET_WM_ACTION_FULLSCREEN", False);
    atoms.net_wm_action_maximize_horz = XInternAtom (x_dpy, "_NET_WM_ACTION_MAXIMIZE_HORZ", False);
    atoms.net_wm_action_maximize_vert = XInternAtom (x_dpy, "_NET_WM_ACTION_MAXIMIZE_VERT", False);
    atoms.net_wm_action_minimize = XInternAtom (x_dpy, "_NET_WM_ACTION_MINIMIZE", False);
    atoms.net_wm_action_move = XInternAtom (x_dpy, "_NET_WM_ACTION_MOVE", False);
    atoms.net_wm_action_resize = XInternAtom (x_dpy, "_NET_WM_ACTION_RESIZE", False);
    atoms.net_wm_action_shade = XInternAtom (x_dpy, "_NET_WM_ACTION_SHADE", False);
    atoms.net_wm_allowed_actions = XInternAtom (x_dpy, "_NET_WM_ALLOWED_ACTIONS", False);
    atoms.net_wm_icon = XInternAtom (x_dpy, "_NET_WM_ICON", False);
    atoms.net_wm_icon_name = XInternAtom (x_dpy, "_NET_WM_ICON_NAME", False);
    atoms.net_wm_moveresize = XInternAtom (x_dpy, "_NET_WM_MOVERESIZE", False);
    atoms.net_wm_name = XInternAtom (x_dpy, "_NET_WM_NAME", False);
    atoms.net_wm_pid = XInternAtom (x_dpy, "_NET_WM_PID", False);
    atoms.net_wm_ping = XInternAtom (x_dpy, "_NET_WM_PING", False);
    atoms.net_wm_state = XInternAtom (x_dpy, "_NET_WM_STATE", False);
    atoms.net_wm_state_above = XInternAtom (x_dpy, "_NET_WM_STATE_ABOVE", False);
    atoms.net_wm_state_below = XInternAtom (x_dpy, "_NET_WM_STATE_BELOW", False);
    atoms.net_wm_state_demands_attention = XInternAtom (x_dpy, "_NET_WM_STATE_DEMANDS_ATTENTION", False);
    atoms.net_wm_state_focused = XInternAtom (x_dpy, "_NET_WM_STATE_FOCUSED", False);
    atoms.net_wm_state_fullscreen = XInternAtom (x_dpy, "_NET_WM_STATE_FULLSCREEN", False);
    atoms.net_wm_state_hidden = XInternAtom (x_dpy, "_NET_WM_STATE_HIDDEN", False);
    atoms.net_wm_state_maximized_horz = XInternAtom (x_dpy, "_NET_WM_STATE_MAXIMIZED_HORZ", False);
    atoms.net_wm_state_maximized_vert = XInternAtom (x_dpy, "_NET_WM_STATE_MAXIMIZED_VERT", False);
    atoms.net_wm_state_modal = XInternAtom (x_dpy, "_NET_WM_STATE_MODAL", False);
    atoms.net_wm_state_shaded = XInternAtom (x_dpy, "_NET_WM_STATE_SHADED", False);
    atoms.net_wm_state_skip_pager = XInternAtom (x_dpy, "_NET_WM_STATE_SKIP_PAGER", False);
    atoms.net_wm_state_skip_taskbar = XInternAtom (x_dpy, "_NET_WM_STATE_SKIP_TASKBAR", False);
    atoms.net_wm_state_sticky = XInternAtom (x_dpy, "_NET_WM_STATE_STICKY", False);
    atoms.net_wm_sync_request = XInternAtom (x_dpy, "_NET_WM_SYNC_REQUEST", False);
    atoms.net_wm_sync_request_counter = XInternAtom (x_dpy, "_NET_WM_SYNC_REQUEST_COUNTER", False);
    atoms.net_wm_user_time = XInternAtom (x_dpy, "_NET_WM_USER_TIME", False);
    atoms.net_wm_user_time_window = XInternAtom (x_dpy, "_NET_WM_USER_TIME_WINDOW", False);
    atoms.net_wm_visible_icon_name = XInternAtom (x_dpy, "_NET_WM_VISIBLE_ICON_NAME", False);
    atoms.net_wm_visible_name = XInternAtom (x_dpy, "_NET_WM_VISIBLE_NAME", False);
    atoms.net_wm_window_type = XInternAtom (x_dpy, "_NET_WM_WINDOW_TYPE", False);
    atoms.net_wm_window_type_combo = XInternAtom (x_dpy, "_NET_WM_WINDOW_TYPE_COMBO", False);
    atoms.net_wm_window_type_desktop = XInternAtom (x_dpy, "_NET_WM_WINDOW_TYPE_DESKTOP", False);
    atoms.net_wm_window_type_dialog = XInternAtom (x_dpy, "_NET_WM_WINDOW_TYPE_DIALOG", False);
    atoms.net_wm_window_type_dock = XInternAtom (x_dpy, "_NET_WM_WINDOW_TYPE_DOCK", False);
    atoms.net_wm_window_type_dnd = XInternAtom (x_dpy, "_NET_WM_WINDOW_TYPE_DND", False);
    atoms.net_wm_window_type_dropdown_menu = XInternAtom (x_dpy, "_NET_WM_WINDOW_TYPE_DROPDOWN_MENU", False);
    atoms.net_wm_window_type_menu = XInternAtom (x_dpy, "_NET_WM_WINDOW_TYPE_MENU", False);
    atoms.net_wm_window_type_normal = XInternAtom (x_dpy, "_NET_WM_WINDOW_TYPE_NORMAL", False);
    atoms.net_wm_window_type_notification = XInternAtom (x_dpy, "_NET_WM_WINDOW_TYPE_NOTIFICATION", False);
    atoms.net_wm_window_type_popup_menu = XInternAtom (x_dpy, "_NET_WM_WINDOW_TYPE_POPUP_MENU", False);
    atoms.net_wm_window_type_splash = XInternAtom (x_dpy, "_NET_WM_WINDOW_TYPE_SPLASH", False);
    atoms.net_wm_window_type_tooltip = XInternAtom (x_dpy, "_NET_WM_WINDOW_TYPE_TOOLTIP", False);
    atoms.net_wm_window_type_toolbar = XInternAtom (x_dpy, "_NET_WM_WINDOW_TYPE_TOOLBAR", False);
    atoms.net_wm_window_type_utility = XInternAtom (x_dpy, "_NET_WM_WINDOW_TYPE_UTILITY", False);
    atoms.primary = XInternAtom (x_dpy, "PRIMARY", False);;
    atoms.targets = XInternAtom (x_dpy, "STRING", False);
    atoms.targets = XInternAtom (x_dpy, "TARGETS", False);
    atoms.text = XInternAtom (x_dpy, "TEXT", False);
    atoms.utf8_string = XInternAtom (x_dpy, "UTF8_STRING", False);
    atoms.wm_change_state = XInternAtom (x_dpy, "WM_CHANGE_STATE", False);
    atoms.wm_client_machine = XInternAtom (x_dpy, "WM_CLIENT_MACHINE", False);
    atoms.wm_colormap_windows = XInternAtom (x_dpy, "WM_COLORMAP_WINDOWS", False);
    atoms.wm_delete_window = XInternAtom (x_dpy, "WM_DELETE_WINDOW", False);
    atoms.wm_hints = XInternAtom (x_dpy, "WM_HINTS", False);
    atoms.wm_icon_name = XInternAtom (x_dpy, "WM_ICON_NAME", False);
    atoms.wm_name = XInternAtom (x_dpy, "WM_NAME", False);
    atoms.wm_normal_hints = XInternAtom (x_dpy, "WM_NORMAL_HINTS", False);
    atoms.wm_protocols = XInternAtom (x_dpy, "WM_PROTOCOLS", False);
    atoms.wm_state = XInternAtom (x_dpy, "WM_STATE", False);
    atoms.wm_take_focus = XInternAtom (x_dpy, "WM_TAKE_FOCUS", False);
    atoms.wm_transient_for = XInternAtom (x_dpy, "WM_TRANSIENT_FOR", False);

    if (!XShapeQueryExtension (x_dpy, &x_shape_event_base,
                               &x_shape_error_base))
    {
        qwm_log_error("can't open SHAPE server extension");
        exit(EXIT_FAILURE);
    }

    if (!XAppleWMQueryExtension (x_dpy, &x_apple_wm_event_base,
                                 &x_apple_wm_error_base))
    {
        qwm_log_error("can't open AppleWM server extension");
        exit(EXIT_FAILURE);
    }

    XineramaQueryExtension (x_dpy, &x_xinerama_event_base,
                            &x_xinerama_error_base);

    /* Without X-Resource 1.2, quartz-wm cannot get the PID of a client connection. */
    xres_client_ids = XResQueryExtension (x_dpy, &xres_event_base, &xres_error_base)
                      && XResQueryVersion (x_dpy, &xres_major, &xres_minor)
                      && (xres_major > 1 || (xres_major == 1 && xres_minor >= 2));

    /* Without SYNC, quartz-wm cannot wait for a client to draw during a resize. */
    x_sync_supported = XSyncQueryExtension (x_dpy, &x_sync_event_base, &x_sync_error_base)
                       && XSyncInitialize (x_dpy, &sync_major, &sync_minor)
                       && sync_major >= 3;

    x_update_meta_modifier ();

    have_applewm_version = XAppleWMQueryVersion(x_dpy, &AppleWMMajorVersion, &AppleWMMinorVersion,
                                                &AppleWMPatchVersion);

    /* We do this with dlsym() to help support Codeweavers' wine which may
     * override libAppleWM with an older version of the library
     */
    _XAppleWMSendPSN = dlsym(RTLD_DEFAULT, "XAppleWMSendPSN");
    _XAppleWMAttachTransient = dlsym(RTLD_DEFAULT, "XAppleWMAttachTransient");

    BOOL have_applewm_1_5 = have_applewm_version &&
        (AppleWMMajorVersion > 1 || (AppleWMMajorVersion == 1 && AppleWMMinorVersion >= 5));
    frame_icon_supported = have_applewm_1_5;
    force_quit_supported = have_applewm_1_5;
    user_attention_supported = have_applewm_1_5;

    /* Let the server know our Canonical PSN */
    if(_XAppleWMSendPSN)
        _XAppleWMSendPSN(x_dpy);

    applewm_mask = AppleWMActivationNotifyMask | AppleWMControllerNotifyMask;

    XAppleWMSelectInput (x_dpy, applewm_mask);
    XSync (x_dpy, False);
    XSetErrorHandler (x_init_error_handler);

    for (i = 0; i < ScreenCount (x_dpy); i++) {
        x_screen *s = [[x_screen alloc] init_with_screen_id:i];
        if(s == nil) {
            qwm_log_error("Memory allocation error");
            exit(EXIT_FAILURE);
        }

        screen_list = x_list_prepend (screen_list, s);
    }

    XSync (x_dpy, False);
    XSetErrorHandler (x_error_handler);

    /* Let X11 quit without dialog box confirmation until we have a window */
    XAppleWMSetCanQuit (x_dpy, True);

    for (node = screen_list; node != NULL; node = node->next) {
        x_screen *s = node->data;
        [s adopt_windows];
    }

    x_input_register ();
    x_input_run ();
}

_X_NORETURN
void x_shutdown (void) {
    x_list *node;

    for (node = screen_list; node != NULL; node = node->next) {
        x_screen *s = node->data;
        [s unadopt_windows];
    }

    /* Leave focus in a usable state. */
    XSetInputFocus (x_dpy, PointerRoot, RevertToPointerRoot, CurrentTime);

    /* Reenable can-quit dialog */
    XAppleWMSetCanQuit (x_dpy, False);

    XCloseDisplay (x_dpy);
    x_dpy = NULL;
    exit(EXIT_SUCCESS);
}

_X_NORETURN
static void x_error_shutdown (void) {
    x_list *node;

    for (node = screen_list; node != NULL; node = node->next) {
        x_screen *s = node->data;
        [s error_shutdown];
    }
    exit(EXIT_FAILURE);
}

Time
x_current_timestamp (void)
{
    /* FIXME: may want to fetch a timestamp from the server.. */

    return CurrentTime;
}


/* Window menu management */

static x_list *window_menu;

/* Snapshot of window_menu items shared by menu updates, check-mark updates, and activation
 * so all three agree on item indices.
 */
struct window_menu_items {
    int count;                  /* windows in window_menu */
    unsigned char *named;       /* one entry per window, nonzero for a window with an item */
    int nitems;
    const char **items;         /* each item truncated to QWM_MENU_ITEM_MAX_BYTES, NUL-terminated */
    char *shortcuts;
    char *text;
};

static void
window_menu_items_free (struct window_menu_items *m)
{
    free (m->named);
    free (m->items);
    free (m->shortcuts);
    free (m->text);
    memset (m, 0, sizeof *m);
}

/* Return NO on allocation failure. When WITH_ITEMS is YES, also populate the item buffers and log overflow. */
static BOOL
window_menu_items_build (struct window_menu_items *m, BOOL with_items)
{
    const char **texts = NULL;
    long *len = NULL;
    size_t total = 0;
    char *p;
    x_list *node;
    int n, i, k, named_count = 0;

    memset (m, 0, sizeof *m);

    n = x_list_length (window_menu);
    if (n <= 0)
        return YES;

    texts = malloc (n * sizeof *texts);
    len = malloc (n * sizeof *len);
    m->named = malloc (n);
    if (texts == NULL || len == NULL || m->named == NULL)
        goto fail;

    for (i = 0, node = window_menu; node != NULL; node = node->next, i++)
    {
        x_window *w = node->data;
        NSString *title = [w menu_title];

        texts[i] = NULL;
        len[i] = -1;
        if (title == nil)
            continue;

        texts[i] = [title UTF8String];
        len[i] = (long) strlen (texts[i]);
        if (len[i] > QWM_MENU_ITEM_MAX_BYTES)
            len[i] = MAX (0, qwm_utf8_text_len (texts[i], QWM_MENU_ITEM_MAX_BYTES, 1));
        named_count++;
    }

    m->nitems = qwm_menu_fit (len, n, QWM_MENU_REQUEST_MAX_BYTES, m->named);
    if (with_items && m->nitems < named_count)
        qwm_log_warning ("window menu full: %d windows left out", named_count - m->nitems);

    if (with_items && m->nitems > 0)
    {
        for (i = 0; i < n; i++)
            if (m->named[i])
                total += len[i] + 1;

        m->items = malloc (m->nitems * sizeof *m->items);
        m->shortcuts = malloc (m->nitems);
        m->text = malloc (total);
        if (m->items == NULL || m->shortcuts == NULL || m->text == NULL)
            goto fail;

        /* libAppleWM measures each item with strlen (). */
        p = m->text;
        for (i = 0, k = 0, node = window_menu; node != NULL; node = node->next, i++)
        {
            x_window *w = node->data;

            if (!m->named[i])
                continue;

            memcpy (p, texts[i], len[i]);
            p[len[i]] = '\0';
            m->items[k] = p;
            m->shortcuts[k] = w->_shortcut_index;
            p += len[i] + 1;
            k++;
        }
    }

    m->count = n;
    free (texts);
    free (len);
    return YES;

fail:
    free (texts);
    free (len);
    window_menu_items_free (m);
    return NO;
}

static void
window_menu_set_check (const struct window_menu_items *m)
{
    int pos, item = -1;

    if (_is_active && m->count > 0)
    {
        pos = x_list_length (x_list_find (window_menu, _active_window));
        if (pos > 0)
            item = qwm_menu_item_index (m->named, m->count, m->count - pos);
    }

    XAppleWMSetWindowMenuCheck (x_dpy, item);
}

static void
x_update_window_menu_focused (void)
{
    struct window_menu_items m;

    /* Keep the previous check mark rather than clearing it. */
    if (!window_menu_items_build (&m, NO))
        return;

    window_menu_set_check (&m);
    window_menu_items_free (&m);
}

static void
x_update_window_menu (void)
{
    struct window_menu_items m;
    int i;

    /* Keep the previous menu rather than sending an empty one. */
    if (!window_menu_items_build (&m, YES))
        return;

    for (i = 0; i < m.nitems; i++)
        DB("window menu item %d: %s", i, m.items[i]);

    XAppleWMSetWindowMenuWithShortcuts (x_dpy, m.nitems, m.items, m.shortcuts);
    window_menu_set_check (&m);

    window_menu_items_free (&m);
}

void
x_update_window_in_menu (id w)
{
    if (x_list_find (window_menu, w))
    {
        x_update_window_menu ();
    }
}

void
x_add_window_to_menu (id w)
{
    if (!x_list_find (window_menu, w))
    {
        window_menu = x_list_append (window_menu, [w retain]);
    }

    x_update_window_menu ();
}

void
x_remove_window_from_menu (id w)
{
    if (x_list_find (window_menu, w))
    {
        window_menu = x_list_remove (window_menu, w);
        [w release];
        x_update_window_menu ();
    }
}

void
x_activate_window_in_menu (int n, Time timestamp)
{
    struct window_menu_items m;
    x_list *node;
    x_window *w;
    int position;

    if (!window_menu_items_build (&m, NO))
        return;
    position = qwm_menu_item_position (m.named, m.count, n);
    window_menu_items_free (&m);

    if (position < 0)
        return;

    node = x_list_nth (window_menu, position);
    if (node != nil)
    {
        w = node->data;
        [w activate:timestamp];
    }
}

/* User attention */

/* X11.app owns the Dock tile, so it needs one level for all windows. The serial counts new asks, so that a second
 * window at the same level bounces the icon again.
 */
static unsigned long attention_serial;

static unsigned int
applewm_attention_level (int level)
{
    switch (level)
    {
    case QWM_ATTENTION_CRITICAL:
        return AppleWMAttentionCritical;
    case QWM_ATTENTION_INFORMATIONAL:
        return AppleWMAttentionInformational;
    default:
        return AppleWMAttentionNone;
    }
}

void
x_attention_asked (void)
{
    attention_serial++;
}

void
x_update_user_attention (void)
{
    static qwm_attention_level published_level = QWM_ATTENTION_NONE;
    static unsigned long published_serial;
    qwm_attention_level level = QWM_ATTENTION_NONE;
    int to_send;
    x_list *s_node, *w_node;

    if (!user_attention_supported)
        return;

    for (s_node = screen_list; s_node != NULL; s_node = s_node->next)
    {
        x_screen *s = s_node->data;

        for (w_node = s->_window_list; w_node != NULL; w_node = w_node->next)
        {
            x_window *w = w_node->data;

            if (!w->_removed)
            {
                qwm_attention_level w_level = [w published_attention_level];

                if (w_level > level)
                    level = w_level;
            }
        }
    }

    to_send = qwm_attention_level_to_send (level, published_level, attention_serial != published_serial);
    published_level = level;
    published_serial = attention_serial;
    if (to_send < 0)
        return;

    /* The server ends the request when quartz-wm closes its connection, so a crash cannot leave a request behind. */
    DB("user attention level %d", to_send);
    XAppleWMSetUserAttention (x_dpy, applewm_attention_level (to_send));
}


/* Finding things */

id
x_get_screen (Screen *xs)
{
    x_list *node;

    for (node = screen_list; node != NULL; node = node->next)
    {
        x_screen *s = node->data;

        if (s->_screen == xs)
            return s;
    }

    return nil;
}

id
x_get_screen_with_root (Window xwindow_id)
{
    x_list *node;

    for (node = screen_list; node != NULL; node = node->next)
    {
        x_screen *s = node->data;

        if (s->_root == xwindow_id)
            return s;
    }

    return nil;
}

id
x_get_window (Window xwindow_id)
{
    x_list *node;

    for (node = screen_list; node != NULL; node = node->next)
    {
        x_screen *s = node->data;
        x_window *w;

        w = [s get_window:xwindow_id];
        if (w != nil)
            return w;
    }

    return nil;
}

id
x_get_window_by_osx_id (xp_native_window_id osxwindow_id)
{
    x_list *node;

    for (node = screen_list; node != NULL; node = node->next)
    {
        x_screen *s = node->data;
        x_window *w;

        w = [s get_window_by_osx_id:osxwindow_id];
        if (w != nil)
            return w;
    }

    return nil;
}

id
x_get_active_window (void)
{
    if (_active_window != nil && _active_window->_deleted)
    {
        [_active_window release];
        _active_window = nil;
    }

    return _active_window;
}

void
x_set_active_window (id w)
{
    if (_active_window == w)
        return;

    /* When X11 becomes inactive, we unfocus the active window.. but we
     want to remember which window was focused for later reactivation */

    if (!_is_active && w == nil)
        return;

    if (_active_window != nil)
    {
        if (_is_active)
            [_active_window set_is_active:NO];

        [_active_window release];
        _active_window = nil;
    }

    if (w != nil)
    {
        _active_window = [w retain];

        if (_is_active)
            [_active_window set_is_active:YES];

        x_update_window_menu_focused ();
    }
}

BOOL
x_get_is_active (void)
{
    return _is_active;
}

void
x_set_is_active (BOOL state)
{
    x_window *active;

    if (_is_active == state)
        return;

    active = x_get_active_window ();
    if (active != nil)
    {
        if (!state)
        {
            [active set_is_active:state];
            XSetInputFocus (x_dpy, None, RevertToNone, CurrentTime);
        }
        else
        {
            /* Don't redraw the window immediately, the activation
             may have been caused by clicking on a non-focused
             window, in which case we don't want the previously
             focused window to be drawn active then inactive. */

            [NSTimer scheduledTimerWithTimeInterval:0.1
                                             target:active selector:@selector (update_state:)
                                           userInfo:nil repeats:NO];
        }
    }

    _is_active = state;

    x_update_window_menu_focused ();
}


/* Focus-stealing prevention */

/* One reference for all windows: EWMH gives each window a user time, but focus moves between clients. */
static struct qwm_user_time user_time;

void
x_note_user_time (Time t)
{
    /* Time is wider than the 32-bit server time. */
    qwm_user_time_note (&user_time, (uint32_t) t);
}

const struct qwm_user_time *
x_get_user_time (void)
{
    return &user_time;
}

void
x_note_inactive_time (Time t)
{
    qwm_user_time_set_inactive (&user_time, (uint32_t) t);
}

/* GTK copies the time of a WM_TAKE_FOCUS to _NET_WM_USER_TIME, and the value outlives an unmap. So a 0 on a window
 * in this ring is quartz-wm's own CurrentTime, not a request of the client.
 */
static struct qwm_id_ring take_focus_zero;

void
x_note_take_focus_zero (Window xwindow_id)
{
    qwm_id_ring_note (&take_focus_zero, xwindow_id);
}

BOOL
x_took_focus_zero (Window xwindow_id)
{
    return qwm_id_ring_has (&take_focus_zero, xwindow_id);
}

void
x_forget_take_focus_zero (Window xwindow_id)
{
    qwm_id_ring_forget (&take_focus_zero, xwindow_id);
}

BOOL
x_is_wm_owned_window (Window xwindow_id)
{
    x_list *node;

    if (x_get_screen_with_root (xwindow_id) != nil || x_get_window (xwindow_id) != nil)
        return YES;

    for (node = screen_list; node != NULL; node = node->next)
    {
        x_screen *s = node->data;

        if (s->_net_wm_window == xwindow_id || [s owns_selection_window:xwindow_id])
            return YES;
    }

    return NO;
}

static BOOL
x_user_time_window_in_use (Window xwindow_id)
{
    x_list *s_node, *w_node;

    for (s_node = screen_list; s_node != NULL; s_node = s_node->next)
    {
        x_screen *s = s_node->data;

        for (w_node = s->_window_list; w_node != NULL; w_node = w_node->next)
        {
            x_window *w = w_node->data;

            if (!w->_removed && w->_user_time_window == xwindow_id)
                return YES;
        }
    }

    return NO;
}

void
x_release_user_time_window (Window xwindow_id)
{
    /* Several toplevels of one client can share one user-time window. The client can also reuse the id of a
     * destroyed window for a window that quartz-wm manages.
     */
    if (x_user_time_window_in_use (xwindow_id) || x_is_wm_owned_window (xwindow_id))
        return;

    XSelectInput (x_dpy, xwindow_id, NoEventMask);
}

void
x_forget_user_time_window (Window xwindow_id)
{
    x_list *s_node, *w_node;

    /* The window is gone, so this sends no request. */
    for (s_node = screen_list; s_node != NULL; s_node = s_node->next)
    {
        x_screen *s = s_node->data;

        for (w_node = s->_window_list; w_node != NULL; w_node = w_node->next)
        {
            x_window *w = w_node->data;

            if (w->_user_time_window == xwindow_id)
                w->_user_time_window = None;
        }
    }
}

void
x_note_window_user_time (Window xwindow_id, Time event_time)
{
    long data;

    if (x_get_property_head (xwindow_id, atoms.net_wm_user_time, &data, 1, 1) != 1)
        return;

    qwm_user_time_note_reported (&user_time, (uint32_t) data, (uint32_t) event_time);
    DB("window 0x%lx user time %u event %u reference %u", xwindow_id, (uint32_t) data, (uint32_t) event_time,
       user_time.last);
}

void
x_bring_one_to_front (Time timestamp)
{
    x_window *w = x_get_active_window ();

    if (w != nil)
    {
        [w activate:timestamp];
    }
}

void
x_bring_all_to_front (Time timestamp __unused)
{
    x_list *node;

    for (node = screen_list; node != NULL; node = node->next)
    {
        x_screen *s = node->data;

        [s raise_all];
    }
}

void
x_hide_all (Time timestamp __unused)
{
    x_list *node;

    for (node = screen_list; node != NULL; node = node->next)
    {
        x_screen *s = node->data;

        [s hide_all];
    }
}

void
x_show_all (Time timestamp, BOOL minimized)
{
    x_list *node;

    for (node = screen_list; node != NULL; node = node->next)
    {
        x_screen *s = node->data;

        [s show_all:minimized];
        [s focus_topmost:timestamp];
    }
}

/* As AppKit does for its own windows: if the user reopens the application and no window is visible, restore the
 * window that was minimized last. Only windows in the Window menu count, so a dock, desktop or utility window does not
 * block the restore.
 */
void
x_reopen_application (Time timestamp)
{
    x_window *last = nil;
    x_list *s_node, *w_node;

    for (s_node = screen_list; s_node != NULL; s_node = s_node->next)
    {
        x_screen *s = s_node->data;

        for (w_node = s->_window_list; w_node != NULL; w_node = w_node->next)
        {
            x_window *w = w_node->data;

            if (w->_removed || w->_collapsed_with_parent || ![w is_in_window_menu])
                continue;

            if (!w->_minimized)
                return;

            /* A window in its minimize animation is the one minimized last, and it cannot restore until the animation
             * ends.
             */
            if ([w is_animating])
                return;

            if (last == nil || w->_minimize_serial > last->_minimize_serial)
                last = w;
        }
    }

    if (last != nil)
    {
        XAppleWMSetFrontProcess (x_dpy);
        [last activate:timestamp];
    }
}

/* wm_auto_quit support */
CFRunLoopTimerRef auto_quit_timer = NULL;

/* Cancel the auto-quit timer */
static void cancel_auto_quit(void) {
    if(auto_quit_timer) {
        if(CFRunLoopTimerIsValid(auto_quit_timer)) {
            CFRunLoopTimerInvalidate(auto_quit_timer);
        }
        CFRelease(auto_quit_timer);
        auto_quit_timer = NULL;
    }
}

/* Shutdown now */
static void auto_quit_callback(CFRunLoopTimerRef timer __attribute__((unused)), void *info __attribute__((unused))) {
    if(_window_count == 0) {
        x_shutdown();
    } else {
        cancel_auto_quit();
    }
}

/* Start the auto-quit timer */
static void start_auto_quit(void) {
    CFAbsoluteTime fireDate;

    /* If we have a negative or zero timeout, just quit now */
    if(auto_quit_timeout <= 0) {
        x_shutdown();
    }

    if(auto_quit_timer) {
        cancel_auto_quit();
    }

    /* Now */
    fireDate = CFAbsoluteTimeGetCurrent();
    fireDate += (double)auto_quit_timeout;

    auto_quit_timer = CFRunLoopTimerCreate(kCFAllocatorDefault, fireDate, 0, 0, 0, auto_quit_callback, NULL);

    if(auto_quit_timer) {
        CFRunLoopAddTimer(CFRunLoopGetCurrent(), auto_quit_timer, kCFRunLoopCommonModes);
    } else {
        qwm_log_warning("couldn't create a shutdown timer, quitting now.");
        x_shutdown();
    }
}

void
x_change_window_count (int delta)
{
    BOOL old_state, new_state;


    old_state = _window_count == 0;

    _window_count += delta;

    new_state = _window_count == 0;

    if (new_state != old_state) {
        XAppleWMSetCanQuit (x_dpy, new_state);

        if (auto_quit) {
            if(new_state) {
                start_auto_quit();
            } else {
                cancel_auto_quit();
            }
        }
    }
}

#ifdef CHECK_WINDOWS
void
x_check_windows (void)
{
    x_list *node;

    for (node = screen_list; node != NULL; node = node->next)
    {
        x_screen *s = node->data;

        [s check_window_lists];
    }
}
#endif


/* Window shortcut management */

static unsigned int _shortcut_map;

int
x_allocate_window_shortcut (void)
{
    int i;

    for (i = 1; i < 10; i++)
    {
        if (!(_shortcut_map & (1 << i)))
        {
            _shortcut_map |= (1 << i);
            return i;
        }
    }

    return 0;
}

void
x_release_window_shortcut (int x)
{
    _shortcut_map = _shortcut_map & ~(1 << x);
}

/* Preferences */

BOOL prefs_reload = NO;
static BOOL do_shutdown = NO;

static BOOL prefs_get_bool (CFStringRef key, BOOL def) {
    int ret;
    Boolean ok;

    ret = CFPreferencesGetAppBooleanValue (key, app_prefs_domain_cfstr, &ok);

    return ok ? (BOOL) ret : def;
}

static int prefs_get_int (CFStringRef key, int def) {
    CFIndex ret;
    Boolean ok;

    ret = CFPreferencesGetAppIntegerValue (key, app_prefs_domain_cfstr, &ok);

    if (!ok)
        return def;
    return ret > INT_MAX ? INT_MAX : ret < INT_MIN ? INT_MIN : (int) ret;
}

static inline void prefs_read(void) {
    CFPreferencesAppSynchronize(app_prefs_domain_cfstr);
    focus_follows_mouse = prefs_get_bool (CFSTR (PREFS_FFM), focus_follows_mouse);
    focus_on_new_window = prefs_get_bool (CFSTR (PREFS_FOCUS_ON_NEW_WINDOW), focus_on_new_window);
    focus_click_through = prefs_get_bool (CFSTR (PREFS_CLICK_THROUGH), focus_click_through);
    limit_window_size   = prefs_get_bool (CFSTR (PREFS_LIMIT_SIZE), limit_window_size);
    window_shading      = prefs_get_bool (CFSTR (PREFS_WINDOW_SHADING), window_shading);
    rootless            = prefs_get_bool (CFSTR (PREFS_ROOTLESS), rootless);
    auto_quit           = prefs_get_bool (CFSTR (PREFS_AUTO_QUIT), auto_quit);
    auto_quit_timeout   = prefs_get_int (CFSTR (PREFS_AUTO_QUIT_TIMEOUT), auto_quit_timeout);
    ping_timeout        = prefs_get_int (CFSTR (PREFS_PING_TIMEOUT), ping_timeout);
    if (ping_timeout < 0)
        ping_timeout = 0;
    else if (ping_timeout > 60)
        ping_timeout = 60;
    sync_request_timeout_ms = prefs_get_int (CFSTR (PREFS_SYNC_REQUEST_TIMEOUT_MS), sync_request_timeout_ms);
    if (sync_request_timeout_ms < 0)
        sync_request_timeout_ms = 0;
    else if (sync_request_timeout_ms > 1000)
        sync_request_timeout_ms = 1000;
    force_quit_hung     = prefs_get_bool (CFSTR (PREFS_FORCE_QUIT_HUNG), force_quit_hung);
    urgency_critical    = prefs_get_bool (CFSTR (PREFS_URGENCY_CRITICAL), urgency_critical);
    dock_icon_name      = prefs_get_bool (CFSTR (PREFS_DOCK_ICON_NAME), dock_icon_name);
    minimize_on_double_click = prefs_get_bool (CFSTR(PREFS_MINIMIZE_ON_DOUBLE_CLICK), minimize_on_double_click);
    show_shortcut       = prefs_get_bool (CFSTR (PREFS_SHOW_SHORTCUT), show_shortcut);
    enable_key_equivalents = prefs_get_bool (CFSTR (PREFS_ENABLE_KEY_EQUIVALENTS), enable_key_equivalents);
}

static void signal_handler_cb(CFRunLoopObserverRef observer __unused,
                              CFRunLoopActivity activity __unused, void *info __unused) {

    if(do_shutdown)
        x_shutdown();

    if(prefs_reload) {
        x_list *s_node, *w_node;
        x_window *w;
        x_screen *s;

        prefs_reload = NO;
        prefs_read();

        if (!force_quit_hung || ping_timeout == 0)
            qwm_force_quit_cancel_all ();

        /* We need to update the click_through/shading policy on our windows */
        for (s_node = screen_list; s_node != NULL; s_node = s_node->next) {
            s = s_node->data;
            for(w_node = s->_window_list; w_node != NULL; w_node = w_node->next) {
                w = w_node->data;
                if (ping_timeout == 0)
                {
                    BOOL was_not_responding = w->_ping.not_responding;

                    [w cancel_ping];
                    if (was_not_responding)
                    {
                        [w decorate];
                        x_update_window_in_menu (w);
                    }
                }
                if(w->_shadable) {
                    if(!window_shading)
                        [w do_unshade:CurrentTime];
                    [w update_net_wm_action_property];
                }

                [w decorate];
                [w refresh_attention_level];
                [w update_visible_names];
            }
        }
        x_update_user_attention ();
        XFlush (x_dpy);
    }
}

static void signal_handler_cb_init(void) {
    CFRunLoopObserverContext context = {0};
    CFRunLoopObserverRef ref;

    ref = CFRunLoopObserverCreate(kCFAllocatorDefault, kCFRunLoopBeforeWaiting,
                                  true, 0, signal_handler_cb, &context);

    CFRunLoopAddObserver(CFRunLoopGetCurrent(), ref, kCFRunLoopDefaultMode);
}

static void appearance_pref_changed_cb(CFNotificationCenterRef center __unused,
                void *observer __unused, CFStringRef name __unused,
                const void *object __unused, CFDictionaryRef userInfo __unused)
{
    prefs_read();
}


/* Startup */

static void signal_handler (int sig) {
    switch(sig) {
        case SIGHUP:
            prefs_reload = YES;
            break;
        default:
            do_shutdown = YES;
            break;
    }
}

int main (int argc, const char *argv[]) {
    NSAutoreleasePool *pool;
    int i;
    const char *s;

    pool = [[NSAutoreleasePool alloc] init];

    if((s = getenv("X11_PREFS_DOMAIN")))
        app_prefs_domain = s;

    for (i = 1; i < argc; i++)
    {
        if (strcmp (argv[i], "--version") == 0) {
            printf("%s\n", VERSION);
            return 0;
        } else if(strcmp (argv[i], "--prefs-domain") == 0 && i+1 < argc) {
            app_prefs_domain = argv[++i];
        } else if(strcmp (argv[i], "--display") == 0 && i+1 < argc) {
            setenv("DISPLAY", argv[++i], 1);
        } else if(strcmp (argv[i], "-display") == 0 && i+1 < argc) {
            setenv("DISPLAY", argv[++i], 1);
        } else if (strcmp (argv[i], "--synchronous") == 0) {
            _Xdebug = 1;
        } else if (strcmp (argv[i], "--help") == 0) {
            printf("usage: quartz-wm OPTIONS\n"
                   "Aqua window manager for X11.\n\n"
                   "--version                 Print the version string\n"
                   "--prefs-domain <domain>   Change the domain used for reading preferences\n"
                   "                          (default: %s)\n", app_prefs_domain);
            return 0;
        } else {
            fprintf(stderr, "usage: quartz-wm OPTIONS...\n"
                    "Try 'quartz-wm --help' for more information.\n");
            return 1;
        }
    }

    app_prefs_domain_cfstr = CFStringCreateWithCString(NULL, app_prefs_domain, kCFStringEncodingUTF8);

    prefs_read();

    qwm_log_init(app_prefs_domain);

    signal_handler_cb_init();
    CFNotificationCenterAddObserver(CFNotificationCenterGetDistributedCenter(),
        NULL, appearance_pref_changed_cb, CFSTR("AppleNoRedisplayAppearancePreferenceChanged"),
        NULL, CFNotificationSuspensionBehaviorDeliverImmediately);
    qwm_dock_event_set_handler(dock_event_handler);
    qwm_dock_init(0);
    x_init ();

    signal (SIGINT, signal_handler);
    signal (SIGTERM, signal_handler);
    signal (SIGHUP, signal_handler);
    signal (SIGPIPE, SIG_IGN);

    while (1) {
        NS_DURING
        CFRunLoopRun ();
        NS_HANDLER
        NSString *str = [NSString stringWithFormat:@"%@ - %@",
                         [localException name], [localException reason]];
        qwm_log_error("caught exception: %s", [str UTF8String]);
        NS_ENDHANDLER
    }

    return 0;
}

// for atom in $(grep XInternAtom main.m | grep \" | cut -f2 -d\" | sort -u); do printf "    if(atom == atoms.$(echo ${atom} | sed 's/^_//' | tr [:upper:] [:lower:]))\n        return \"${atom}\";\n"; done
const char *str_for_atom(Atom atom) {
    if(atom == atoms.atom)
        return "ATOM";
    if(atom == atoms.clipboard)
        return "CLIPBOARD";
    if(atom == atoms.cstring)
        return "CSTRING";
    if(atom == atoms.multiple)
        return "MULTIPLE";
    if(atom == atoms.primary)
        return "PRIMARY";
    if(atom == atoms.string)
        return "STRING";
    if(atom == atoms.targets)
        return "TARGETS";
    if(atom == atoms.text)
        return "TEXT";
    if(atom == atoms.utf8_string)
        return "UTF8_STRING";
    if(atom == atoms.wm_change_state)
        return "WM_CHANGE_STATE";
    if(atom == atoms.wm_client_machine)
        return "WM_CLIENT_MACHINE";
    if(atom == atoms.wm_colormap_windows)
        return "WM_COLORMAP_WINDOWS";
    if(atom == atoms.wm_delete_window)
        return "WM_DELETE_WINDOW";
    if(atom == atoms.wm_hints)
        return "WM_HINTS";
    if(atom == atoms.wm_icon_name)
        return "WM_ICON_NAME";
    if(atom == atoms.wm_name)
        return "WM_NAME";
    if(atom == atoms.wm_normal_hints)
        return "WM_NORMAL_HINTS";
    if(atom == atoms.wm_protocols)
        return "WM_PROTOCOLS";
    if(atom == atoms.wm_state)
        return "WM_STATE";
    if(atom == atoms.wm_take_focus)
        return "WM_TAKE_FOCUS";
    if(atom == atoms.wm_transient_for)
        return "WM_TRANSIENT_FOR";
    if(atom == atoms.apple_no_order_in)
        return "_APPLE_NO_ORDER_IN";
    if(atom == atoms.motif_wm_hints)
        return "_MOTIF_WM_HINTS";
    if(atom == atoms.native_screen_origin)
        return "_NATIVE_SCREEN_ORIGIN";
    if(atom == atoms.native_window_id)
        return "_NATIVE_WINDOW_ID";
    if(atom == atoms.net_active_window)
        return "_NET_ACTIVE_WINDOW";
    if(atom == atoms.net_close_window)
        return "_NET_CLOSE_WINDOW";
    if(atom == atoms.net_frame_extents)
        return "_NET_FRAME_EXTENTS";
    if(atom == atoms.net_moveresize_window)
        return "_NET_MOVERESIZE_WINDOW";
    if(atom == atoms.net_request_frame_extents)
        return "_NET_REQUEST_FRAME_EXTENTS";
    if(atom == atoms.net_restack_window)
        return "_NET_RESTACK_WINDOW";
    if(atom == atoms.net_wm_action_above)
        return "_NET_WM_ACTION_ABOVE";
    if(atom == atoms.net_wm_action_below)
        return "_NET_WM_ACTION_BELOW";
    if(atom == atoms.net_wm_action_close)
        return "_NET_WM_ACTION_CLOSE";
    if(atom == atoms.net_wm_action_fullscreen)
        return "_NET_WM_ACTION_FULLSCREEN";
    if(atom == atoms.net_wm_action_maximize_horz)
        return "_NET_WM_ACTION_MAXIMIZE_HORZ";
    if(atom == atoms.net_wm_action_maximize_vert)
        return "_NET_WM_ACTION_MAXIMIZE_VERT";
    if(atom == atoms.net_wm_action_minimize)
        return "_NET_WM_ACTION_MINIMIZE";
    if(atom == atoms.net_wm_action_move)
        return "_NET_WM_ACTION_MOVE";
    if(atom == atoms.net_wm_action_resize)
        return "_NET_WM_ACTION_RESIZE";
    if(atom == atoms.net_wm_action_shade)
        return "_NET_WM_ACTION_SHADE";
    if(atom == atoms.net_wm_allowed_actions)
        return "_NET_WM_ALLOWED_ACTIONS";
    if(atom == atoms.net_wm_icon)
        return "_NET_WM_ICON";
    if(atom == atoms.net_wm_icon_name)
        return "_NET_WM_ICON_NAME";
    if(atom == atoms.net_wm_moveresize)
        return "_NET_WM_MOVERESIZE";
    if(atom == atoms.net_wm_name)
        return "_NET_WM_NAME";
    if(atom == atoms.net_wm_pid)
        return "_NET_WM_PID";
    if(atom == atoms.net_wm_ping)
        return "_NET_WM_PING";
    if(atom == atoms.net_wm_state)
        return "_NET_WM_STATE";
    if(atom == atoms.net_wm_state_above)
        return "_NET_WM_STATE_ABOVE";
    if(atom == atoms.net_wm_state_below)
        return "_NET_WM_STATE_BELOW";
    if(atom == atoms.net_wm_state_demands_attention)
        return "_NET_WM_STATE_DEMANDS_ATTENTION";
    if(atom == atoms.net_wm_state_focused)
        return "_NET_WM_STATE_FOCUSED";
    if(atom == atoms.net_wm_state_fullscreen)
        return "_NET_WM_STATE_FULLSCREEN";
    if(atom == atoms.net_wm_state_hidden)
        return "_NET_WM_STATE_HIDDEN";
    if(atom == atoms.net_wm_state_maximized_horz)
        return "_NET_WM_STATE_MAXIMIZED_HORZ";
    if(atom == atoms.net_wm_state_maximized_vert)
        return "_NET_WM_STATE_MAXIMIZED_VERT";
    if(atom == atoms.net_wm_state_modal)
        return "_NET_WM_STATE_MODAL";
    if(atom == atoms.net_wm_state_shaded)
        return "_NET_WM_STATE_SHADED";
    if(atom == atoms.net_wm_state_skip_pager)
        return "_NET_WM_STATE_SKIP_PAGER";
    if(atom == atoms.net_wm_state_skip_taskbar)
        return "_NET_WM_STATE_SKIP_TASKBAR";
    if(atom == atoms.net_wm_state_sticky)
        return "_NET_WM_STATE_STICKY";
    if(atom == atoms.net_wm_sync_request)
        return "_NET_WM_SYNC_REQUEST";
    if(atom == atoms.net_wm_sync_request_counter)
        return "_NET_WM_SYNC_REQUEST_COUNTER";
    if(atom == atoms.net_wm_user_time)
        return "_NET_WM_USER_TIME";
    if(atom == atoms.net_wm_user_time_window)
        return "_NET_WM_USER_TIME_WINDOW";
    if(atom == atoms.net_wm_visible_icon_name)
        return "_NET_WM_VISIBLE_ICON_NAME";
    if(atom == atoms.net_wm_visible_name)
        return "_NET_WM_VISIBLE_NAME";
    if(atom == atoms.net_wm_window_type)
        return "_NET_WM_WINDOW_TYPE";
    if(atom == atoms.net_wm_window_type_combo)
        return "_NET_WM_WINDOW_TYPE_COMBO";
    if(atom == atoms.net_wm_window_type_desktop)
        return "_NET_WM_WINDOW_TYPE_DESKTOP";
    if(atom == atoms.net_wm_window_type_dialog)
        return "_NET_WM_WINDOW_TYPE_DIALOG";
    if(atom == atoms.net_wm_window_type_dnd)
        return "_NET_WM_WINDOW_TYPE_DND";
    if(atom == atoms.net_wm_window_type_dock)
        return "_NET_WM_WINDOW_TYPE_DOCK";
    if(atom == atoms.net_wm_window_type_dropdown_menu)
        return "_NET_WM_WINDOW_TYPE_DROPDOWN_MENU";
    if(atom == atoms.net_wm_window_type_menu)
        return "_NET_WM_WINDOW_TYPE_MENU";
    if(atom == atoms.net_wm_window_type_normal)
        return "_NET_WM_WINDOW_TYPE_NORMAL";
    if(atom == atoms.net_wm_window_type_notification)
        return "_NET_WM_WINDOW_TYPE_NOTIFICATION";
    if(atom == atoms.net_wm_window_type_popup_menu)
        return "_NET_WM_WINDOW_TYPE_POPUP_MENU";
    if(atom == atoms.net_wm_window_type_splash)
        return "_NET_WM_WINDOW_TYPE_SPLASH";
    if(atom == atoms.net_wm_window_type_toolbar)
        return "_NET_WM_WINDOW_TYPE_TOOLBAR";
    if(atom == atoms.net_wm_window_type_tooltip)
        return "_NET_WM_WINDOW_TYPE_TOOLTIP";
    if(atom == atoms.net_wm_window_type_utility)
        return "_NET_WM_WINDOW_TYPE_UTILITY";
    return "(unknown atom)";
}

#if defined(MAC_OS_X_VERSION_MIN_REQUIRED) && MAC_OS_X_VERSION_MIN_REQUIRED >= MAC_OS_X_VERSION_10_12

void qwm_log_init (const char *prefs_domain) {
    char *subsystem = strdup(prefs_domain);
    assert(subsystem);
    if(strcmp(subsystem + strlen(subsystem) - 4, ".X11") == 0)
        subsystem[strlen(subsystem) - 4] = '\0';

    qwm_log = os_log_create(subsystem, "quartz-wm");
    free(subsystem);
}

void debug_asl (const char *file, const char *function, int line, const char *fmt, ...) {
    va_list args;
    char *msg = NULL;

    va_start(args, fmt);
    vasprintf(&msg, fmt, args);
    va_end(args);

    if(msg) {
        os_log_debug(qwm_log, "%{public}s:%d %{public}s: %{public}s", file, line, function, msg);
        free(msg);
    }
}

/* debug_printf is kept around for compatibility with older dock-support.o */
void
debug_printf (const char *fmt, ...)
{
    va_list args;
    char *msg = NULL;

    va_start(args, fmt);
    vasprintf(&msg, fmt, args);
    va_end(args);

    if(msg) {
        os_log_debug(qwm_log, "%{public}s", msg);
        free(msg);
    }
}

#else

void qwm_log_init (const char *prefs_domain) {
    char *asl_facility;
    uint32_t asl_opts;

    asl_facility = strdup(prefs_domain);
    assert(asl_facility);
    if(strcmp(asl_facility + strlen(asl_facility) - 4, ".X11") == 0)
        asl_facility[strlen(asl_facility) - 4] = '\0';

    asl_opts = ASL_OPT_NO_DELAY;
    if(getenv("DEBUG"))
        asl_opts |= ASL_OPT_STDERR;

    aslc = asl_open("quartz-wm", asl_facility, asl_opts);
    free(asl_facility);
}

void debug_asl (const char *file, const char *function, int line, const char *fmt, ...) {
    va_list args;
    aslmsg msg = asl_new(ASL_TYPE_MSG);

    if(msg) {
        char *_line;

        asl_set(msg, "File", file);
        asl_set(msg, "Function", function);
        asprintf(&_line, "%d", line);
        if(_line) {
            asl_set(msg, "Line", _line);
            free(_line);
        }
    }

    va_start(args, fmt);
    asl_vlog(aslc, msg, ASL_LEVEL_DEBUG, fmt, args);
    va_end(args);

    if(msg)
        asl_free(msg);
}

/* debug_printf is kept around for compatibility with older dock-support.o */
void
debug_printf (const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    asl_vlog(aslc, NULL, ASL_LEVEL_DEBUG, fmt, args);
    va_end(args);
}

#endif
