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
