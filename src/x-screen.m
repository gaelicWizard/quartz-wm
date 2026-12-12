/* x-screen.m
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
#include "layer.h"
#include "utils.h"
#import "x-screen.h"
#import "x-window.h"

#include <AppKit/AppKit.h>

#include <X11/Xatom.h>
#include <X11/cursorfont.h>
#include <X11/extensions/applewm.h>
#include <X11/extensions/Xinerama.h>

@interface x_screen (local)
- (void) net_wm_init;
- (void) claim_manager_selection;
- (void) update_net_workarea;
- (X11Rect) rect_excluding_dock:(X11Rect)r;
- (void) restack_sorted:(unsigned char *)flags raise_ok:(BOOL)raise_ok;
@end

@implementation x_screen

static XID default_cursor;

// To rebuild this list:
//
// $ grep _NET_ *.m | sed -e 's/.*\("_NET_[A-Z_]*"\).*/    \1,/' | sort | uniq
//
// Do not add _NET_WM_ICON to this list. -net_wm_init appends it at run time, only when the title bar can show it.
// Do not add _NET_WM_SYNC_REQUEST or _NET_WM_SYNC_REQUEST_COUNTER here; -net_wm_init appends them when SYNC and
// X-Resource are available.

static const char *net_wm_supported[] = {
    "_NET_ACTIVE_WINDOW",
    "_NET_CLIENT_LIST",
    "_NET_CLIENT_LIST_STACKING",
    "_NET_CLOSE_WINDOW",
    "_NET_FRAME_EXTENTS",
    "_NET_MOVERESIZE_WINDOW",
    "_NET_REQUEST_FRAME_EXTENTS",
    "_NET_RESTACK_WINDOW",
    "_NET_SUPPORTED",
    "_NET_SUPPORTING_WM_CHECK",
    "_NET_WORKAREA",
    "_NET_WM_ACTION_ABOVE",
    "_NET_WM_ACTION_BELOW",
    "_NET_WM_ACTION_CLOSE",
    "_NET_WM_ACTION_FULLSCREEN",
    "_NET_WM_ACTION_MAXIMIZE_HORZ",
    "_NET_WM_ACTION_MAXIMIZE_VERT",
    "_NET_WM_ACTION_MINIMIZE",
    "_NET_WM_ACTION_MOVE",
    "_NET_WM_ACTION_RESIZE",
    "_NET_WM_ACTION_SHADE",
    "_NET_WM_ALLOWED_ACTIONS",
    "_NET_WM_ICON_NAME",
    "_NET_WM_MOVERESIZE",
    "_NET_WM_NAME",
    "_NET_WM_PID",
    "_NET_WM_PING",
    "_NET_WM_STATE",
    "_NET_WM_STATE_ABOVE",
    "_NET_WM_STATE_BELOW",
    "_NET_WM_STATE_DEMANDS_ATTENTION",
    "_NET_WM_STATE_FOCUSED",
    "_NET_WM_STATE_FULLSCREEN",
    "_NET_WM_STATE_HIDDEN",
    "_NET_WM_STATE_MAXIMIZED_HORZ",
    "_NET_WM_STATE_MAXIMIZED_VERT",
    "_NET_WM_STATE_MODAL",
    "_NET_WM_STATE_SHADED",
    "_NET_WM_STATE_SKIP_PAGER",
    "_NET_WM_STATE_SKIP_TASKBAR",
    "_NET_WM_USER_TIME",
    "_NET_WM_USER_TIME_WINDOW",
    "_NET_WM_VISIBLE_ICON_NAME",
    "_NET_WM_VISIBLE_NAME",
    "_NET_WM_WINDOW_TYPE",
    "_NET_WM_WINDOW_TYPE_COMBO",
    "_NET_WM_WINDOW_TYPE_DESKTOP",
    "_NET_WM_WINDOW_TYPE_DIALOG",
    "_NET_WM_WINDOW_TYPE_DND",
    "_NET_WM_WINDOW_TYPE_DOCK",
    "_NET_WM_WINDOW_TYPE_DROPDOWN_MENU",
    "_NET_WM_WINDOW_TYPE_MENU",
    "_NET_WM_WINDOW_TYPE_NORMAL",
    "_NET_WM_WINDOW_TYPE_NOTIFICATION",
    "_NET_WM_WINDOW_TYPE_POPUP_MENU",
    "_NET_WM_WINDOW_TYPE_SPLASH",
    "_NET_WM_WINDOW_TYPE_TOOLBAR",
    "_NET_WM_WINDOW_TYPE_TOOLTIP",
    "_NET_WM_WINDOW_TYPE_UTILITY",
};

#ifdef CHECK_WINDOWS
static void *check_window (void *w, void *data)
{
    assert ([((x_window *) w) isKindOfClass:[x_window class]]);
    return w;
}

- (void) check_window_lists
{
    x_list_map (_window_list, check_window, NULL);
    x_list_map (_stacking_list, check_window, NULL);
}
#endif

static inline BOOL
adoptable (Window xwindow_id)
{
    XWindowAttributes attr;

    XGetWindowAttributes (x_dpy, xwindow_id, &attr);

    return attr.map_state != IsUnmapped && attr.override_redirect != True;
}

- (void) set_property:(Window)xwindow_id name:(const char *)name
type:(const char *)type length:(int)length data:(const long *)data
{
    Atom name_atom, type_atom;

    name_atom = XInternAtom (x_dpy, name, False);
    type_atom = XInternAtom (x_dpy, type, False);

    XChangeProperty (x_dpy, xwindow_id, name_atom, type_atom, 32,
                     PropModeReplace, (const unsigned char *) data, length);
}

- (void) set_root_property:(const char *)name type:(const char *)type
                    length:(int)length data:(const long *)data
{
    [self set_property:_root name:name type:type length:length data:data];
}

