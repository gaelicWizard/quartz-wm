/* hung.h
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

/* The decision whether quartz-wm can signal the process of a hung client. It needs no X connection, so a
 * standalone test can run it.
 */

#ifndef QWM_HUNG_H
#define QWM_HUNG_H

#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

/* Facts that quartz-wm collects about the client that owns a window. A PID of 1 or less is unknown. */
struct qwm_hung_facts {
    pid_t xres_pid;             /* the server's LOCAL_PEERPID for the connection, from XRes */
    int has_net_wm_pid;
    unsigned long net_wm_pid;   /* _NET_WM_PID, a CARD32 that the client controls */
    int host_matches;           /* qwm_host_matches () of WM_CLIENT_MACHINE */
    pid_t self_pid;
    pid_t server_pid;           /* XRes PID of the root window owner */
    const pid_t *ancestors;     /* parent chain of quartz-wm */
    size_t n_ancestors;
    int ancestors_complete;     /* the chain reached launchd */
    int has_proc_info;          /* proc_pidinfo (PROC_PIDTBSDINFO) of xres_pid worked */
    uid_t proc_uid, proc_ruid, user_uid;
    uint64_t start_at_manage;   /* process start time in microseconds when quartz-wm managed the window, 0 if unknown */
    uint64_t start_now;         /* process start time in microseconds now, 0 if unknown */
};

/* Return 1 if a signal to xres_pid reaches the process that owns the window, and that process is a local process
 * of this user. Return 0 in all other cases.
 */
extern int qwm_hung_is_local_process (const struct qwm_hung_facts *f);

/* Return 1 if two start times of one PID, in microseconds, prove the same process. 0 is an unknown start time. */
extern int qwm_hung_same_process (uint64_t start_then, uint64_t start_now);

/* Return 1 if the WM_CLIENT_MACHINE value of LEN bytes names LOCAL_HOST. */
extern int qwm_host_matches (const char *client_machine, size_t len, const char *local_host);

#endif /* QWM_HUNG_H */
