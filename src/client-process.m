/* client-process.m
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

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#import "client-process.h"
#import "quartz-wm.h"
#import "utils.h"
#import "x-screen.h"
#include "hung.h"

#include <libproc.h>
#include <sys/param.h>
#include <unistd.h>

#include <X11/extensions/XRes.h>

/* At most this many parents of quartz-wm. The chain ends at launchd after a few steps. */
#define MAX_ANCESTORS 64

pid_t
qwm_client_pid (Window xid)
{
    XResClientIdSpec spec;
    XResClientIdValue *values = NULL;
    long n_values = 0;
    pid_t pid = -1;
    long i;

    if (!xres_client_ids)
        return -1;

    spec.client = xid;
    spec.mask = XRES_CLIENT_ID_PID_MASK;
    if (XResQueryClientIds (x_dpy, 1, &spec, &n_values, &values) != Success)
        return -1;

    for (i = 0; i < n_values; i++)
    {
        if (XResGetClientIdType (&values[i]) == XRES_CLIENT_ID_PID)
        {
            pid = XResGetClientPid (&values[i]);
            break;
        }
    }

    XResClientIdsDestroy (n_values, values);
    return pid;
}

/* Return the resource base of the client that owns XID, or 0. */
static XID
client_base (XID xid)
{
    XResClientIdSpec spec;
    XResClientIdValue *values = NULL;
    long n_values = 0;
    XID base = 0;

    /* X-Resource interprets client 0 as "all clients". */
    if (xid == 0)
        return 0;

    spec.client = xid;
    spec.mask = XRES_CLIENT_ID_XID_MASK;
    if (XResQueryClientIds (x_dpy, 1, &spec, &n_values, &values) != Success)
        return 0;

    /* The server returns no values if the owning client does not exist. */
    if (n_values == 1 && XResGetClientIdType (&values[0]) == XRES_CLIENT_ID_XID)
        base = values[0].spec.client;

    XResClientIdsDestroy (n_values, values);
    return base;
}

BOOL
qwm_same_client (XID a, XID b)
{
    XID base;

    if (!xres_client_ids)
        return NO;

    /* Query each XID separately since X-Resource deduplicates results per client. */
    base = client_base (a);
    return base != 0 && base == client_base (b);
}

static BOOL
process_info (pid_t pid, struct proc_bsdinfo *bi)
{
    if (pid <= 1)
        return NO;
    return proc_pidinfo (pid, PROC_PIDTBSDINFO, 0, bi, sizeof *bi) == (int) sizeof *bi;
}

uint64_t
qwm_process_start (pid_t pid)
{
    struct proc_bsdinfo bi;

    if (!process_info (pid, &bi))
        return 0;
    return bi.pbi_start_tvsec * 1000000ULL + bi.pbi_start_tvusec;
}

/* The root window belongs to the server itself, so XRes gives the PID of the X server. */
static pid_t
server_pid (void)
{
    static pid_t pid;
    x_screen *s;

    if (pid > 1 || screen_list == NULL)
        return pid;

    s = screen_list->data;
    pid = qwm_client_pid (s->_root);
    return pid;
}

/* Return the number of parents of quartz-wm in OUT. *COMPLETE is 1 only if the chain reached launchd. */
static size_t
get_ancestors (pid_t *out, size_t max, int *complete)
{
    struct proc_bsdinfo bi;
    pid_t pid = getppid ();
    size_t n = 0;

    *complete = 0;
    while (pid > 1)
    {
        if (n == max)
            return n;
        out[n++] = pid;
        if (!process_info (pid, &bi))
            return n;
        pid = (pid_t) bi.pbi_ppid;
    }

    *complete = 1;
    return n;
}

BOOL
qwm_client_is_local_process (Window xid, pid_t pid, uint64_t start_at_manage)
{
    struct qwm_hung_facts f;
    struct proc_bsdinfo bi;
    pid_t ancestors[MAX_ANCESTORS];
    char client_machine[260];
    char host[MAXHOSTNAMELEN + 1];
    long net_wm_pid;
    int len;

    if (pid <= 1 || start_at_manage == 0)
        return NO;

    memset (&f, 0, sizeof f);
    f.xres_pid = pid;
    f.start_at_manage = start_at_manage;

    if (x_get_property_head (xid, atoms.net_wm_pid, &net_wm_pid, 1, 1) == 1)
    {
        f.has_net_wm_pid = 1;
        f.net_wm_pid = (unsigned long) net_wm_pid;
    }

    len = x_get_text_property_head (xid, atoms.wm_client_machine, client_machine, sizeof client_machine);
    if (len > 0 && gethostname (host, sizeof host) == 0)
    {
        host[MAXHOSTNAMELEN] = '\0';
        f.host_matches = qwm_host_matches (client_machine, (size_t) len, host);
    }

    f.self_pid = getpid ();
    f.server_pid = server_pid ();
    f.n_ancestors = get_ancestors (ancestors, MAX_ANCESTORS, &f.ancestors_complete);
    f.ancestors = ancestors;

    if (process_info (pid, &bi))
    {
        f.has_proc_info = 1;
        f.proc_uid = bi.pbi_uid;
        f.proc_ruid = bi.pbi_ruid;
        f.start_now = bi.pbi_start_tvsec * 1000000ULL + bi.pbi_start_tvusec;
    }
    f.user_uid = getuid ();

    return qwm_hung_is_local_process (&f) ? YES : NO;
}
