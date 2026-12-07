/* force-quit.h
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

/* The offer to force a hung client to quit. X11.app shows the alert, so it never blocks the X event loop. */

#ifndef QWM_FORCE_QUIT_H
#define QWM_FORCE_QUIT_H

#import <Foundation/Foundation.h>

#define  Cursor X_Cursor
#include <X11/Xlib.h>
#undef   Cursor

@class x_window;

/* Ask X11.app to show the alert for W, which does not answer its ping. USER is YES when direct user input asked for
 * the close.
 */
extern void qwm_force_quit_offer (x_window *w, BOOL user);

/* X11.app answered the offer for the window XID. ACCEPTED is YES when the user chose Force Quit. */
extern void qwm_force_quit_answered (Window xid, BOOL accepted);

/* Ask X11.app to close the alert of the window XID, if it shows one. */
extern void qwm_force_quit_cancel (Window xid);

/* Ask X11.app to close any alert of quartz-wm. */
extern void qwm_force_quit_cancel_all (void);

#endif /* QWM_FORCE_QUIT_H */