- (void) update_geometry
{
    long data[2];
    int i;
    X11Region region_temp;

    TRACE ();

    if (x_get_property (_root, atoms.native_screen_origin, data, 2, 2))
    {
        _x = data[0];
        _y = data[1];
    }

    _width = WidthOfScreen (_screen);
    _height = HeightOfScreen (_screen);

    DB("Screen: %dx%d", _width, _height);

    /* Release the region we had before */
    if(_screen_region != NULL) {
        pixman_region32_fini(_screen_region);
        free(_screen_region);
        _screen_region = NULL;
    }

    if (XineramaIsActive (x_dpy))
    {
        XineramaScreenInfo *info;

        info = XineramaQueryScreens (x_dpy, &_head_count);

        if (info != NULL && _head_count >= 1)
        {
            _heads = realloc (_heads, sizeof (_heads[0]) * _head_count);

            if (_heads != NULL)
            {
                for (i = 0; i < _head_count; i++)
                {
                    DB("head %d: %d,%d %dx%d", i,
                       info[i].x_org, info[i].y_org,
                       info[i].width, info[i].height);

                    _heads[i] = X11RectMake(info[i].x_org, info[i].y_org,
                                            info[i].width, info[i].height);

                    if (_screen_region == NULL) {
                        _screen_region = (X11Region *)malloc(sizeof(X11Region));
                        if(!_screen_region) {
                            qwm_log_error("Memory allocation error.");
                            abort();
                        }

                        pixman_region32_init_rect(_screen_region,
                                                  info[i].x_org, info[i].y_org,
                                                  info[i].width, info[i].height);
                    } else {
                        pixman_region32_init(&region_temp);
                        pixman_region32_union_rect(&region_temp, _screen_region,
                                                   info[i].x_org, info[i].y_org,
                                                   info[i].width, info[i].height);
                        pixman_region32_fini(_screen_region);
                        *_screen_region = region_temp;
                    }
                }
            }
            else
                _head_count = 0;
        }
        else
        {
            if (_heads != NULL)
            {
                free (_heads);
                _heads = NULL;
            }
            _head_count = 0;
        }

        if (info != NULL)
            XFree (info);
    }

    if (_head_count == 0) {
        _main_head = X11RectMake(_x, _y, _width, _height);
        _screen_region = (X11Region *)malloc(sizeof(X11Region));
        if(!_screen_region) {
            qwm_log_error("Memory allocation error.");
            abort();
        }
        pixman_region32_init_rect(_screen_region, _x, _y, _width, _height);
    } else {
        /* find head nearest to native 0,0 */

        int nearest_i = -1, nearest_d = INT_MAX;

        for (i = 0; i < _head_count; i++)
        {
            int dx, dy, d;

            dx = _heads[i].x + _x;
            dy = _heads[i].y + _y;
            d = dx * dx + dy * dy;

            if (d < nearest_d)
            {
                nearest_d = d;
                nearest_i = i;
            }
        }

        assert (nearest_i >= 0);
        _main_head = _heads[nearest_i];

        DB("main head has index %d", nearest_i);
    }
}

- (void) update_client_list:(x_list *)lst prop:(const char *)name
{
    long *ids = NULL;
    int n_ids, i;
    x_list *node;
    x_window *w;

    n_ids = x_list_length (lst);

    if (n_ids > 0)
    {
        ids = alloca (sizeof (*ids) * n_ids);

        for (i = 0, node = lst; node != NULL; node = node->next, i++)
        {
            w = node->data;
            ids[i] = w->_id;
        }
    }

    [self set_root_property:name type:"WINDOW" length:n_ids data:ids];
}

- (void) update_net_client_list
{
    [self update_client_list:_window_list prop:"_NET_CLIENT_LIST"];
}

- (void) update_net_client_list_stacking
{
    /* _stacking_list is top-to-bottom; EWMH specifies bottom-to-top. */
    x_list *order = x_list_reverse (x_list_copy (_stacking_list));

    [self update_client_list:order prop:"_NET_CLIENT_LIST_STACKING"];
    x_list_free (order);
}

static int
stacking_order_pred (void *item, void *data)
{
    return x_list_find (data, item) != NULL;
}

- (x_list *) stacking_order:(x_list *)group
{
    return x_list_filter (_stacking_list, stacking_order_pred, group);
}

static int
window_level_less (const void *a, const void *b)
{
    return [(x_window *) a layer_rank] > [(x_window *) b layer_rank];
}

/* FLAGS has one entry for each window of the sorted _stacking_list, with QWM_RS_MOVED, QWM_RS_FORCED and
 * QWM_RS_RETURNING as the caller needs. Add the on-screen state and restack the windows that qwm_restack_span picks.
 * When RAISE_OK is NO, restack each AppleWM level on its own so a Normal frame is not restacked directly below a
 * Floating frame while XQuartz is in the background.
 */
- (void) restack_sorted:(unsigned char *)flags raise_ok:(BOOL)raise_ok
{
    size_t count = x_list_length (_stacking_list), i, start = 0, prev_mapped_idx = 0;
    x_window **windows, *prev_mapped = nil;
    x_list *node;
    Window *ids;
    int *out;

    if (count == 0)
        return;

    windows = alloca (sizeof (x_window *) * count);
    out = alloca (sizeof (int) * count);
    ids = alloca (sizeof (Window) * (count + 1));
    for (i = 0, node = _stacking_list; node != NULL; i++, node = node->next)
    {
        windows[i] = node->data;
        flags[i] |= [windows[i] restack_flags];
    }

    while (start < count)
    {
        size_t end = raise_ok ? count : start + 1;
        int n_out, raise;

        if (!raise_ok)
        {
            while (end < count && windows[end]->_level == windows[start]->_level)
                end++;
        }

        n_out = qwm_restack_span (flags + start, (int) (end - start), raise_ok, out, &raise);

        /* A window off screen above the anchor, or an animating frame skipped in the span, keeps its old X place.
         * It takes its place when it comes back, if it moved in the list or if the restack puts other windows
         * around it.
         */
        for (i = start; i < end; i++)
        {
            int rel = (int) (i - start);

            if (n_out == 0 || rel < out[0])
            {
                if (!(flags[i] & QWM_RS_MAPPED) && ((flags[i] & QWM_RS_MOVED) || raise))
                    windows[i]->_layer_restack_pending = YES;
            }
            else if ((flags[i] & QWM_RS_SKIP) && ((flags[i] & QWM_RS_MOVED) || rel < out[n_out - 1]))
            {
                windows[i]->_layer_restack_pending = YES;
            }
        }

        if (n_out > 0)
        {
            size_t anchor_idx = start + (size_t) out[0];

            if (raise && prev_mapped == nil)
            {
                for (i = 0; i < (size_t) n_out; i++)
                    ids[i] = [windows[start + out[i]] toplevel_id];
                XRaiseWindow (x_dpy, ids[0]);
                if (n_out > 1)
                    XRestackWindows (x_dpy, ids, n_out);
            }
            else if (prev_mapped != nil &&
                     (raise || (flags[prev_mapped_idx] & QWM_RS_MOVED) || (flags[anchor_idx] & QWM_RS_RETURNING)))
            {
                /* Windows demoted from a higher level, returning from off screen, or forced to the top of a lower
                 * level anchor below prev_mapped so X click order matches macOS levels.
                 */
                ids[0] = [prev_mapped toplevel_id];
                for (i = 0; i < (size_t) n_out; i++)
                    ids[i + 1] = [windows[start + out[i]] toplevel_id];
                XRestackWindows (x_dpy, ids, n_out + 1);
            }
            else if (n_out > 1)
            {
                for (i = 0; i < (size_t) n_out; i++)
                    ids[i] = [windows[start + out[i]] toplevel_id];
                XRestackWindows (x_dpy, ids, n_out);
            }
            else if (prev_mapped == nil && (flags[anchor_idx] & QWM_RS_RETURNING))
            {
                /* A returning higher-level window while XQuartz is inactive pulls the next lower mapped window
                 * below it so X click order matches macOS stacking without raising any window in front of other apps.
                 */
                for (i = end; i < count; i++)
                {
                    if (flags[i] & QWM_RS_MAPPED)
                    {
                        ids[0] = [windows[anchor_idx] toplevel_id];
                        ids[1] = [windows[i] toplevel_id];
                        XRestackWindows (x_dpy, ids, 2);
                        break;
                    }
                }
            }
        }

        for (i = end; i > start; i--)
        {
            if (flags[i - 1] & QWM_RS_MAPPED)
            {
                prev_mapped = windows[i - 1];
                prev_mapped_idx = i - 1;
                break;
            }
        }

        start = end;
    }
}

