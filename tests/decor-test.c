/* decor-test.c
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

#include <stdio.h>

#include "decor.h"

static int failures;

#define CHECK(cond) do {                                                \
        if (!(cond)) {                                                  \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            failures++;                                                 \
        }                                                               \
    } while (0)

/* Atom values for the test. Any distinct values work. */
enum {
    A_COMBO = 100, A_DND, A_DROPDOWN, A_NOTIFICATION, A_POPUP, A_TOOLTIP, A_DESKTOP, A_DIALOG, A_DOCK, A_NORMAL,
    A_SPLASH, A_MENU, A_TOOLBAR, A_UTILITY, A_UNKNOWN,
};

static const struct qwm_window_type table[] = {
    { A_COMBO, QWM_WINDOW_KIND_POPUP },
    { A_DND, QWM_WINDOW_KIND_POPUP },
    { A_DROPDOWN, QWM_WINDOW_KIND_POPUP },
    { A_NOTIFICATION, QWM_WINDOW_KIND_POPUP },
    { A_POPUP, QWM_WINDOW_KIND_POPUP },
    { A_TOOLTIP, QWM_WINDOW_KIND_POPUP },
    { A_DESKTOP, QWM_WINDOW_KIND_DESKTOP },
    { A_DIALOG, QWM_WINDOW_KIND_DIALOG },
    { A_DOCK, QWM_WINDOW_KIND_DOCK },
    { A_NORMAL, QWM_WINDOW_KIND_NORMAL },
    { A_SPLASH, QWM_WINDOW_KIND_SPLASH },
    { A_MENU, QWM_WINDOW_KIND_TORN_OFF },
    { A_TOOLBAR, QWM_WINDOW_KIND_TORN_OFF },
    { A_UTILITY, QWM_WINDOW_KIND_UTILITY },
};

#define N_TABLE ((int) (sizeof (table) / sizeof (table[0])))

static qwm_window_kind
kind_of (const long *types, int n, int transient)
{
    return qwm_window_kind_for_types (types, n, table, N_TABLE, transient);
}

static void
test_kind (void)
{
    const long unknown_utility[] = { A_UNKNOWN, A_UTILITY };
    const long dialog_utility[] = { A_DIALOG, A_UTILITY };
    const long normal[] = { A_NORMAL };
    const long unknown[] = { A_UNKNOWN };
    int i;

    CHECK(kind_of (NULL, 0, 0) == QWM_WINDOW_KIND_NORMAL);
    CHECK(kind_of (NULL, 0, 1) == QWM_WINDOW_KIND_DIALOG);
    CHECK(kind_of (unknown, 1, 0) == QWM_WINDOW_KIND_NORMAL);
    CHECK(kind_of (unknown, 1, 1) == QWM_WINDOW_KIND_DIALOG);
    CHECK(kind_of (unknown_utility, 2, 0) == QWM_WINDOW_KIND_UTILITY);
    CHECK(kind_of (dialog_utility, 2, 0) == QWM_WINDOW_KIND_DIALOG);
    CHECK(kind_of (normal, 1, 1) == QWM_WINDOW_KIND_NORMAL);

    for (i = 0; i < N_TABLE; i++)
        CHECK(kind_of (&table[i].atom, 1, 1) == table[i].kind);
}

static void
test_motif (void)
{
    const long none[4] = { 0, 0, 0, 0 };
    const long decor_0[4] = { 2, 0, 0, 0 };
    const long decor_border[4] = { 2, 0, 2, 0 };
    const long decor_resizeh[4] = { 2, 0, 4, 0 };
    const long decor_all[4] = { 2, 0, 1, 0 };
    const long decor_title[4] = { 2, 0, 8, 0 };
    const long func_0[4] = { 1, 0, 0, 0 };
    const long func_all[4] = { 1, 1, 0, 0 };
    const long func_maximize[4] = { 1, 16, 0, 0 };
    const long func_move[4] = { 1, 4, 0, 0 };
    const long decor_flag_clear[4] = { 1, 0, 0, 0 };

    CHECK(!qwm_motif_hides_title (none));
    CHECK(!qwm_motif_hides_zoom (none));

    CHECK(qwm_motif_hides_title (decor_0));
    CHECK(qwm_motif_hides_title (decor_border));
    CHECK(qwm_motif_hides_title (decor_resizeh));
    CHECK(!qwm_motif_hides_title (decor_all));
    CHECK(!qwm_motif_hides_title (decor_title));
    CHECK(!qwm_motif_hides_title (decor_flag_clear));

    CHECK(qwm_motif_hides_zoom (func_0));
    CHECK(qwm_motif_hides_zoom (func_move));
    CHECK(!qwm_motif_hides_zoom (func_all));
    CHECK(!qwm_motif_hides_zoom (func_maximize));
    CHECK(!qwm_motif_hides_zoom (decor_0));
}

