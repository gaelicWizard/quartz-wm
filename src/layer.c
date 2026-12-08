/* layer.c
 *
 * Copyright (c) 2026 Apple Inc. All Rights Reserved.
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

#include <X11/X.h>
#include <X11/extensions/applewmconst.h>

#include "layer.h"

int
qwm_layer_change (struct qwm_layer *l, int below, long action)
{
    struct qwm_layer old = *l;
    unsigned want, have = below ? l->below : l->above;

    switch (action)
    {
    case 0:
        want = 0;
        break;
    case 1:
        want = 1;
        break;
    case 2:
        want = !have;
        break;
    default:
        return 0;
    }

    /* A window cannot be in both layers. The last request wins. */
    if (below)
    {
        l->below = want;
        if (want)
            l->above = 0;
    }
    else
    {
        l->above = want;
        if (want)
            l->below = 0;
    }
    return l->above != old.above || l->below != old.below;
}

int
qwm_layer_allowed (int type_level)
{
    /* The type of a utility, torn-off, dock or desktop window already sets its layer. */
    return type_level == AppleWMWindowLevelNormal;
}

int
qwm_layer_level (int type_level, struct qwm_layer l, int ancestor_above)
{
    if (!qwm_layer_allowed (type_level))
        return type_level;

    /* EWMH keeps a transient above its parent, so an ABOVE ancestor wins over the window's own BELOW. */
    if (l.above || ancestor_above)
        return AppleWMWindowLevelFloating;
    return type_level;
}

int
qwm_layer_in_below (int type_level, struct qwm_layer l, int ancestor_above)
{
    return qwm_layer_allowed (type_level) && l.below && !ancestor_above;
}

int
qwm_layer_rank (int level, int in_below)
{
    /* No AppleWM level is between Desktop and Normal, so BELOW is a rank at the Normal level. It is directly under
     * Normal, so the X window directly above a BELOW window has the same macOS level.
     */
    switch (level)
    {
    case AppleWMWindowLevelTornOff:
        return 2;
    case AppleWMWindowLevelFloating:
        return 1;
    case AppleWMWindowLevelNormal:
        return in_below ? -1 : 0;
    case AppleWMWindowLevelDock:
        return -2;
    case AppleWMWindowLevelDesktop:
        return -3;
    default:
        return 0;
    }
}

int
qwm_restack_span (const unsigned char *flags, int n, int raise_ok, int *out, int *raise)
{
    int i, k = -1, last = -1, a = -1, n_out = 0;

    *raise = 0;

    for (i = 0; i < n; i++)
    {
        if (flags[i] & QWM_RS_MOVED)
        {
            if (k < 0)
                k = i;
            last = i;
        }
    }
    if (k < 0)
        return 0;

    /* A frame that has no mapped X window above it comes in front of all applications. So the anchor is a mapped
     * window, and every other window goes below it.
     */
    for (i = k - 1; i >= 0 && a < 0; i--)
        if (flags[i] & QWM_RS_MAPPED)
            a = i;
    for (i = k; i <= last && a < 0; i++)
        if (flags[i] & QWM_RS_MAPPED)
            a = i;
    if (a < 0)
        return 0;

    *raise = (raise_ok && (flags[a] & QWM_RS_MOVED)) || (flags[a] & QWM_RS_FORCED);

    /* A returning window that stays in place keeps its old X place, so each mapped window after it goes below it. */
    if ((flags[a] & QWM_RS_RETURNING) && !*raise)
    {
        for (i = n - 1; i > last; i--)
        {
            if (flags[i] & QWM_RS_MAPPED)
            {
                last = i;
                break;
            }
        }
    }

    out[n_out++] = a;
    for (i = a + 1; i <= last; i++)
        if (!(flags[i] & QWM_RS_SKIP))
            out[n_out++] = i;
    return n_out;
}

/* Return the index of non-block entry I after removing all block entries. */
static int
rest_index (const struct qwm_rq_entry *e, int i)
{
    int j, r = 0;

    for (j = 0; j < i; j++)
        if (!e[j].block)
            r++;
    return r;
}

