/* attention-test.c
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

#include "attention.h"

static int failures;

#define CHECK(cond) do {                                                \
        if (!(cond)) {                                                  \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            failures++;                                                 \
        }                                                               \
    } while (0)

static void
test_demands (void)
{
    struct qwm_attention a = {0};

    CHECK(qwm_attention_change_demands (&a, QWM_NET_WM_STATE_ADD, 0) == 1);
    CHECK(a.demands);
    CHECK(qwm_attention_change_demands (&a, QWM_NET_WM_STATE_ADD, 0) == 0);
    CHECK(qwm_attention_level_of (&a, 0) == QWM_ATTENTION_INFORMATIONAL);
    CHECK(qwm_attention_level_of (&a, 1) == QWM_ATTENTION_INFORMATIONAL);
    CHECK(qwm_attention_change_demands (&a, QWM_NET_WM_STATE_REMOVE, 0) == 1);
    CHECK(!a.demands);
    CHECK(qwm_attention_change_demands (&a, QWM_NET_WM_STATE_REMOVE, 0) == 0);
    CHECK(qwm_attention_level_of (&a, 0) == QWM_ATTENTION_NONE);

    CHECK(qwm_attention_change_demands (&a, QWM_NET_WM_STATE_TOGGLE, 0) == 1);
    CHECK(a.demands);
    CHECK(qwm_attention_change_demands (&a, QWM_NET_WM_STATE_TOGGLE, 0) == 1);
    CHECK(!a.demands);

    /* A window that has the attention now does not ask for it. */
    CHECK(qwm_attention_change_demands (&a, QWM_NET_WM_STATE_ADD, 1) == 0);
    CHECK(qwm_attention_change_demands (&a, QWM_NET_WM_STATE_TOGGLE, 1) == 0);
    CHECK(!a.demands);
    CHECK(qwm_attention_change_demands (&a, QWM_NET_WM_STATE_ADD, 0) == 1);
    CHECK(qwm_attention_change_demands (&a, QWM_NET_WM_STATE_ADD, 1) == 0);
    CHECK(a.demands);
    CHECK(qwm_attention_change_demands (&a, QWM_NET_WM_STATE_REMOVE, 1) == 1);
    CHECK(!a.demands);
    CHECK(qwm_attention_change_demands (&a, QWM_NET_WM_STATE_ADD, 0) == 1);
    CHECK(qwm_attention_change_demands (&a, QWM_NET_WM_STATE_TOGGLE, 1) == 1);
    CHECK(!a.demands);

    /* Unknown actions change nothing. */
    CHECK(qwm_attention_change_demands (&a, 3, 0) == 0);
    CHECK(qwm_attention_change_demands (&a, -1, 0) == 0);
    CHECK(!a.demands);
    a.demands = 1;
    CHECK(qwm_attention_change_demands (&a, 3, 0) == 0);
    CHECK(a.demands);
}

static void
test_seen (void)
{
    struct qwm_attention a = {0};

    CHECK(qwm_attention_seen (&a) == 0);
    a.demands = 1;
    CHECK(qwm_attention_seen (&a) == 1);
    CHECK(!a.demands);
    CHECK(qwm_attention_seen (&a) == 0);

    qwm_attention_set_urgent (&a, 1, 0);
    CHECK(qwm_attention_level_of (&a, 0) == QWM_ATTENTION_INFORMATIONAL);
    CHECK(qwm_attention_seen (&a) == 0);
    CHECK(a.urgent_seen);
    CHECK(qwm_attention_level_of (&a, 0) == QWM_ATTENTION_NONE);
}

static void
test_urgent (void)
{
    struct qwm_attention a = {0};

    /* Non-boolean nonzero values (such as XUrgencyHint = 256) normalize cleanly. */
    qwm_attention_set_urgent (&a, 256, 0);
    CHECK(a.urgent && !a.urgent_seen);
    CHECK(qwm_attention_level_of (&a, 0) == QWM_ATTENTION_INFORMATIONAL);
    CHECK(qwm_attention_level_of (&a, 1) == QWM_ATTENTION_CRITICAL);

    /* Set while the window has the attention: no request. */
    qwm_attention_set_urgent (&a, 0, 0);
    CHECK(!a.urgent && !a.urgent_seen);
    CHECK(qwm_attention_level_of (&a, 1) == QWM_ATTENTION_NONE);
    qwm_attention_set_urgent (&a, 1, 1);
    CHECK(a.urgent && a.urgent_seen);
    CHECK(qwm_attention_level_of (&a, 1) == QWM_ATTENTION_NONE);

    /* A repeat of the bit after the user saw the window does not ask again. */
    qwm_attention_set_urgent (&a, 1, 0);
    CHECK(qwm_attention_level_of (&a, 1) == QWM_ATTENTION_NONE);

    /* Clear and set asks again. */
    qwm_attention_set_urgent (&a, 0, 0);
    qwm_attention_set_urgent (&a, 1, 0);
    CHECK(qwm_attention_level_of (&a, 0) == QWM_ATTENTION_INFORMATIONAL);
}

