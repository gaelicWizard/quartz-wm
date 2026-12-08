/* names-test.c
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

#include "names.h"

static int failures;

#define CHECK(cond) do {                                                \
        if (!(cond)) {                                                  \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            failures++;                                                 \
        }                                                               \
    } while (0)

/* Length of a string literal excluding its trailing NUL. */
#define LEN(s, t) qwm_utf8_text_len ((s), sizeof (s) - 1, (t))

static void
test_utf8 (void)
{
    CHECK (LEN ("xterm", 0) == 5);
    CHECK (LEN ("Gr\xc3\xbc\xc3\x9f" "e", 0) == 7);
    CHECK (LEN ("ab\0cd", 0) == 2);
    CHECK (LEN ("", 0) == 0);
    CHECK (qwm_utf8_text_len (NULL, 0, 0) == 0);

    /* Invalid bytes: a lone 0xff, Latin-1, an overlong form, a surrogate, above U+10FFFF, a lone continuation. */
    CHECK (LEN ("\xff", 0) == -1);
    CHECK (LEN ("Gr\xfc\xdf" "e", 0) == -1);
    CHECK (LEN ("\xc0\xaf", 0) == -1);
    CHECK (LEN ("\xed\xa0\x80", 0) == -1);
    CHECK (LEN ("\xf4\x90\x80\x80", 0) == -1);
    CHECK (LEN ("a\x80", 0) == -1);

    /* Trailing incomplete sequence is dropped only when truncated. */
    CHECK (LEN ("Gr\xc3", 1) == 2);
    CHECK (LEN ("Gr\xc3", 0) == -1);
    CHECK (LEN ("\xf0", 1) == 0);
    CHECK (LEN ("\xf0\x9f", 1) == 0);
    CHECK (LEN ("\xf0\x9f\x98", 1) == 0);
    CHECK (LEN ("\xf0\x9f\x98\x80", 1) == 4);
    CHECK (LEN ("a\xf0\x9f\x98", 1) == 1);

    /* An invalid byte remains invalid even when truncated. */
    CHECK (LEN ("\xe0\x80", 1) == -1);

    /* A NUL terminates the string before the cut, so an incomplete sequence before it is invalid. */
    CHECK (LEN ("a\xc3\0b", 1) == -1);
}

static void
test_visible_name (void)
{
    const char *shown;

    CHECK (qwm_visible_name (NULL, NULL) == NULL);
    CHECK (qwm_visible_name ("xterm", "xterm") == NULL);
    shown = "(Not Responding) xterm";
    CHECK (qwm_visible_name ("xterm", shown) == shown);
    CHECK (qwm_visible_name (NULL, "") == NULL);
    CHECK (qwm_visible_name ("", "") == NULL);
    shown = "(Needs Attention)";
    CHECK (qwm_visible_name (NULL, shown) == shown);
    shown = "(Needs Attention) Gr\xc3\xbc\xc3\x9f" "e";
    CHECK (qwm_visible_name ("Gr\xc3\xbc\xc3\x9f" "e", shown) == shown);
}

static void
test_visible_name_op (void)
{
    /* The initial decision always writes or deletes to clear any stale property. */
    CHECK (qwm_visible_name_op (0, NULL, NULL) == QWM_NAME_DELETE);
    CHECK (qwm_visible_name_op (0, "a", NULL) == QWM_NAME_DELETE);
    CHECK (qwm_visible_name_op (0, NULL, "a") == QWM_NAME_SET);
    CHECK (qwm_visible_name_op (0, "a", "a") == QWM_NAME_SET);

    CHECK (qwm_visible_name_op (1, NULL, NULL) == QWM_NAME_KEEP);
    CHECK (qwm_visible_name_op (1, "a", NULL) == QWM_NAME_DELETE);
    CHECK (qwm_visible_name_op (1, NULL, "a") == QWM_NAME_SET);
    CHECK (qwm_visible_name_op (1, "a", "a") == QWM_NAME_KEEP);
    CHECK (qwm_visible_name_op (1, "a", "b") == QWM_NAME_SET);
}

int
main (void)
{
    test_utf8 ();
    test_visible_name ();
    test_visible_name_op ();

    if (failures)
    {
        fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    return 0;
}
