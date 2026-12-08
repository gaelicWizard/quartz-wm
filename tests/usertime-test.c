/* usertime-test.c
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

#include "usertime.h"

static int failures;

#define CHECK(cond) do {                                                \
        if (!(cond)) {                                                  \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            failures++;                                                 \
        }                                                               \
    } while (0)

#define FAR (1u << 30)

static void
test_compare (void)
{
    CHECK(qwm_time_before (1, 2));
    CHECK(!qwm_time_before (2, 1));
    CHECK(!qwm_time_before (5, 5));
    CHECK(qwm_time_before (0xfffffff0, 0x10));
    CHECK(!qwm_time_before (0x10, 0xfffffff0));

    CHECK(qwm_time_far (0, FAR));
    CHECK(!qwm_time_far (0, FAR - 1));
    CHECK(qwm_time_far (FAR, 0));
    CHECK(qwm_time_far (0, 0xc0000000u));
    CHECK(!qwm_time_far (0, 0xc0000001u));
    CHECK(!qwm_time_far (0xfffffff0, 0x10));
    CHECK(!qwm_time_far (5, 5));
}

static void
test_note (void)
{
    struct qwm_user_time u = {0};

    qwm_user_time_note (&u, 0);
    CHECK(!u.last_valid);

    qwm_user_time_note (&u, 1000);
    CHECK(u.last_valid && u.last == 1000);
    qwm_user_time_note (&u, 900);
    CHECK(u.last == 1000);
    qwm_user_time_note (&u, 0);
    CHECK(u.last == 1000);
    qwm_user_time_note (&u, 1001);
    CHECK(u.last == 1001);

    /* The server time wraps. */
    u.last = 0xfffffff0;
    qwm_user_time_note (&u, 0x10);
    CHECK(u.last == 0x10);

    /* A real event that far "before" LAST means that LAST is weeks old. */
    u.last = 0x80000000u;
    qwm_user_time_note (&u, 1);
    CHECK(u.last == 1);
}

static void
test_clamp (void)
{
    CHECK(qwm_user_time_clamp (2000, 1000) == 1000);
    CHECK(qwm_user_time_clamp (900, 1000) == 900);
    CHECK(qwm_user_time_clamp (1000, 1000) == 1000);
    CHECK(qwm_user_time_clamp (0x10, 0xfffffff0) == 0xfffffff0);
    CHECK(qwm_user_time_clamp (0xfffffff0, 0x10) == 0xfffffff0);
    CHECK(qwm_user_time_clamp (0x80000000u, 0) == 0);
}

static void
test_note_reported (void)
{
    struct qwm_user_time u = {0};

    qwm_user_time_note_reported (&u, 1000, 2000);
    CHECK(u.last_valid && u.last == 1000);

    /* A value in the future counts as the event time. */
    qwm_user_time_note_reported (&u, 0x40000000u, 3000);
    CHECK(u.last == 3000);

    /* A client value weeks before the event does not replace LAST. */
    u.last = 0x70000000u;
    qwm_user_time_note_reported (&u, 1, 0x70000010u);
    CHECK(u.last == 0x70000000u);

    /* A weeks-old LAST gives way to a value near the event time. */
    qwm_user_time_note_reported (&u, 0xb0000000u, 0xb0000010u);
    CHECK(u.last == 0xb0000000u);

    qwm_user_time_note_reported (&u, 0, 0xb0000020u);
    CHECK(u.last == 0xb0000000u);
}

