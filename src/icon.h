/* icon.h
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

/* Icon data checks with no Xlib or CoreGraphics dependency, so that a
 * standalone test can run them. All input comes from clients.
 */

#ifndef QWM_ICON_H
#define QWM_ICON_H

#include <stddef.h>
#include <stdint.h>

/* Find the best image in a format-32 _NET_WM_ICON item array. Choose the
 * smallest image whose larger side is at least TARGET, or else the largest
 * image. Return 1 and set *OFFSET (index of the first pixel), *WIDTH, and
 * *HEIGHT, or return 0 when no image is valid.
 */
extern int qwm_net_wm_icon_select (const unsigned long *items, unsigned long nitems,
                                   unsigned int target, unsigned long *offset,
                                   unsigned int *width, unsigned int *height);

#endif /* QWM_ICON_H */