static void
test_both (void)
{
    struct qwm_attention a = {0};

    qwm_attention_change_demands (&a, QWM_NET_WM_STATE_ADD, 0);
    qwm_attention_set_urgent (&a, 1, 0);
    CHECK(qwm_attention_level_of (&a, 0) == QWM_ATTENTION_INFORMATIONAL);
    CHECK(qwm_attention_level_of (&a, 1) == QWM_ATTENTION_CRITICAL);
    CHECK(qwm_attention_seen (&a) == 1);
    CHECK(qwm_attention_level_of (&a, 1) == QWM_ATTENTION_NONE);

    /* Clearing demands while unseen urgent remains keeps attention active. */
    qwm_attention_set_urgent (&a, 0, 0);
    qwm_attention_change_demands (&a, QWM_NET_WM_STATE_ADD, 0);
    qwm_attention_set_urgent (&a, 1, 0);
    CHECK(qwm_attention_change_demands (&a, QWM_NET_WM_STATE_REMOVE, 0) == 1);
    CHECK(qwm_attention_level_of (&a, 0) == QWM_ATTENTION_INFORMATIONAL);
    CHECK(qwm_attention_level_of (&a, 1) == QWM_ATTENTION_CRITICAL);

    /* The client clears the hint: the demand alone stays informational. */
    qwm_attention_change_demands (&a, QWM_NET_WM_STATE_ADD, 0);
    qwm_attention_set_urgent (&a, 0, 0);
    CHECK(qwm_attention_level_of (&a, 1) == QWM_ATTENTION_INFORMATIONAL);
}

static void
test_level_to_send (void)
{
    /* Nothing asked yet. */
    CHECK(qwm_attention_level_to_send (QWM_ATTENTION_NONE, QWM_ATTENTION_NONE, 0) == -1);
    /* A new ask, or a rise, goes out with its level. */
    CHECK(qwm_attention_level_to_send (QWM_ATTENTION_INFORMATIONAL, QWM_ATTENTION_NONE, 1) == QWM_ATTENTION_INFORMATIONAL);
    CHECK(qwm_attention_level_to_send (QWM_ATTENTION_INFORMATIONAL, QWM_ATTENTION_NONE, 0) == QWM_ATTENTION_INFORMATIONAL);
    CHECK(qwm_attention_level_to_send (QWM_ATTENTION_CRITICAL, QWM_ATTENTION_NONE, 1) == QWM_ATTENTION_CRITICAL);
    CHECK(qwm_attention_level_to_send (QWM_ATTENTION_CRITICAL, QWM_ATTENTION_INFORMATIONAL, 0) == QWM_ATTENTION_CRITICAL);
    /* A second ask at the same level starts a new Dock request. */
    CHECK(qwm_attention_level_to_send (QWM_ATTENTION_INFORMATIONAL, QWM_ATTENTION_INFORMATIONAL, 1) == QWM_ATTENTION_INFORMATIONAL);
    CHECK(qwm_attention_level_to_send (QWM_ATTENTION_INFORMATIONAL, QWM_ATTENTION_INFORMATIONAL, 0) == -1);
    CHECK(qwm_attention_level_to_send (QWM_ATTENTION_CRITICAL, QWM_ATTENTION_CRITICAL, 1) == QWM_ATTENTION_CRITICAL);
    CHECK(qwm_attention_level_to_send (QWM_ATTENTION_CRITICAL, QWM_ATTENTION_CRITICAL, 0) == -1);
    /* A fall without a new ask must not start a Dock request. */
    CHECK(qwm_attention_level_to_send (QWM_ATTENTION_INFORMATIONAL, QWM_ATTENTION_CRITICAL, 0) == QWM_ATTENTION_NONE);
    CHECK(qwm_attention_level_to_send (QWM_ATTENTION_NONE, QWM_ATTENTION_CRITICAL, 0) == QWM_ATTENTION_NONE);
    CHECK(qwm_attention_level_to_send (QWM_ATTENTION_NONE, QWM_ATTENTION_INFORMATIONAL, 1) == QWM_ATTENTION_NONE);
    /* An ask that ended before the call sends nothing. */
    CHECK(qwm_attention_level_to_send (QWM_ATTENTION_NONE, QWM_ATTENTION_NONE, 1) == -1);
    /* A fall with a new ask goes out with the new level. */
    CHECK(qwm_attention_level_to_send (QWM_ATTENTION_INFORMATIONAL, QWM_ATTENTION_CRITICAL, 1) == QWM_ATTENTION_INFORMATIONAL);
}

int
main (void)
{
    test_level_to_send ();
    test_demands ();
    test_seen ();
    test_urgent ();
    test_both ();

    if (failures)
    {
        fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    return 0;
}
