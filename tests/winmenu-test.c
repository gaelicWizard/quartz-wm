/* winmenu-test.c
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

#include <limits.h>
#include <stdio.h>

#include "winmenu.h"

static int failures;

#define CHECK(cond) do {                                                \
        if (!(cond)) {                                                  \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            failures++;                                                 \
        }                                                               \
    } while (0)

static void
test_index (void)
{
    static const unsigned char unnamed_first[] = { 0, 1, 1 };
    static const unsigned char none[] = { 0, 0 };
    static const unsigned char after_removal[] = { 1, 1 };

    /* Unnamed windows are omitted without shifting later items' positions. */
    CHECK (qwm_menu_item_index (unnamed_first, 3, 0) == -1);
    CHECK (qwm_menu_item_index (unnamed_first, 3, 1) == 0);
    CHECK (qwm_menu_item_index (unnamed_first, 3, 2) == 1);
    CHECK (qwm_menu_item_position (unnamed_first, 3, 0) == 1);
    CHECK (qwm_menu_item_position (unnamed_first, 3, 1) == 2);

    /* Out of range. */
    CHECK (qwm_menu_item_position (unnamed_first, 3, -1) == -1);
    CHECK (qwm_menu_item_position (unnamed_first, 3, 2) == -1);
    CHECK (qwm_menu_item_position (unnamed_first, 3, INT_MAX) == -1);
    CHECK (qwm_menu_item_index (unnamed_first, 3, -1) == -1);
    CHECK (qwm_menu_item_index (unnamed_first, 3, 3) == -1);

    /* No items, no list. */
    CHECK (qwm_menu_item_position (none, 2, 0) == -1);
    CHECK (qwm_menu_item_index (none, 2, 0) == -1);
    CHECK (qwm_menu_item_position (unnamed_first, 0, 0) == -1);
    CHECK (qwm_menu_item_index (unnamed_first, 0, 0) == -1);
    CHECK (qwm_menu_item_position (NULL, 3, 0) == -1);
    CHECK (qwm_menu_item_index (NULL, 3, 1) == -1);

    /* The unnamed window of unnamed_first is gone. */
    CHECK (qwm_menu_item_position (after_removal, 2, 1) == 1);
    CHECK (qwm_menu_item_index (after_removal, 2, 1) == 1);
}

static void
test_fit (void)
{
    unsigned char named[4];

    {
        static const long len[] = { -1, -1 };
        CHECK (qwm_menu_fit (len, 2, 100, named) == 0);
        CHECK (named[0] == 0 && named[1] == 0);
    }
    {
        static const long len[] = { 3, 4, 5 };
        CHECK (qwm_menu_fit (len, 3, 100, named) == 3);
        CHECK (named[0] == 1 && named[1] == 1 && named[2] == 1);

        /* An exact fit: 5 + 6 + 7 bytes. */
        CHECK (qwm_menu_fit (len, 3, 18, named) == 3);
        CHECK (named[2] == 1);

        /* The last item does not fit. */
        CHECK (qwm_menu_fit (len, 3, 17, named) == 2);
        CHECK (named[0] == 1 && named[1] == 1 && named[2] == 0);
    }
    {
        /* Once an item overflows the budget, all subsequent items are omitted even if shorter. */
        static const long len[] = { 3, -1, 50, 1 };
        CHECK (qwm_menu_fit (len, 4, 20, named) == 1);
        CHECK (named[0] == 1 && named[1] == 0 && named[2] == 0 && named[3] == 0);
    }
    {
        static const long len[] = { 0 };
        CHECK (qwm_menu_fit (len, 0, 100, named) == 0);
        CHECK (qwm_menu_fit (NULL, 1, 100, named) == 0);
        CHECK (qwm_menu_fit (len, 1, 100, NULL) == 0);
        CHECK (qwm_menu_fit (len, 1, 1, named) == 0);
        CHECK (named[0] == 0);
        CHECK (qwm_menu_fit (len, 1, 100, named) == 1);
        CHECK (named[0] == 1);
    }
    {
        static const long len[] = { LONG_MAX };
        CHECK (qwm_menu_fit (len, 1, 100, named) == 0);
        CHECK (named[0] == 0);
    }
}

int
main (void)
{
    test_index ();
    test_fit ();

    if (failures)
    {
        fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    return 0;
}
