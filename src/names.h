/* names.h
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

/* Pure-C rules for client window names and published visible names (X-free for unit testing). */

#ifndef QWM_NAMES_H
#define QWM_NAMES_H

#include <stddef.h>

/* Maximum bytes of a window name that quartz-wm reads. The title bar shows at most 512. */
#define QWM_NAME_MAX_BYTES 4096

/* Return the length of the UTF-8 text in S[0..LEN) up to the first NUL.
 * When TRUNCATED is nonzero, drop a trailing incomplete sequence. Return -1 on invalid UTF-8.
 */
extern long qwm_utf8_text_len (const char *s, size_t len, int truncated);

typedef enum {
    QWM_NAME_KEEP = 0,          /* the property already holds the value */
    QWM_NAME_SET,
    QWM_NAME_DELETE,
} qwm_name_op;

/* Return SHOWN if non-empty and different from CLIENT, else NULL.
 * CLIENT is the EWMH or ICCCM name (or NULL); SHOWN is the displayed text (or NULL).
 */
extern const char *qwm_visible_name (const char *client, const char *shown);

/* Decide whether to set, delete, or keep a visible-name property.
 * KNOWN is 0 before the first update; PUBLISHED is the last written value (or NULL); WANT is from qwm_visible_name.
 */
extern qwm_name_op qwm_visible_name_op (int known, const char *published, const char *want);

#endif /* QWM_NAMES_H */