- (void) raise_windows:(id *)array count:(size_t)n
{
    size_t i, j, count;
    unsigned char *flags;
    x_list *node;

#ifdef CHECK_WINDOWS
    [self check_window_lists];
#endif

    if (n == 0)
        return;

    /* 1. Move all windows being raised to the head of the stacking list. */

    for (i = n - 1; ; i--)
    {
        _stacking_list = x_list_remove (_stacking_list, array[i]);
        _stacking_list = x_list_prepend (_stacking_list, array[i]);

        if(i == 0)
            break;
    }

    /* 2. Sort the new stacking list by window level. */

    _stacking_list = x_list_sort (_stacking_list, window_level_less);

    /* 3. Restack from the first moved window down. A frame with no mapped X window above it comes in front of all
     * applications, so only a window that this raise moved can be the topmost one.
     */
    count = x_list_length (_stacking_list);
    flags = alloca (count);
    for (i = 0, node = _stacking_list; node != NULL; i++, node = node->next)
    {
        flags[i] = 0;
        for (j = 0; j < n; j++)
        {
            if (node->data == array[j])
            {
                flags[i] = QWM_RS_MOVED;
                break;
            }
        }
    }
    [self restack_sorted:flags raise_ok:YES];

    [self update_net_client_list_stacking];
}

- (void) lower_windows:(id *)array count:(size_t)n
{
    unsigned char *flags;
    size_t count, i;
    x_list *old, *node, *old_node;

    if (n == 0 || _stacking_list == NULL)
        return;

    old = x_list_copy (_stacking_list);

    for (i = 0; i < n; i++)
    {
        x_window *w = array[i];

        if (w == nil || w->_removed || w->_deleted || x_list_find (_stacking_list, w) == NULL)
            continue;
        _stacking_list = x_list_remove (_stacking_list, w);
        _stacking_list = x_list_append (_stacking_list, w);
        if ([w restack_flags] & QWM_RS_MAPPED)
            w->_layer_restack_pending = NO;
    }

    _stacking_list = x_list_sort (_stacking_list, window_level_less);

    count = x_list_length (_stacking_list);
    flags = alloca (count);
    for (i = 0, node = _stacking_list, old_node = old; node != NULL; i++, node = node->next, old_node = old_node->next)
        flags[i] = node->data != old_node->data ? QWM_RS_MOVED : 0;
    x_list_free (old);

    [self restack_sorted:flags raise_ok:NO];
    [self update_net_client_list_stacking];
}

/* Restack W per a ConfigureRequest CWStackMode, staying within its layer and keeping dialogs above parents. */
- (void) restack_window:(x_window *)w sibling:(x_window *)sib mode:(int)mode
{
    unsigned char *flags;
    x_list *old, *node, *old_node, *prev = NULL, *sib_node = NULL;
    size_t count, i;
    BOOL w_found = NO, w_above_sib = NO, seen_sib = NO, insert_before, after_insert = NO;

    if (w == nil || w->_removed || w->_deleted)
        return;

    if (sib == nil)
    {
        if (mode == Above || mode == TopIf)
            [w raise];
        else if (mode == Below || mode == BottomIf)
            [w lower];
        else if (mode == Opposite)
        {
            BOOL first_in_layer = YES;
            int rank = [w layer_rank];

            for (node = _stacking_list; node != NULL; node = node->next)
            {
                x_window *u = node->data;

                if (u == w)
                    break;
                if ([u layer_rank] == rank && ([u restack_flags] & QWM_RS_MAPPED))
                {
                    first_in_layer = NO;
                    break;
                }
            }
            if (first_in_layer)
                [w lower];
            else
                [w raise];
        }
        return;
    }

    if (sib == w || sib->_removed || sib->_deleted || sib->_screen != self)
        return;

    /* Clamp cross-layer sibling requests to the edge of W's own layer. */
    if ([w layer_rank] != [sib layer_rank])
    {
        if ((mode == Above || mode == TopIf || mode == Opposite) && [w layer_rank] < [sib layer_rank])
            [w raise];
        else if ((mode == Below || mode == BottomIf || mode == Opposite) && [w layer_rank] > [sib layer_rank])
            [w lower];
        return;
    }

    for (node = _stacking_list; node != NULL; node = node->next)
    {
        if (node->data == sib)
        {
            sib_node = node;
            seen_sib = YES;
        }
        else if (node->data == w)
        {
            w_found = YES;
            if (!seen_sib)
                w_above_sib = YES;
        }
    }
    if (!w_found || sib_node == NULL)
        return;

    if (mode == Opposite)
        mode = w_above_sib ? Below : Above;

    if (mode != Above && mode != TopIf && mode != Below && mode != BottomIf)
        return;

    /* Reject any placement that would put W below an ancestor or above one of its own dialogs. */
    insert_before = (mode == Above || mode == TopIf);
    for (node = _stacking_list; node != NULL; node = node->next)
    {
        if (node == sib_node && insert_before)
            after_insert = YES;
        if (node->data != w)
        {
            if (!after_insert && [(x_window *) node->data my_dialog:w])
                return;
            if (after_insert && [w my_dialog:node->data])
                return;
        }
        if (node == sib_node && !insert_before)
            after_insert = YES;
    }

    old = x_list_copy (_stacking_list);

    _stacking_list = x_list_remove (_stacking_list, w);
    for (node = _stacking_list; node != NULL; prev = node, node = node->next)
    {
        if (node->data == sib)
        {
            sib_node = node;
            break;
        }
    }
    if (insert_before)
    {
        x_list *ins = x_list_prepend (sib_node, w);

        if (prev == NULL)
            _stacking_list = ins;
        else
            prev->next = ins;
    }
    else
    {
        sib_node->next = x_list_prepend (sib_node->next, w);
    }

    _stacking_list = x_list_sort (_stacking_list, window_level_less);

    count = x_list_length (_stacking_list);
    flags = alloca (count);
    {
        BOOL changed = NO;

        for (i = 0, node = _stacking_list, old_node = old; node != NULL;
             i++, node = node->next, old_node = old_node->next)
        {
            if (node->data != old_node->data)
            {
                flags[i] = QWM_RS_MOVED;
                changed = YES;
            }
            else
            {
                flags[i] = 0;
            }
        }
        x_list_free (old);

        if (!changed)
            return;
    }

    if ([w restack_flags] & QWM_RS_MAPPED)
        w->_layer_restack_pending = NO;
    [self restack_sorted:flags raise_ok:NO];
    [self update_net_client_list_stacking];
}

