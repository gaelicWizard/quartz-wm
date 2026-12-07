/* decor.c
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

#include "decor.h"

/* _MOTIF_WM_HINTS fields. */
#define MWM_HINTS_FUNCTIONS     (1L << 0)
#define MWM_HINTS_DECORATIONS   (1L << 1)
#define MWM_FUNC_ALL            (1L << 0)
#define MWM_FUNC_MAXIMIZE       (1L << 4)
#define MWM_DECOR_ALL           (1L << 0)
#define MWM_DECOR_TITLE         (1L << 3)

qwm_window_kind
qwm_window_kind_for_types (const long *types, int n_types, const struct qwm_window_type *table, int n_table,
                           int transient)
{
    int i, j;

    for (i = 0; i < n_types; i++)
    {
        for (j = 0; j < n_table; j++)
        {
            if (table[j].atom == types[i])
                return table[j].kind;
        }
    }

    return transient ? QWM_WINDOW_KIND_DIALOG : QWM_WINDOW_KIND_NORMAL;
}

int
qwm_motif_hides_title (const long hints[4])
{
    return (hints[0] & MWM_HINTS_DECORATIONS) && !(hints[2] & (MWM_DECOR_ALL | MWM_DECOR_TITLE));
}

int
qwm_motif_hides_zoom (const long hints[4])
{
    return (hints[0] & MWM_HINTS_FUNCTIONS) && !(hints[1] & (MWM_FUNC_ALL | MWM_FUNC_MAXIMIZE));
}

qwm_decor
qwm_frame_decor (qwm_window_kind kind, int motif_hides_title)
{
    switch (kind)
    {
    case QWM_WINDOW_KIND_POPUP:
    case QWM_WINDOW_KIND_DESKTOP:
    case QWM_WINDOW_KIND_DOCK:
    case QWM_WINDOW_KIND_SPLASH:
        return QWM_DECOR_NONE;
    case QWM_WINDOW_KIND_TORN_OFF:
    case QWM_WINDOW_KIND_UTILITY:
        return QWM_DECOR_SMALL;
    case QWM_WINDOW_KIND_NORMAL:
    case QWM_WINDOW_KIND_DIALOG:
        break;
    }

    return motif_hides_title ? QWM_DECOR_NONE : QWM_DECOR_LARGE;
}

int
qwm_position_strip_height (int title_height, int movable, int nominal_height, int frame_height)
{
    if (title_height > 0)
        return title_height;
    if (!movable || frame_height <= 0 || nominal_height <= 0)
        return 0;
    return nominal_height < frame_height ? nominal_height : frame_height;
}

int
qwm_allows_zoom (qwm_window_kind kind, int motif_hides_zoom)
{
    return kind != QWM_WINDOW_KIND_DIALOG && !motif_hides_zoom;
}