static void
test_map (void)
{
    struct qwm_user_time u = {0};

    /* No reference yet. */
    CHECK(qwm_user_time_map (&u, 0, 0, 0, 1) == QWM_MAP_FOCUS);
    CHECK(qwm_user_time_map (&u, 1, 0, 0, 1) == QWM_MAP_NO_FOCUS);
    CHECK(qwm_user_time_map (&u, 1, 0, 1, 1) == QWM_MAP_FOCUS);
    CHECK(qwm_user_time_map (&u, 1, 500, 0, 1) == QWM_MAP_FOCUS);
    CHECK(qwm_user_time_map (&u, 1, 500, 0, 0) == QWM_MAP_FOCUS);

    qwm_user_time_note (&u, 1000);

    /* A window without a user time keeps today's behavior in all states. */
    CHECK(qwm_user_time_map (&u, 0, 0, 0, 1) == QWM_MAP_FOCUS);
    CHECK(qwm_user_time_map (&u, 0, 0, 0, 0) == QWM_MAP_FOCUS);
    CHECK(qwm_user_time_map (&u, 1, 0, 0, 1) == QWM_MAP_NO_FOCUS);
    CHECK(qwm_user_time_map (&u, 1, 0, 1, 1) == QWM_MAP_FOCUS);

    CHECK(qwm_user_time_map (&u, 1, 999, 0, 1) == QWM_MAP_REFUSE);
    CHECK(qwm_user_time_map (&u, 1, 999, 0, 0) == QWM_MAP_REFUSE);
    /* A click and the dialog that it opens share one time. */
    CHECK(qwm_user_time_map (&u, 1, 1000, 0, 1) == QWM_MAP_FOCUS);
    CHECK(qwm_user_time_map (&u, 1, 1001, 0, 1) == QWM_MAP_FOCUS);

    /* Two windows with one time get one decision, also after a note of that time. */
    CHECK(qwm_user_time_map (&u, 1, 1200, 0, 1) == QWM_MAP_FOCUS);
    qwm_user_time_note (&u, 1200);
    CHECK(qwm_user_time_map (&u, 1, 1200, 0, 1) == QWM_MAP_FOCUS);

    /* The user left XQuartz. */
    CHECK(qwm_user_time_map (&u, 1, 1300, 0, 0) == QWM_MAP_FOCUS);
    qwm_user_time_set_inactive (&u, 1300);
    CHECK(qwm_user_time_map (&u, 1, 1300, 0, 0) == QWM_MAP_REFUSE);
    CHECK(qwm_user_time_map (&u, 1, 1250, 0, 0) == QWM_MAP_REFUSE);
    CHECK(qwm_user_time_map (&u, 1, 1301, 0, 0) == QWM_MAP_FOCUS);
    CHECK(qwm_user_time_map (&u, 0, 0, 0, 0) == QWM_MAP_FOCUS);
    /* While XQuartz is active, the inactive time does not apply. */
    CHECK(qwm_user_time_map (&u, 1, 1300, 0, 1) == QWM_MAP_FOCUS);

    /* The wrap. */
    u.last = 0xffffff00;
    u.inactive_valid = 0;
    CHECK(qwm_user_time_map (&u, 1, 0x10, 0, 1) == QWM_MAP_FOCUS);
    CHECK(qwm_user_time_map (&u, 1, 0xfffffe00, 0, 1) == QWM_MAP_REFUSE);

    /* A pair 2^30 ms or more apart fails open. */
    u.last = 0x50000000u;
    CHECK(qwm_user_time_map (&u, 1, 0x50000000u - FAR, 0, 1) == QWM_MAP_FOCUS);
    CHECK(qwm_user_time_map (&u, 1, 0x50000000u - FAR + 1, 0, 1) == QWM_MAP_REFUSE);
    u.last_valid = 0;
    qwm_user_time_set_inactive (&u, 0x50000000u);
    CHECK(qwm_user_time_map (&u, 1, 0x50000000u - FAR, 0, 0) == QWM_MAP_FOCUS);
    CHECK(qwm_user_time_map (&u, 1, 0x50000000u - 1, 0, 0) == QWM_MAP_REFUSE);
}