/* Sort the stacking list after a layer change and move the X order to match, because the X order decides which
 * window gets a click. W, when not nil, comes back on screen, and its X place can be stale with no change in the
 * list. RAISE lets W come in front when it is the first mapped window.
 */
- (void) restack_layers_forcing:(x_window *)w raise:(BOOL)raise
{
    x_list *old, *node, *old_node;
    unsigned char *flags;
    size_t i;

    if (_stacking_list == NULL)
        return;

    old = x_list_copy (_stacking_list);
    _stacking_list = x_list_sort (_stacking_list, window_level_less);

    flags = alloca (x_list_length (_stacking_list));
    for (i = 0, node = _stacking_list, old_node = old; node != NULL; i++, node = node->next, old_node = old_node->next)
    {
        flags[i] = node->data != old_node->data ? QWM_RS_MOVED : 0;
        if (node->data == w)
            flags[i] |= QWM_RS_MOVED | QWM_RS_RETURNING | (raise ? QWM_RS_FORCED : 0);
    }
    x_list_free (old);

    [self restack_sorted:flags raise_ok:NO];
    [self update_net_client_list_stacking];
}

- (void) restack_layers
{
    [self restack_layers_forcing:nil raise:NO];
}

enum { TRANSIENT_DEPTH_LIMIT = 32 };

/* Frames that only touch do not overlap. */
static BOOL
frames_overlap (X11Rect a, X11Rect b)
{
    X11Rect r = X11RectIntersection (a, b);

    return r.width > 0 && r.height > 0;
}

static x_list *
transient_tree (x_window *w)
{
    x_window *root;
    int i;

    for (root = w, i = 0; i < TRANSIENT_DEPTH_LIMIT && [root transient_for] != nil; i++)
        root = [root transient_for];
    return x_list_prepend ([root transient_descendants], root);
}

- (void) restack_request:(x_window *)req sibling:(x_window *)sibling mode:(long)mode
{
    x_window *ancestors[TRANSIENT_DEPTH_LIMIT], *w, *root, **windows;
    struct qwm_rq_entry *entries;
    x_list *descendants, *group = NULL, *node, *list = NULL;
    int n, n_anc = 0, i, j, wi = -1, si = -1, w_rank, action, result, *order;
    unsigned char *flags;

    /* Off-screen windows are restacked when restored from the Dock or unhidden. */
    if (![req on_screen])
    {
        DB("ignore restack of 0x%lx: not on screen", req->_id);
        return;
    }
    if (sibling != nil && (sibling == req || sibling->_screen != self || ![sibling on_screen]))
    {
        DB("ignore restack of 0x%lx: bad sibling 0x%lx", req->_id, sibling->_id);
        return;
    }

    n = (int) x_list_length (_stacking_list);
    if (n == 0)
        return;

    /* Native transient attachment keeps a transient tree ordered together on screen, so the same-layer portion
     * moves as a unit.
     */
    if (sibling != nil)
    {
        x_list *tree = transient_tree (req);
        BOOL in_tree = x_list_find (tree, sibling) != NULL;

        x_list_free (tree);
        if (in_tree)
        {
            DB("ignore restack of 0x%lx: sibling 0x%lx is in its transient tree", req->_id, sibling->_id);
            return;
        }
        group = transient_tree (sibling);
    }

    w_rank = [req layer_rank];
    for (w = req, i = 0; i < TRANSIENT_DEPTH_LIMIT && [w transient_for] != nil && [[w transient_for] on_screen]
         && [[w transient_for] layer_rank] == w_rank; i++)
        w = [w transient_for];

    entries = alloca (sizeof (struct qwm_rq_entry) * n);
    order = alloca (sizeof (int) * n);
    flags = alloca (n);

    for (root = [w transient_for]; root != nil && n_anc < TRANSIENT_DEPTH_LIMIT; root = [root transient_for])
        ancestors[n_anc++] = root;

    descendants = x_list_prepend ([w transient_descendants], w);
    for (i = 0, node = _stacking_list; node != NULL; i++, node = node->next)
    {
        x_window *x = node->data;
        x_list *d;

        entries[i].rank = [x layer_rank];
        entries[i].block = x == w || ([x on_screen] && x_list_find (descendants, x) != NULL);
        entries[i].ancestor = 0;
        for (j = 0; j < n_anc; j++)
            if (ancestors[j] == x)
                entries[i].ancestor = 1;
        /* The requested window may be a dialog in the block, so check overlap against every same-layer block member. */
        entries[i].overlap = 0;
        for (d = descendants; d != NULL && !entries[i].block && [x on_screen]; d = d->next)
        {
            x_window *dw = d->data;

            if ([dw on_screen] && [dw layer_rank] == w_rank && frames_overlap (dw->_current_frame, x->_current_frame))
                entries[i].overlap = 1;
        }
        entries[i].group = !entries[i].block && x_list_find (group, x) != NULL;
        if (x == w)
            wi = i;
        if (x == sibling)
            si = i;
    }
    x_list_free (descendants);
    x_list_free (group);

    if (wi < 0 || (sibling != nil && si < 0))
    {
        DB("ignore restack of 0x%lx: not in the stacking list", req->_id);
        return;
    }

    action = qwm_restack_request (entries, n, wi, si, mode, order);
    if (action == QWM_RQ_IGNORE)
    {
        DB("ignore restack of 0x%lx: mode %ld sibling 0x%lx", req->_id, mode, sibling != nil ? sibling->_id : None);
        return;
    }

    result = qwm_restack_flags (entries, n, order, action, x_get_is_active (), flags);

    /* Clear pending raises on the lowered block so the next activation does not undo the restack. */
    if (qwm_restack_lowered (entries, n, wi, order))
    {
        for (i = 0, node = _stacking_list; node != NULL; i++, node = node->next)
            if (entries[i].block)
                [(x_window *) node->data clear_pending_raise];
    }

    DB("restack 0x%lx as 0x%lx sibling 0x%lx mode %ld action %d result %d", req->_id, w->_id,
       sibling != nil ? sibling->_id : None, mode, action, result);

    /* Skip server requests when the order is unchanged and nothing can be raised. */
    if (result == QWM_RF_NONE)
        return;

    if (result == QWM_RF_CHANGED)
    {
        windows = alloca (sizeof (x_window *) * n);
        for (i = 0, node = _stacking_list; node != NULL; i++, node = node->next)
            windows[i] = node->data;
        for (i = n; i-- > 0;)
            list = x_list_prepend (list, windows[order[i]]);
        x_list_free (_stacking_list);
        _stacking_list = list;
    }

    [self restack_sorted:flags raise_ok:NO];

    if (result == QWM_RF_CHANGED)
        [self update_net_client_list_stacking];
}

