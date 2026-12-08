/* names.c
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

#include "names.h"

#include <string.h>

/* Return the byte length of the UTF-8 sequence starting with LEAD, or 0 if invalid. Set *LO and *HI
 * to the valid range of the second byte (excluding overlong forms, surrogates, and values above U+10FFFF).
 */
static int
utf8_sequence (unsigned char lead, unsigned char *lo, unsigned char *hi)
{
    *lo = 0x80;
    *hi = 0xbf;

    if (lead < 0x80)
        return 1;
    if (lead >= 0xc2 && lead <= 0xdf)
        return 2;
    if (lead >= 0xe0 && lead <= 0xef)
    {
        if (lead == 0xe0)
            *lo = 0xa0;
        else if (lead == 0xed)
            *hi = 0x9f;
        return 3;
    }
    if (lead >= 0xf0 && lead <= 0xf4)
    {
        if (lead == 0xf0)
            *lo = 0x90;
        else if (lead == 0xf4)
            *hi = 0x8f;
        return 4;
    }
    return 0;
}

long
qwm_utf8_text_len (const char *s, size_t len, int truncated)
{
    const unsigned char *p = (const unsigned char *) s;
    size_t n, i, j;

    if (s == NULL)
        return 0;

    /* stringWithUTF8String: also stops at the first NUL. */
    n = strnlen (s, len);

    /* Only truncation at LEN can split a sequence; a NUL inside a sequence is invalid. */
    if (n < len)
        truncated = 0;

    i = 0;
    while (i < n)
    {
        unsigned char lo, hi;
        int need = utf8_sequence (p[i], &lo, &hi);

        if (need == 0)
            return -1;

        for (j = 1; j < (size_t) need; j++)
        {
            unsigned char c;

            if (i + j >= n)
                return truncated ? (long) i : -1;

            c = p[i + j];
            if (j == 1 ? (c < lo || c > hi) : (c < 0x80 || c > 0xbf))
                return -1;
        }

        i += need;
    }

    return (long) n;
}

const char *
qwm_visible_name (const char *client, const char *shown)
{
    if (shown == NULL || shown[0] == '\0')
        return NULL;
    if (client != NULL && strcmp (client, shown) == 0)
        return NULL;
    return shown;
}

qwm_name_op
qwm_visible_name_op (int known, const char *published, const char *want)
{
    /* A previous window manager may have left a stale value behind. */
    if (!known)
        return want != NULL ? QWM_NAME_SET : QWM_NAME_DELETE;

    if (want == NULL)
        return published != NULL ? QWM_NAME_DELETE : QWM_NAME_KEEP;
    if (published != NULL && strcmp (published, want) == 0)
        return QWM_NAME_KEEP;
    return QWM_NAME_SET;
}