static void
test_decor (void)
{
    static const struct {
        qwm_window_kind kind;
        qwm_decor shown, hidden;
    } cases[] = {
        { QWM_WINDOW_KIND_NORMAL, QWM_DECOR_LARGE, QWM_DECOR_NONE },
        { QWM_WINDOW_KIND_DIALOG, QWM_DECOR_LARGE, QWM_DECOR_NONE },
        { QWM_WINDOW_KIND_POPUP, QWM_DECOR_NONE, QWM_DECOR_NONE },
        { QWM_WINDOW_KIND_DESKTOP, QWM_DECOR_NONE, QWM_DECOR_NONE },
        { QWM_WINDOW_KIND_DOCK, QWM_DECOR_NONE, QWM_DECOR_NONE },
        { QWM_WINDOW_KIND_SPLASH, QWM_DECOR_NONE, QWM_DECOR_NONE },
        { QWM_WINDOW_KIND_TORN_OFF, QWM_DECOR_SMALL, QWM_DECOR_SMALL },
        { QWM_WINDOW_KIND_UTILITY, QWM_DECOR_SMALL, QWM_DECOR_SMALL },
    };
    size_t i;

    for (i = 0; i < sizeof (cases) / sizeof (cases[0]); i++)
    {
        CHECK(qwm_frame_decor (cases[i].kind, 0) == cases[i].shown);
        CHECK(qwm_frame_decor (cases[i].kind, 1) == cases[i].hidden);
    }
}

static void
test_allows_zoom (void)
{
    CHECK(!qwm_allows_zoom (QWM_WINDOW_KIND_DIALOG, 0));
    CHECK(!qwm_allows_zoom (QWM_WINDOW_KIND_DIALOG, 1));
    CHECK(qwm_allows_zoom (QWM_WINDOW_KIND_NORMAL, 0));
    CHECK(!qwm_allows_zoom (QWM_WINDOW_KIND_NORMAL, 1));
    CHECK(qwm_allows_zoom (QWM_WINDOW_KIND_UTILITY, 0));
    CHECK(!qwm_allows_zoom (QWM_WINDOW_KIND_UTILITY, 1));
    CHECK(qwm_allows_zoom (QWM_WINDOW_KIND_TORN_OFF, 0));
    CHECK(!qwm_allows_zoom (QWM_WINDOW_KIND_TORN_OFF, 1));
}

static void
test_strip (void)
{
    CHECK(qwm_position_strip_height (22, 1, 22, 300) == 22);
    CHECK(qwm_position_strip_height (16, 1, 22, 300) == 16);
    CHECK(qwm_position_strip_height (16, 0, 22, 300) == 16);
    CHECK(qwm_position_strip_height (0, 1, 22, 300) == 22);
    CHECK(qwm_position_strip_height (0, 1, 22, 10) == 10);
    CHECK(qwm_position_strip_height (0, 0, 22, 300) == 0);
    CHECK(qwm_position_strip_height (0, 1, 22, 0) == 0);
    CHECK(qwm_position_strip_height (0, 1, 0, 300) == 0);
    CHECK(qwm_position_strip_height (0, 1, -1, 300) == 0);
}

int
main (void)
{
    test_kind ();
    test_motif ();
    test_decor ();
    test_allows_zoom ();
    test_strip ();

    if (failures)
    {
        fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    return 0;
}