- (x_screen *) init_with_screen_id:(int)xscreen_id
{
    self = [super init];
    if (self == nil)
        return nil;

    _id = xscreen_id;
    _screen = ScreenOfDisplay (x_dpy, _id);
    _root = RootWindowOfScreen (_screen);
    _depth = DefaultDepthOfScreen (_screen);
    _visual = DefaultVisualOfScreen (_screen);
    _colormap = DefaultColormapOfScreen (_screen);
    _black_pixel = BlackPixelOfScreen (_screen);

    [self update_geometry];

    DB("%d, %dx%dx%d, root:%lx, %d heads",
       xscreen_id, _width, _height, _depth, _root, _head_count);

    /* Claim the selection first, so that a second window manager sees the owner before it asks for the root. */
    [self claim_manager_selection];

    XSelectInput (x_dpy, _root, X_ROOT_WINDOW_EVENTS);

    [self net_wm_init];

    return self;
}

- (void) dealloc
{
    if (_head_count > 0)
        free (_heads);

    if(_screen_region != NULL) {
        pixman_region32_fini(_screen_region);
        free(_screen_region);
    }

    [super dealloc];
}

/* Trim whatever part of the dock overlaps r off of r.

   [NSScreen visibleFrame] would be the obvious way to ask this question,
   but it is not usable from quartz-wm: once xp_init() has put us in the
   background with dock support AppKit stops refreshing its idea of the
   screen layout, so visibleFrame reports whatever it happened to read when
   quartz-wm started and never notices the dock again.  (The server tells us
   when the screen parameters change -- it does not ask for dock support, so
   it still gets those notifications -- but we have to recompute the answer
   ourselves rather than read it back from AppKit.)  visibleFrame also has
   <rdar://problem/6395220>, where it subtracts the dock and the menu bar
   even while they are hidden by another application.

   Asking the dock itself avoids all of that, and it is already the rect
   validate_window_position uses to keep windows from getting lost
   underneath it.  The menu bar is carved out of the X screen by the server,
   so the dock is the only thing left for us to subtract. */
- (X11Rect) rect_excluding_dock:(X11Rect)r
{
    X11Region avail, dock_region;
    X11Rect dock_rect, ret;
    xp_box dock_box;
    pixman_box32_t *e;

    dock_box = qwm_dock_get_rect();
    dock_rect = [self CGToX11Rect:CGRectMake(dock_box.x1, dock_box.y1,
                                             dock_box.x2 - dock_box.x1,
                                             dock_box.y2 - dock_box.y1)];

    pixman_region32_init_rect(&avail, r.x, r.y, r.width, r.height);
    pixman_region32_init_rect(&dock_region, dock_rect.x, dock_rect.y,
                              dock_rect.width, dock_rect.height);
    pixman_region32_subtract(&avail, &avail, &dock_region);

    e = pixman_region32_extents(&avail);
    ret = X11RectMake(e->x1, e->y1, e->x2 - e->x1, e->y2 - e->y1);

    pixman_region32_fini(&dock_region);
    pixman_region32_fini(&avail);

    return ret;
}

- (void) screen_geometry_changed
{
    int old_x = _x, old_y = _y;
    X11Point delta;
    x_list *node;

    [self update_geometry];
    [self update_net_workarea];

    /* The X coordinates are relative to the origin. A window that is not moved to follow it moves on the displays. */
    delta = X11PointMake (_x - old_x, _y - old_y);
    if (delta.x != 0 || delta.y != 0) {
        for (node = _window_list; node != NULL; node = node->next)
            [(x_window *)node->data shift_for_origin_change:delta];
    }

    [self foreach_window:@selector (validate_position)];
}

- (void) update_net_workarea
{
    X11Rect workarea;
    long data[4];

    /* _NET_WORKAREA can only describe one rectangle, so use the main head
       rather than the union of every display: on a multi-head setup the
       union's bounding box would span the dock and describe a work area
       nothing can be placed in.  In full screen mode the dock is not over
       the X screen at all and the whole head is usable. */
    workarea = rootless ? [self rect_excluding_dock:_main_head] : _main_head;

    /* The server sends us a root ConfigureNotify for every screen parameter
       change, and the dock produces a flurry of them while it animates.
       Don't wake every EWMH client up with a PropertyNotify unless the work
       area really moved. */
    if (_workarea_valid && X11RectEqualToRect(workarea, _workarea))
        return;

    _workarea = workarea;
    _workarea_valid = YES;

    data[0] = workarea.x;
    data[1] = workarea.y;
    data[2] = workarea.width;
    data[3] = workarea.height;

    [self set_root_property:"_NET_WORKAREA"
                       type:"CARDINAL"
                       length:4
                       data:data];

    DB("_NET_WORKAREA: %ld,%ld %ldx%ld",
       data[0], data[1], data[2], data[3]);
}


/* ICCCM 2.8: a window manager owns the selection WM_S<n> of its screen and announces it with a MANAGER message.
 * Another window manager that finds an owner can stop, and it learns about a takeover through SelectionClear.
 */
- (void) claim_manager_selection
{
    char name[16];
    Atom selection, manager;
    XEvent e;
    XClientMessageEvent m;

    snprintf (name, sizeof (name), "WM_S%d", _id);
    selection = XInternAtom (x_dpy, name, False);

    if (XGetSelectionOwner (x_dpy, selection) != None)
    {
        qwm_log_error("another window manager owns %s; exiting", name);
        exit (EXIT_FAILURE);
    }

    _selection_window = XCreateSimpleWindow (x_dpy, _root, -1, -1, 1, 1, 0, 0, 0);
    XSelectInput (x_dpy, _selection_window, PropertyChangeMask);

    /* The selection needs a server timestamp, and a property change on our own window returns one. */
    XChangeProperty (x_dpy, _selection_window, XA_WM_NAME, XA_STRING, 8, PropModeAppend, NULL, 0);
    XWindowEvent (x_dpy, _selection_window, PropertyChangeMask, &e);
    XSelectInput (x_dpy, _selection_window, NoEventMask);

    _selection_time = e.xproperty.time;
    XSetSelectionOwner (x_dpy, selection, _selection_window, _selection_time);
    if (XGetSelectionOwner (x_dpy, selection) != _selection_window)
    {
        qwm_log_error("another window manager owns %s; exiting", name);
        exit (EXIT_FAILURE);
    }

    manager = XInternAtom (x_dpy, "MANAGER", False);
    memset (&m, 0, sizeof (m));
    m.type = ClientMessage;
    m.window = _root;
    m.message_type = manager;
    m.format = 32;
    m.data.l[0] = e.xproperty.time;
    m.data.l[1] = selection;
    m.data.l[2] = _selection_window;
    XSendEvent (x_dpy, _root, False, StructureNotifyMask, (XEvent *) &m);
}

