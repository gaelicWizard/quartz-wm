/* client-process.h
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

/* The local process behind an X client, from the X server and the kernel. */

#ifndef QWM_CLIENT_PROCESS_H
#define QWM_CLIENT_PROCESS_H

#include <stdint.h>
#include <sys/types.h>

#import <Foundation/Foundation.h>

#define  Cursor X_Cursor
#include <X11/Xlib.h>
#undef   Cursor

/* Returns the PID that the X server recorded for the connection that owns XID, or -1. */
extern pid_t qwm_client_pid (Window xid);

/* Returns YES if XIDs A and B belong to the same client connection. */
extern BOOL qwm_same_client (XID a, XID b);

/* Returns the start time of PID in microseconds, or 0. */
extern uint64_t qwm_process_start (pid_t pid);

/* Returns YES if quartz-wm can signal PID to stop the client that owns XID. START_AT_MANAGE is the
 * qwm_process_start () value from the time quartz-wm managed the window.
 */
extern BOOL qwm_client_is_local_process (Window xid, pid_t pid, uint64_t start_at_manage);

#endif /* QWM_CLIENT_PROCESS_H */
