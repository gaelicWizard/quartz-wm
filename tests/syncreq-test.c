/* syncreq-test.c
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
#include <string.h>

#include "syncreq.h"

static int failures;

#define CHECK(cond) do {                                                \
        if (!(cond)) {                                                  \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            failures++;                                                 \
        }                                                               \
    } while (0)

static struct qwm_sync
ready (void)
{
    struct qwm_sync s;

    memset (&s, 0, sizeof s);
    s.supported = 1;
    s.counter = 0x400001;
    return s;
}

static void
test_begin (void)
{
    struct qwm_sync s = ready ();

    CHECK(qwm_sync_begin (&s) == 1);
    CHECK(s.pending);
    s.pending = 0;
    CHECK(qwm_sync_begin (&s) == 2);
    s.pending = 0;
    CHECK(qwm_sync_begin (&s) == 3);

    /* The value is never 0. */
    s = ready ();
    s.serial = -1;
    CHECK(qwm_sync_begin (&s) == 1);
}

static void
test_can_request (void)
{
    struct qwm_sync s = ready ();

    CHECK(qwm_sync_can_request (&s));

    s.counter = 0;
    CHECK(!qwm_sync_can_request (&s));

    s = ready ();
    s.supported = 0;
    CHECK(!qwm_sync_can_request (&s));

    s = ready ();
    qwm_sync_begin (&s);
    CHECK(!qwm_sync_can_request (&s));

    CHECK(qwm_sync_timeout (&s, s.serial));
    CHECK(!qwm_sync_can_request (&s));
}

static void
test_alarm (void)
{
    struct qwm_sync s = ready ();
    int64_t v;

    v = qwm_sync_begin (&s);
    CHECK(qwm_sync_alarm (&s, v - 1) == QWM_SYNC_IGNORE);
    CHECK(s.pending);
    CHECK(qwm_sync_alarm (&s, v) == QWM_SYNC_ANSWERED);
    CHECK(!s.pending);
    CHECK(qwm_sync_alarm (&s, v) == QWM_SYNC_IGNORE);

    /* A counter value greater than serial also satisfies the request. */
    v = qwm_sync_begin (&s);
    CHECK(qwm_sync_alarm (&s, v + 1) == QWM_SYNC_ANSWERED);
    CHECK(s.serial == v + 1);
}

static void
test_timeout (void)
{
    struct qwm_sync s = ready ();
    int64_t first, second;

    first = qwm_sync_begin (&s);
    CHECK(qwm_sync_alarm (&s, first) == QWM_SYNC_ANSWERED);
    second = qwm_sync_begin (&s);

    /* A stale timer must not time out a newer request. */
    CHECK(!qwm_sync_timeout (&s, first));
    CHECK(s.pending);

    CHECK(qwm_sync_timeout (&s, second));
    CHECK(!s.pending);
    CHECK(s.timed_out);
    CHECK(!qwm_sync_timeout (&s, second));

    /* Late replies below serial are ignored; at or above serial resume requests. */
    CHECK(qwm_sync_alarm (&s, second - 1) == QWM_SYNC_IGNORE);
    CHECK(s.timed_out);
    CHECK(!qwm_sync_can_request (&s));
    CHECK(qwm_sync_alarm (&s, second) == QWM_SYNC_CAUGHT_UP);
    CHECK(!s.timed_out);
    CHECK(qwm_sync_can_request (&s));

    /* A late reply ahead of serial resumes requests and advances serial. */
    second = qwm_sync_begin (&s);
    CHECK(qwm_sync_timeout (&s, second));
    CHECK(qwm_sync_alarm (&s, second + 5) == QWM_SYNC_CAUGHT_UP);
    CHECK(!s.timed_out);
    CHECK(s.serial == second + 5);
    CHECK(qwm_sync_can_request (&s));
}

static void
test_release_and_counter (void)
{
    struct qwm_sync s = ready ();
    int64_t v;

    v = qwm_sync_begin (&s);
    qwm_sync_timeout (&s, v);
    qwm_sync_begin (&s);
    s.timed_out = 1;
    qwm_sync_release (&s);
    CHECK(!s.pending);
    CHECK(s.timed_out);

    /* Setting the same counter leaves state unchanged. */
    qwm_sync_set_counter (&s, s.counter);
    CHECK(s.timed_out);

    s.pending = 1;
    v = s.serial;
    qwm_sync_set_counter (&s, 0x400002);
    CHECK(s.counter == 0x400002);
    CHECK(!s.pending);
    CHECK(!s.timed_out);
    CHECK(s.serial == v);

    qwm_sync_set_counter (&s, 0);
    CHECK(s.counter == 0);
    CHECK(!qwm_sync_can_request (&s));
}

static void
test_64bit (void)
{
    struct qwm_sync s = ready ();
    int64_t v;

    s.serial = 0xffffffff;
    v = qwm_sync_begin (&s);
    CHECK(v == 0x100000000LL);
    CHECK(qwm_sync_low (v) == 0);
    CHECK(qwm_sync_high (v) == 1);
    CHECK(qwm_sync_value (1, 0) == v);
    CHECK(qwm_sync_value (0, 0xffffffffu) == 0xffffffffLL);
    CHECK(qwm_sync_alarm (&s, 0xffffffffLL) == QWM_SYNC_IGNORE);
    CHECK(s.pending);

    CHECK(qwm_sync_low (-2) == 0xfffffffeu);
    CHECK(qwm_sync_high (-2) == -1);
    CHECK(qwm_sync_value (-1, 0xfffffffeu) == -2);

    CHECK(qwm_sync_value (qwm_sync_high (INT64_MIN), qwm_sync_low (INT64_MIN)) == INT64_MIN);
    CHECK(qwm_sync_value (qwm_sync_high (INT64_MAX), qwm_sync_low (INT64_MAX)) == INT64_MAX);
}

static void
test_counter_ahead (void)
{
    struct qwm_sync s = ready ();

    s.serial = 2;
    CHECK(qwm_sync_begin (&s) == 3);
    CHECK(qwm_sync_alarm (&s, 8) == QWM_SYNC_ANSWERED);
    CHECK(s.serial == 8);
    CHECK(qwm_sync_begin (&s) == 9);

    s = ready ();
    s.serial = 4;
    CHECK(qwm_sync_alarm (&s, 20) == QWM_SYNC_IGNORE);
    CHECK(s.serial == 20);
}

static void
test_int64_max (void)
{
    struct qwm_sync s = ready ();

    s.serial = 3;
    CHECK(qwm_sync_begin (&s) == 4);
    CHECK(qwm_sync_alarm (&s, INT64_MAX) == QWM_SYNC_ANSWERED);
    CHECK(s.serial == INT64_MAX);
    CHECK(!qwm_sync_can_request (&s));

    qwm_sync_set_counter (&s, 0x400002);
    CHECK(s.serial == 0);
    CHECK(qwm_sync_can_request (&s));
}

int
main (void)
{
    test_begin ();
    test_can_request ();
    test_alarm ();
    test_timeout ();
    test_release_and_counter ();
    test_64bit ();
    test_counter_ahead ();
    test_int64_max ();

    if (failures)
    {
        fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    return 0;
}