- (BOOL) owns_selection_window:(Window)xwindow_id
{
    return _selection_window != None && _selection_window == xwindow_id;
}

/* ICCCM 2.2: the owner answers every request. Only TIMESTAMP is supported; other targets get a refusal. */
- (void) reply_selection_request:(XSelectionRequestEvent *)e
{
    XSelectionEvent n;

    memset (&n, 0, sizeof (n));
    n.type = SelectionNotify;
    n.requestor = e->requestor;
    n.selection = e->selection;
    n.target = e->target;
    n.time = e->time;
    n.property = None;

    if (e->target == XInternAtom (x_dpy, "TIMESTAMP", False))
    {
        long t = _selection_time;
        Atom property = e->property != None ? e->property : e->target;

        XChangeProperty (x_dpy, e->requestor, property, XA_INTEGER, 32, PropModeReplace, (unsigned char *) &t, 1);
        n.property = property;
    }

    XSendEvent (x_dpy, e->requestor, False, NoEventMask, (XEvent *) &n);
}

- (void) net_wm_init
{
    long data, *supported_atoms;

    if (_net_wm_window != 0)
        return;

    _net_wm_window = XCreateSimpleWindow (x_dpy, _root, 0, 0, 1, 1, 0, 0, 0);

    if (_net_wm_window != 0)
    {
        int i, n;

        data = _net_wm_window;

        [self set_property:_net_wm_window name:"_NET_SUPPORTING_WM_CHECK"
                      type:"WINDOW" length:1 data:&data];
        /* EWMH requires _NET_WM_NAME on the check window; set it before pointing the root window to it. */
        x_set_utf8_property (_net_wm_window, atoms.net_wm_name, "quartz-wm");
        [self set_root_property:"_NET_SUPPORTING_WM_CHECK"
                           type:"WINDOW" length:1 data:&data];

        n = sizeof (net_wm_supported) / sizeof (net_wm_supported[0]);
        /* Room for the optional atoms below: one icon atom, two sync atoms. */
        supported_atoms = alloca ((n + 3) * sizeof (long));

        for (i = 0; i < n; i++)
            supported_atoms[i] = XInternAtom (x_dpy, net_wm_supported[i], False);

        if (frame_icon_supported)
            supported_atoms[n++] = atoms.net_wm_icon;

        /* Advertise basic sync request support when SYNC and X-Resource are available. */
        if (x_sync_supported && xres_client_ids)
        {
            supported_atoms[n++] = atoms.net_wm_sync_request;
            supported_atoms[n++] = atoms.net_wm_sync_request_counter;
        }

        [self set_root_property:"_NET_SUPPORTED"
                           type:"ATOM" length:n data:supported_atoms];

        [self update_net_workarea];

    }
}

- (void) focus_topmost:(Time)timestamp
{
    x_window *w;
    x_list *sl;
    xp_error err;
    xp_bool isVisible;

    for(sl = _stacking_list; sl; sl = sl->next) {
        w = sl->data;
        err = qwm_dock_is_window_visible([w get_osx_id], &isVisible);
        if(!err && isVisible) {
            [w focus:timestamp];
            return;
        }
    }
}

- (void) adopt_window:(Window)xwindow_id initializing:(BOOL)flag
{
    x_window *w;

    DB("id: %lx initializing: %s", xwindow_id, flag ? "YES" : "NO");

    w = [[x_window alloc] init_with_id:xwindow_id screen:self initializing:flag];

    /* Need to preserve oldest-first order. reparent_in already raised the window into the stacking list. */
    _window_list = x_list_append (_window_list, w);
    if (x_list_find (_stacking_list, w) == NULL)
        _stacking_list = x_list_append (_stacking_list, w);
    [w mark_adopted];

    if (!flag)
    {
        [self update_net_client_list];
        /* init_with_id: deferred publishing until the window joined the list. */
        x_update_user_attention ();
    }

    x_change_window_count (+1);
}

- (void) remove_window:(x_window *)w safe:(BOOL)safe
{
    DB("w:%lx safe:%s", w->_id, safe ? "YES" : "NO");

#ifdef CHECK_WINDOWS
    [self check_window_lists];
#endif

    if (!safe)
    {
        /* Being called from somewhere where we can't make X protocol
         request. (the error handler) */

        if (!w->_removed)
        {
            [NSTimer scheduledTimerWithTimeInterval:0.01
                                             target:self selector:@selector(remove_callback:)
                                           userInfo:w repeats:NO];

            w->_removed = YES;
        }
    }
    else if (!w->_deleted)
    {
        _stacking_list = x_list_remove (_stacking_list, w);

        w->_removed = YES;
        [w cancel_ping];
        /* All unmanage paths end here; BadWindow on a destroyed window is ignored by x_error_handler. */
        [w clear_visible_names];
        [w clear_focused_state];
        [w forget_sync_counter];
        [w drop_user_time_window];
        [w reparent_out];

        if (w->_focused)
            [self focus_topmost:CurrentTime];

        x_remove_window_from_menu (w);

        /* Don't remove the window from the list until after successfully
         removing it from the display. If an X I/O error occurs while
         removing it, we want to have it in the list when exiting, so
         that its dock icon can be removed it necessary. */

        _window_list = x_list_remove (_window_list, w);
        w->_deleted = YES;
        [w release];

        [self update_net_client_list];
        x_update_user_attention ();

        x_change_window_count (-1);
    }

#ifdef CHECK_WINDOWS
    [self check_window_lists];
#endif
}

- (void) remove_window:(x_window *)w
{
    [self remove_window:w safe:YES];
}

- (void) remove_callback:(NSTimer *)timer
{
    [self remove_window:[timer userInfo] safe:YES];

    XFlush (x_dpy);
}

- (void) window_hidden:(x_window *)w
{
    if (!w->_removed)
    {
        _stacking_list = x_list_remove (_stacking_list, w);
        _stacking_list = x_list_append (_stacking_list, w);

        if (w->_focused)
            [self focus_topmost:CurrentTime];
    }
}

- (void) adopt_windows
{
    Window root, parent, *children;
    unsigned n_children, i;

    x_grab_server (True);

    n_children = 0;
    XQueryTree (x_dpy, _root, &root, &parent, &children, &n_children);

    for (i = 0; i < n_children; i++)
    {
        if (adoptable (children[i]))
        {
            [self adopt_window:children[i] initializing:YES];
        }
    }

    if (n_children > 0)
        XFree (children);

    x_ungrab_server ();

    [self update_net_client_list];
    x_update_user_attention ();

    if (default_cursor == 0)
        default_cursor = XCreateFontCursor (x_dpy, XC_left_ptr);

    XDefineCursor (x_dpy, _root, default_cursor);
}

