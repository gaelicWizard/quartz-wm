/* hung-test.c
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

#include "hung.h"

static int failures;

#define CHECK(cond) do {                                                \
        if (!(cond)) {                                                  \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            failures++;                                                 \
        }                                                               \
    } while (0)

static const pid_t ancestors[] = { 400, 300, 1 };

static struct qwm_hung_facts
local_facts (void)
{
    struct qwm_hung_facts f;

    memset (&f, 0, sizeof f);
    f.xres_pid = 1234;
    f.has_net_wm_pid = 1;
    f.net_wm_pid = 1234;
    f.host_matches = 1;
    f.self_pid = 500;
    f.server_pid = 200;
    f.ancestors = ancestors;
    f.n_ancestors = sizeof ancestors / sizeof ancestors[0];
    f.ancestors_complete = 1;
    f.has_proc_info = 1;
    f.proc_uid = 501;
    f.proc_ruid = 501;
    f.user_uid = 501;
    f.start_at_manage = 1700000000000000ULL;
    f.start_now = 1700000000000000ULL;
    return f;
}

static void
test_local (void)
{
    struct qwm_hung_facts f = local_facts ();

    CHECK(qwm_hung_is_local_process (&f) == 1);

    f.ancestors = NULL;
    f.n_ancestors = 0;
    CHECK(qwm_hung_is_local_process (&f) == 1);
}

static void
test_rules (void)
{
    static const pid_t bad_xres[] = { -1, 0, 1 };
    static const unsigned long bad_net[] = {
        0, 1, 0xFFFFFFFFUL, 0x80000000UL, (unsigned long) -1L, 1235,
    };
    struct qwm_hung_facts f;
    size_t i;

    for (i = 0; i < sizeof bad_xres / sizeof bad_xres[0]; i++)
    {
        f = local_facts ();
        f.xres_pid = bad_xres[i];
        f.net_wm_pid = (unsigned long) (long) bad_xres[i];
        CHECK(qwm_hung_is_local_process (&f) == 0);
    }

    f = local_facts ();
    f.has_net_wm_pid = 0;
    CHECK(qwm_hung_is_local_process (&f) == 0);

    for (i = 0; i < sizeof bad_net / sizeof bad_net[0]; i++)
    {
        f = local_facts ();
        f.net_wm_pid = bad_net[i];
        CHECK(qwm_hung_is_local_process (&f) == 0);
    }

    f = local_facts ();
    f.host_matches = 0;
    CHECK(qwm_hung_is_local_process (&f) == 0);

    f = local_facts ();
    f.xres_pid = f.self_pid;
    f.net_wm_pid = (unsigned long) f.self_pid;
    CHECK(qwm_hung_is_local_process (&f) == 0);

    f = local_facts ();
    f.xres_pid = 300;
    f.net_wm_pid = 300;
    CHECK(qwm_hung_is_local_process (&f) == 0);

    f = local_facts ();
    f.xres_pid = f.server_pid;
    f.net_wm_pid = (unsigned long) f.server_pid;
    CHECK(qwm_hung_is_local_process (&f) == 0);

    f = local_facts ();
    f.server_pid = 0;
    CHECK(qwm_hung_is_local_process (&f) == 0);

    f = local_facts ();
    f.server_pid = 1;
    CHECK(qwm_hung_is_local_process (&f) == 0);

    f = local_facts ();
    f.ancestors_complete = 0;
    CHECK(qwm_hung_is_local_process (&f) == 0);

    /* The server knows another PID than the client names. */
    f = local_facts ();
    f.xres_pid = 1235;
    CHECK(qwm_hung_is_local_process (&f) == 0);

    f = local_facts ();
    f.has_proc_info = 0;
    CHECK(qwm_hung_is_local_process (&f) == 0);

    f = local_facts ();
    f.proc_uid = 0;
    CHECK(qwm_hung_is_local_process (&f) == 0);

    f = local_facts ();
    f.proc_ruid = 0;
    CHECK(qwm_hung_is_local_process (&f) == 0);

    f = local_facts ();
    f.start_at_manage = 0;
    CHECK(qwm_hung_is_local_process (&f) == 0);

    f = local_facts ();
    f.start_now = f.start_at_manage + 1;
    CHECK(qwm_hung_is_local_process (&f) == 0);

    f = local_facts ();
    f.start_now = 0;
    CHECK(qwm_hung_is_local_process (&f) == 0);
}

#define HOST(s) (s), (sizeof (s) - 1)

static void
test_host (void)
{
    char long_name[257];

    CHECK(qwm_host_matches (HOST("tifa.local"), "tifa.local") == 1);
    CHECK(qwm_host_matches (HOST("TIFA"), "tifa.local") == 1);
    CHECK(qwm_host_matches (HOST("tifa."), "tifa.local") == 1);
    CHECK(qwm_host_matches (HOST("tifa.example.com"), "tifa.local") == 1);
    CHECK(qwm_host_matches (HOST("tifa"), "tifa.example.com") == 1);
    CHECK(qwm_host_matches (HOST("tifa.local"), "TIFA.local") == 1);

    CHECK(qwm_host_matches (HOST("other"), "tifa.local") == 0);
    CHECK(qwm_host_matches (HOST(""), "tifa.local") == 0);
    CHECK(qwm_host_matches (HOST("tifa\0x"), "tifa.local") == 0);
    CHECK(qwm_host_matches (HOST("tifa local"), "tifa.local") == 0);
    CHECK(qwm_host_matches (HOST("tif\xc3\xa1"), "tifa.local") == 0);
    CHECK(qwm_host_matches (HOST("other.local"), "tifa.local") == 0);
    CHECK(qwm_host_matches (HOST("tifa.example.com"), "tifa.other.org") == 0);
    CHECK(qwm_host_matches (HOST("tifax"), "tifa.local") == 0);
    CHECK(qwm_host_matches (HOST(".local"), "tifa.local") == 0);
    CHECK(qwm_host_matches (NULL, 0, "tifa.local") == 0);

    memset (long_name, 'a', sizeof long_name);
    CHECK(qwm_host_matches (long_name, 256, "tifa.local") == 0);
    CHECK(qwm_host_matches (long_name, 255, "tifa.local") == 0);
    memcpy (long_name, "tifa.", 5);
    CHECK(qwm_host_matches (long_name, 255, "tifa.local") == 1);
}

static void
test_same_process (void)
{
    CHECK(qwm_hung_same_process (1700000000000000ULL, 1700000000000000ULL) == 1);
    CHECK(qwm_hung_same_process (1700000000000000ULL, 1700000000000001ULL) == 0);
    CHECK(qwm_hung_same_process (1700000000000000ULL, 0) == 0);
    CHECK(qwm_hung_same_process (0, 1700000000000000ULL) == 0);
    CHECK(qwm_hung_same_process (0, 0) == 0);
}

int
main (void)
{
    test_local ();
    test_rules ();
    test_host ();
    test_same_process ();

    if (failures)
    {
        fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    return 0;
}
