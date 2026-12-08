/* winmenu.h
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

/* Pure-C rules mapping the window list to X11.app Window menu items (X-free for unit testing). */

#ifndef QWM_WINMENU_H
#define QWM_WINMENU_H

/* Return the menu item index for the window at POSITION, or -1 if it has no item or arguments are out of range.
 * NAMED[0..COUNT-1] is nonzero for windows with a menu item.
 */
extern int qwm_menu_item_index (const unsigned char *named, int count, int position);

/* Return the window list position for menu item ITEM, or -1 if no such item exists or arguments are out of range. */
extern int qwm_menu_item_position (const unsigned char *named, int count, int item);

/* Maximum byte length of a single Window menu item. */
#define QWM_MENU_ITEM_MAX_BYTES 256

/* XAppleWMSetWindowMenuWithShortcuts packs all items into one core request (16-bit length in 4-byte units)
 * copied onto the stack by libAppleWM; reserve 64 bytes for the request header.
 */
#define QWM_MENU_REQUEST_MAX_BYTES (65535L * 4 - 64)

/* Pack items in list order within BUDGET bytes (adding 2 bytes per item for shortcut and NUL).
 * LEN[i] is the item byte length or -1 if unnamed. Sets NAMED[i] to 1 for items that fit, 0 for unnamed
 * or overflowing items, and returns the item count.
 */
extern int qwm_menu_fit (const long *len, int count, long budget, unsigned char *named);

#endif /* QWM_WINMENU_H */