- (void) unadopt_windows
{
    x_list *copy, *node;

    copy = x_list_copy (_window_list);

    for (node = copy; node != NULL; node = node->next)
    {
        x_window *w = node->data;

        /* No frame stays after the window manager exits. */
        XDeleteProperty (x_dpy, w->_id, atoms.net_frame_extents);
        [self remove_window:w];
    }

    x_list_free (copy);
}

- (void) error_shutdown
{
    x_list *node;

    for (node = _window_list; node != NULL; node = node->next)
    {
        x_window *w = node->data;

        [w error_shutdown];
    }
}

- (x_window *) get_window:(Window)xwindow_id
{
    x_list *node;

    for (node = _window_list; node != NULL; node = node->next)
    {
        x_window *w = node->data;

        if (w->_id == xwindow_id)
            return w;

        if (!w->_deleted && (w->_frame_id == xwindow_id
                             || w->_tracking_id == xwindow_id
                             || [w resize_edges_for_window:xwindow_id] != 0))
        {
            return w;
        }
    }

    return nil;
}

- (x_window *) get_window_by_osx_id:(xp_native_window_id)osxwindow_id
{
    x_list *node;

    for (node = _window_list; node != NULL; node = node->next)
    {
        x_window *w = node->data;
        xp_native_window_id wid;

        if (w->_deleted)
            continue;

        wid = [w get_osx_id];
        if (osxwindow_id == wid)
            return w;
    }

    return nil;
}

- (X11Rect) validate_window_position:(X11Rect)win_rect titlebar_height:(size_t)titlebar_height {
    X11Region tem;
    X11Region win_int, title_int;
    X11Region win_region, title_region, dock_region;
    X11Region screen_region_no_dock;
    X11Rect title_rect, title_int_rect;
    X11Rect ret, dock_rect;
    pixman_box32_t *e;
    xp_box dock_box;

    TRACE();

    // Figure out where the dock is to handle
    // <rdar://problem/7595340> X11 window can get lost under the dock
    // http://xquartz.macosforge.org/trac/ticket/329
    dock_box = qwm_dock_get_rect();
    dock_rect = [self CGToX11Rect:CGRectMake(dock_box.x1, dock_box.y1,
                                             dock_box.x2 - dock_box.x1,
                                             dock_box.y2 - dock_box.y1)];

    ret = title_rect = win_rect;
    title_rect.height = titlebar_height;

    // make a region of just the dock, window, and titlebar
    pixman_region32_init_rect(&dock_region, dock_rect.x, dock_rect.y,
                              dock_rect.width, dock_rect.height);
    pixman_region32_init_rect(&win_region, win_rect.x, win_rect.y,
                              win_rect.width, win_rect.height);
    pixman_region32_init_rect(&title_region, title_rect.x, title_rect.y,
                              title_rect.width, title_rect.height);

    // Make a region of our screen without the dock
    pixman_region32_init(&screen_region_no_dock);
    pixman_region32_init(&tem);
    // This should always be dock_region, but we're being careful
    pixman_region32_intersect(&tem, _screen_region, &dock_region);
    pixman_region32_subtract(&screen_region_no_dock, _screen_region, &tem);
    pixman_region32_fini(&tem);

    // Make win_int the region of our window that is on our display and not
    // in the dock
    pixman_region32_init(&win_int);
    pixman_region32_intersect(&win_int, &screen_region_no_dock, &win_region);

    // Make title_int the region of our titlebar that is on our display and not
    // in the dock
    pixman_region32_init(&title_int);
    pixman_region32_intersect(&title_int, &screen_region_no_dock, &title_region);

    // Get a rect of the bounding box for the internal titlebar.
    e = pixman_region32_extents(&title_int);
    title_int_rect = X11RectMake(e->x1, e->y1, e->x2 - e->x1, e->y2 - e->y1);
    pixman_region32_fini(&title_int);

    DB("        win_rect: %d,%d %dx%d", win_rect.x, win_rect.y, win_rect.width, win_rect.height);
    DB("        dock_rect: %d,%d %dx%d", dock_rect.x, dock_rect.y, dock_rect.width, dock_rect.height);
    e = pixman_region32_extents(_screen_region);
    DB("        screen_rect: %d,%d %dx%d", e->x1, e->y1, e->x2 - e->x1, e->y2 - e->y1);
    e = pixman_region32_extents(&screen_region_no_dock);
    DB("        screen_no_dock: %d,%d %dx%d", e->x1, e->y1, e->x2 - e->x1, e->y2 - e->y1);
    DB("        title_rect: %d,%d %dx%d", title_rect.x, title_rect.y, title_rect.width, title_rect.height);
    DB("        title_int_rect: %d,%d %dx%d", title_int_rect.x, title_int_rect.y, title_int_rect.width, title_int_rect.height);
    e = pixman_region32_extents(&win_int);
    DB("        win_int_rect: %d,%d %dx%d", e->x1, e->y1, e->x2 - e->x1, e->y2 - e->y1);

    // Done with our screen_region_no_dock
    pixman_region32_fini(&screen_region_no_dock);

    if (!pixman_region32_not_empty(&win_int)) {
        X11Region win_dock_int;

        /* Check if we're behind the dock or offscreen */
        pixman_region32_init(&win_dock_int);
        pixman_region32_intersect(&win_dock_int, _screen_region, &win_region);

        if(!pixman_region32_not_empty(&win_dock_int) || titlebar_height == 0) {
            /* Window wouldn't be on any display, so put it at top-left of
             * the main head.
             */
            ret.y = _main_head.y;
        } else {
            /* Window is partially behind our dock. */
            switch(qwm_dock_get_orientation()) {
                case XP_DOCK_ORIENTATION_BOTTOM:
                    ret.y = dock_rect.y - titlebar_height;
                    break;
                case XP_DOCK_ORIENTATION_LEFT:
                    ret.x = dock_rect.x + dock_rect.width - ret.width + 40;
                    break;
                case XP_DOCK_ORIENTATION_RIGHT:
                    ret.x = dock_rect.x - 40;
                    break;
                default:
                    qwm_log_warning("Invalid response from qwm_dock_get_orientation()");
                    break;
            }
        }
        pixman_region32_fini(&win_dock_int);

        /* Try to preserve X position */
        pixman_region32_init(&tem);
        pixman_region32_intersect(&tem, _screen_region, &title_region);

        if (!pixman_region32_not_empty(&tem)) {
            ret.x = _main_head.x;
            ret.y = _main_head.y;
        }

        pixman_region32_fini(&tem);
    } else if(title_int_rect.height < titlebar_height) {
        // The titlebar needs to have its full height on-screen
        int i;

        for (i = 0; i < _head_count; i++) {
            X11Rect dpy_rect, intersection;
            int dock_bottom_height = 0;

            dpy_rect = _heads[i];

            if(qwm_dock_get_orientation() == XP_DOCK_ORIENTATION_BOTTOM &&
               X11RectContainsPoint(dpy_rect, X11PointMake(dock_rect.x, dock_rect.y)))
                dock_bottom_height = dock_rect.height;

            /* Does it touch this display? */
            intersection = X11RectIntersection(win_rect, dpy_rect);
            if(X11RectIsEmpty(intersection))
                continue;

            if (ret.y < dpy_rect.y) {
                ret.y = dpy_rect.y;
                break;
            }

            if (ret.y + title_rect.height > dpy_rect.y + dpy_rect.height - dock_bottom_height) {
                ret.y = (dpy_rect.y + dpy_rect.height - title_rect.height - dock_bottom_height);
                break;
            }
        }
    }

    pixman_region32_fini(&win_int);
    pixman_region32_fini(&win_region);
    pixman_region32_fini(&title_region);
    pixman_region32_fini(&dock_region);

    DB("        ret: %d,%d %dx%d", ret.x, ret.y, ret.width, ret.height);
    return ret;
}