static void
test_activate (void)
{
    struct qwm_user_time u = {0};

    CHECK(qwm_user_time_activate (&u, 1, 500, 0, 1) == QWM_ACTIVATE_HONOR);

    qwm_user_time_note (&u, 1000);

    CHECK(qwm_user_time_activate (&u, 0, 500, 0, 1) == QWM_ACTIVATE_HONOR);
    CHECK(qwm_user_time_activate (&u, 2, 500, 0, 1) == QWM_ACTIVATE_HONOR);
    CHECK(qwm_user_time_activate (&u, 3, 500, 0, 1) == QWM_ACTIVATE_HONOR);
    CHECK(qwm_user_time_activate (&u, 1, 0, 0, 1) == QWM_ACTIVATE_HONOR);
    CHECK(qwm_user_time_activate (&u, 1, 500, 1, 1) == QWM_ACTIVATE_HONOR);
    CHECK(qwm_user_time_activate (&u, 1, 500, 0, 1) == QWM_ACTIVATE_REFUSE);
    CHECK(qwm_user_time_activate (&u, 1, 1000, 0, 1) == QWM_ACTIVATE_HONOR);
    CHECK(qwm_user_time_activate (&u, 1, 1500, 0, 1) == QWM_ACTIVATE_HONOR);

    qwm_user_time_set_inactive (&u, 0);
    CHECK(!u.inactive_valid);

    qwm_user_time_set_inactive (&u, 1300);
    CHECK(qwm_user_time_activate (&u, 1, 1300, 0, 0) == QWM_ACTIVATE_REFUSE);
    CHECK(qwm_user_time_activate (&u, 1, 1300, 1, 0) == QWM_ACTIVATE_REFUSE);
    CHECK(qwm_user_time_activate (&u, 1, 1301, 0, 0) == QWM_ACTIVATE_HONOR);
    CHECK(qwm_user_time_activate (&u, 1, 1301, 1, 0) == QWM_ACTIVATE_HONOR);
    CHECK(qwm_user_time_activate (&u, 2, 1300, 0, 0) == QWM_ACTIVATE_HONOR);
    CHECK(qwm_user_time_activate (&u, 1, 1300, 0, 1) == QWM_ACTIVATE_HONOR);

    u.inactive_valid = 0;
    u.last = 0x50000000u;
    CHECK(qwm_user_time_activate (&u, 1, 0x50000000u - FAR, 0, 1) == QWM_ACTIVATE_HONOR);
}

static void
test_ring (void)
{
    struct qwm_id_ring r = {{0}, 0};
    unsigned long id;
    int i;

    qwm_id_ring_note (&r, 0);
    CHECK(r.n == 0);
    CHECK(!qwm_id_ring_has (&r, 0));

    for (id = 1; id <= QWM_ID_RING_SIZE; id++)
        qwm_id_ring_note (&r, id);
    CHECK(r.n == QWM_ID_RING_SIZE);
    CHECK(qwm_id_ring_has (&r, 1) && qwm_id_ring_has (&r, QWM_ID_RING_SIZE));

    /* A 65th id drops the oldest. */
    qwm_id_ring_note (&r, 100);
    CHECK(r.n == QWM_ID_RING_SIZE);
    CHECK(!qwm_id_ring_has (&r, 1));
    CHECK(qwm_id_ring_has (&r, 2) && qwm_id_ring_has (&r, 100));

    /* A repeated id is stored once and pushes no other id out. */
    for (i = 0; i < 100; i++)
        qwm_id_ring_note (&r, 100);
    CHECK(r.n == QWM_ID_RING_SIZE);
    CHECK(qwm_id_ring_has (&r, 2));

    /* A note of an old id makes it the newest, so the next new id drops another one. */
    qwm_id_ring_note (&r, 2);
    qwm_id_ring_note (&r, 101);
    CHECK(qwm_id_ring_has (&r, 2));
    CHECK(!qwm_id_ring_has (&r, 3));

    qwm_id_ring_forget (&r, 2);
    CHECK(!qwm_id_ring_has (&r, 2));
    CHECK(r.n == QWM_ID_RING_SIZE - 1);
    CHECK(r.ids[r.n - 1] == 101);
    qwm_id_ring_forget (&r, 2);
    CHECK(r.n == QWM_ID_RING_SIZE - 1);
}

int
main (void)
{
    test_compare ();
    test_note ();
    test_clamp ();
    test_note_reported ();
    test_map ();
    test_activate ();
    test_ring ();

    if (failures)
    {
        fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    return 0;
}