int
qwm_restack_request (const struct qwm_rq_entry *e, int n, int w, int s, long mode, int *order)
{
    int i, j, r, p, n_rest = 0, above_overlap = 0, below_overlap = 0, action = QWM_RQ_IGNORE;

    if (w < 0 || w >= n || !e[w].block || s < -1 || s >= n || s == w)
        return QWM_RQ_IGNORE;
    /* A window cannot go above or below its own dialog. */
    if (s >= 0 && e[s].block)
        return QWM_RQ_IGNORE;

    /* Exclude the block (a window is not occluded by its own dialogs) and other layers from wildcard overlap tests. */
    for (i = 0; i < n; i++)
    {
        if (e[i].block)
            continue;
        n_rest++;
        if (e[i].overlap && e[i].rank == e[w].rank)
        {
            if (i < w)
                above_overlap = 1;
            if (i > w)
                below_overlap = 1;
        }
    }

    /* Match X server WhereDoIGoInTheStack semantics; caller sets overlap only for on-screen windows. */
    switch (mode)
    {
    case Above:
        action = s < 0 ? QWM_RQ_TOP : QWM_RQ_ABOVE;
        break;
    case Below:
        action = s < 0 ? QWM_RQ_BOTTOM : QWM_RQ_BELOW;
        break;
    case TopIf:
        if (s >= 0 ? s < w && e[s].overlap : above_overlap)
            action = QWM_RQ_TOP;
        break;
    case BottomIf:
        if (s >= 0 ? s > w && e[s].overlap : below_overlap)
            action = QWM_RQ_BOTTOM;
        break;
    case Opposite:
        if (s >= 0)
        {
            if (e[s].overlap)
                action = s < w ? QWM_RQ_TOP : QWM_RQ_BOTTOM;
        }
        else if (above_overlap)
            action = QWM_RQ_TOP;
        else if (below_overlap)
            action = QWM_RQ_BOTTOM;
        break;
    }

    switch (action)
    {
    case QWM_RQ_TOP:
        p = 0;
        break;
    case QWM_RQ_BOTTOM:
        p = n_rest;
        break;
    case QWM_RQ_ABOVE:
        p = rest_index (e, s);
        break;
    case QWM_RQ_BELOW:
        p = rest_index (e, s) + 1;
        break;
    default:
        return QWM_RQ_IGNORE;
    }

    /* Keep the sibling's transient group intact by stepping past it; ORDER temporarily holds the non-block indices. */
    for (i = 0, r = 0; i < n; i++)
        if (!e[i].block)
            order[r++] = i;
    if (action == QWM_RQ_ABOVE)
        while (p > 0 && e[order[p - 1]].group)
            p--;
    if (action == QWM_RQ_BELOW)
        while (p < n_rest && e[order[p]].group)
            p++;

    /* Keep W above any same-layer ancestor (cross-layer ancestors are handled by the rank sort below). */
    for (i = 0, r = 0; i < n; i++)
    {
        if (e[i].block)
            continue;
        if (e[i].ancestor && e[i].rank == e[w].rank)
        {
            if (r < p)
                p = r;
            break;
        }
        r++;
    }

    /* Emit non-block windows above P, then W's dialogs above W, then the remaining non-block windows. */
    j = 0;
    for (i = 0, r = 0; i < n; i++)
        if (!e[i].block && r++ < p)
            order[j++] = i;
    for (i = 0; i < n; i++)
        if (e[i].block && i != w)
            order[j++] = i;
    order[j++] = w;
    for (i = 0, r = 0; i < n; i++)
        if (!e[i].block && r++ >= p)
            order[j++] = i;

    /* Stable insertion sort by rank preserves layer boundaries without allocation. */
    for (i = 1; i < n; i++)
    {
        int x = order[i];

        for (j = i; j > 0 && e[order[j - 1]].rank < e[x].rank; j--)
            order[j] = order[j - 1];
        order[j] = x;
    }

    return action;
}

int
qwm_restack_flags (const struct qwm_rq_entry *e, int n, const int *order, int action, int xquartz_active,
                   unsigned char *flags)
{
    int i, changed = 0, may_raise;

    if (action == QWM_RQ_IGNORE)
        return QWM_RF_NONE;

    /* Only the moved block may be raised above other applications, and only while XQuartz is active. */
    may_raise = xquartz_active && (action == QWM_RQ_TOP || action == QWM_RQ_ABOVE);

    for (i = 0; i < n; i++)
    {
        flags[i] = 0;
        if (order[i] != i)
        {
            flags[i] = QWM_RS_MOVED;
            changed = 1;
        }
        if (e[order[i]].block)
            flags[i] |= QWM_RS_MOVED | (may_raise ? QWM_RS_FORCED : 0);
    }

    if (changed)
        return QWM_RF_CHANGED;
    return may_raise ? QWM_RF_RAISE_ONLY : QWM_RF_NONE;
}

int
qwm_restack_lowered (const struct qwm_rq_entry *e, int n, int w, const int *order)
{
    int i;

    /* Ignore block members and other layers; only a same-layer window moving above W counts as lowering W. */
    for (i = 0; i < n && order[i] != w; i++)
        if (!e[order[i]].block && order[i] > w && e[order[i]].rank == e[w].rank)
            return 1;
    return 0;
}