- (X11Rect) head_containing_point:(X11Point)p
{
    int i;

    if (_head_count == 0)
        return X11RectMake(0, 0, _width, _height);

    for (i = 0; i < _head_count; i++) {
        if (X11RectContainsPoint(_heads[i], p))
            return _heads[i];
    }

    return _main_head;
}

- (X11Rect) zoomed_rect:(X11Point)xp {
    X11Rect ret;

    ret = [self head_containing_point:xp];

    /* In rootless mode we share the display with the dock, so trim off
       whatever part of the head it covers.  The menu bar is not ours to
       worry about; the server has already left it out of the X screen. */
    if (rootless)
        ret = [self rect_excluding_dock:ret];

    DB("ret: (%d,%d %dx%d)", ret.x, ret.y, ret.width, ret.height);
    return ret;
}

- (X11Rect) zoomed_rect
{
    return [self zoomed_rect:X11RectOrigin(_main_head)];
}

- (X11Point) center_on_head:(X11Point)p
{
    X11Point q;
    int i;

    q.x = _width / 2;
    q.y = _height / 3;

    for (i = 0; i < _head_count; i++)
    {
        if (X11RectContainsPoint (_heads[i], p))
        {
            q.x = _heads[i].x + _heads[i].width / 2;
            q.y = _heads[i].y + _heads[i].height / 3;
            break;
        }
    }

    return q;
}

- (void) disable_update
{
    if (_updates_disabled)
        return;

    XAppleWMDisableUpdate (x_dpy, _id);

    _updates_disabled = YES;
}

- (void) reenable_update
{
    if (!_updates_disabled)
        return;

    XAppleWMReenableUpdate (x_dpy, _id);

    _updates_disabled = NO;
}

- (void) raise_all
{
    x_list *order = NULL, *node;
    unsigned char *flags;
    size_t count;

    /* Keep the layers. The stable sort keeps the stacking order inside one layer. */
    for (node = _stacking_list; node != NULL; node = node->next)
    {
        x_window *w = node->data;

        if (!w->_removed && !w->_deleted)
            order = x_list_prepend (order, w);
    }
    order = x_list_sort (x_list_reverse (order), window_level_less);

    /* restack_layers compares against the stacking list, so the list follows the new X order. */
    x_list_free (_stacking_list);
    _stacking_list = order;

    count = x_list_length (_stacking_list);
    if (count > 0)
    {
        flags = alloca (count);
        memset (flags, QWM_RS_MOVED, count);
        [self restack_sorted:flags raise_ok:YES];
    }

    [self update_net_client_list_stacking];
}

- (void) hide_all
{
    [self foreach_window:@selector (do_hide)];
}

- (void) show_all:(BOOL)flag
{
    if (!flag)
        [self foreach_window:@selector (do_unhide)];
    else
        [self foreach_window:@selector (show)];
}

- (void) foreach_window:(SEL)selector
{
    x_list *node;
    x_window *w;

    for (node = _window_list; node != NULL; node = node->next)
    {
        w = node->data;
        [w performSelector:selector];
    }
}

- (x_window *) find_window_at:(X11Point)p slop:(int)epsilon
{
    int epsilon_squared = epsilon * epsilon;
    x_list *node;
    x_window *w;
    int dx, dy;

    for (node = _window_list; node != NULL; node = node->next)
    {
        w = node->data;

        dx = p.x - w->_current_frame.x;
        dy = p.y - w->_current_frame.y;

        if (dx * dx + dy * dy <= epsilon_squared)
            return w;
    }

    return nil;
}

/* OK, This is straight up hell for incompatible coordinate systems.
 *
 * [NSScreen visibleFrame] and [NSScreen frame] return rects with origins in the
 * lower left (y increases upward) of the mainScreen (menu bar).
 *
 * CG's screen origin is the upper-left (y increases downward) of the mainScreen (menubar)
 *
 * X11's screen origin is the upper-left of the upper-left-most screen
 *
 * X11Rect's origin point is the upper-left
 * CGRect's origin point is the upper-left
 * NSRect's origin point is the lower-left
 */

- (X11Point) CGToX11Point:(CGPoint)p {
    X11Point ret;
    ret.x = p.x - _x;
    ret.y = p.y - _y;
    return ret;
}

- (X11Point) NSToX11Point:(NSPoint)p {
    NSRect fr = [[NSScreen mainScreen] frame];
    X11Point ret;
    ret.x = p.x - _x;
    ret.y = (fr.size.height - p.y) - _y;
    return ret;
}

- (X11Rect) CGToX11Rect:(CGRect)r {
    X11Rect ret;
    ret.x = r.origin.x - _x;
    ret.y = r.origin.y - _y;
    ret.width = r.size.width;
    ret.height = r.size.height;
    return ret;
}

- (X11Rect) NSToX11Rect:(NSRect)r {
    NSRect fr = [[NSScreen mainScreen] frame];
    X11Rect ret;
    ret.x = r.origin.x - _x;
    ret.y = fr.size.height - (r.size.height + r.origin.y + _y);
    ret.width = r.size.width;
    ret.height = r.size.height;
    return ret;
}

- (CGPoint) X11ToCGPoint:(X11Point)p {
    return CGPointMake(p.x + _x, p.y + _y);
}

- (NSPoint) X11ToNSPoint:(X11Point)p {
    NSRect fr = [[NSScreen mainScreen] frame];
    return NSMakePoint(p.x + _x,
                       fr.size.height - p.y - _y);
}

- (CGRect) X11ToCGRect:(X11Rect)r {
    return CGRectMake(r.x + _x, r.y + _y, r.width, r.height);
}

- (NSRect) X11ToNSRect:(X11Rect)r {
    NSRect fr = [[NSScreen mainScreen] frame];
    return NSMakeRect(r.x + _x,
                      fr.size.height - (r.height + r.y + _y),
                      r.width,
                      r.height);
}

@end
