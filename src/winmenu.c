/* winmenu.c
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

#include "winmenu.h"

#include <stddef.h>

int
qwm_menu_item_index (const unsigned char *named, int count, int position)
{
    int i, item = 0;

    if (named == NULL || count <= 0 || position < 0 || position >= count || !named[position])
        return -1;

    for (i = 0; i < position; i++)
        if (named[i])
            item++;

    return item;
}

int
qwm_menu_item_position (const unsigned char *named, int count, int item)
{
    int i;

    /* ITEM comes from an X event. */
    if (named == NULL || count <= 0 || item < 0)
        return -1;

    for (i = 0; i < count; i++)
    {
        if (!named[i])
            continue;
        if (item == 0)
            return i;
        item--;
    }

    return -1;
}
