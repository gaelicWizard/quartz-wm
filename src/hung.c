/* hung.c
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

#include "hung.h"

#include <stdint.h>
#include <string.h>

int
qwm_hung_is_local_process (const struct qwm_hung_facts *f)
{
    size_t i;

    /* The server, not the client, knows the PID of the connection. kill () gives 0 and -1 a special meaning. */
    if (f->xres_pid <= 1)
        return 0;

    /* The client must name the same process. For an ssh -X client the server PID is the local ssh. */
    if (!f->has_net_wm_pid || f->net_wm_pid > INT32_MAX || (pid_t) f->net_wm_pid != f->xres_pid)
        return 0;

    if (!f->host_matches)
        return 0;

    /* A cut parent chain can hide an ancestor. */
    if (f->xres_pid == f->self_pid || f->server_pid <= 1 || f->xres_pid == f->server_pid || !f->ancestors_complete)
        return 0;
    for (i = 0; i < f->n_ancestors; i++)
    {
        if (f->ancestors[i] == f->xres_pid)
            return 0;
    }

    if (!f->has_proc_info || f->proc_uid != f->user_uid || f->proc_ruid != f->user_uid)
        return 0;

    if (!qwm_hung_same_process (f->start_at_manage, f->start_now))
        return 0;

    return 1;
}

int
qwm_hung_same_process (uint64_t start_then, uint64_t start_now)
{
    /* A changed start time means that the PID now names another process. 0 is unknown and proves nothing. */
    return start_then != 0 && start_now == start_then;
}

/* Copies a host name in lower case, without a trailing "." or ".local". Returns 0 for a name that is not a plain
 * DNS name.
 */
static int
normalize_host (const char *name, size_t len, char *out, size_t out_size)
{
    size_t i;

    if (len == 0 || len >= out_size)
        return 0;

    for (i = 0; i < len; i++)
    {
        char c = name[i];

        if (c >= 'A' && c <= 'Z')
            c = (char) (c - 'A' + 'a');
        else if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '-'))
            return 0;
        out[i] = c;
    }
    out[len] = '\0';

    if (out[len - 1] == '.')
        out[--len] = '\0';
    if (len > 6 && strcmp (out + len - 6, ".local") == 0)
        out[len - 6] = '\0';

    return out[0] != '\0';
}

/* A host name without a domain equals the first label of a full name. */
static int
same_host (const char *a, const char *b)
{
    size_t n;

    if (strcmp (a, b) == 0)
        return 1;
    if (strchr (a, '.') != NULL)
        return 0;
    n = strlen (a);
    return strncmp (a, b, n) == 0 && b[n] == '.';
}

int
qwm_host_matches (const char *client_machine, size_t len, const char *local_host)
{
    char client[256], local[256];

    /* The match is lenient, because the server PID test carries the safety. */
    if (client_machine == NULL || local_host == NULL)
        return 0;
    if (!normalize_host (client_machine, len, client, sizeof client))
        return 0;
    if (!normalize_host (local_host, strlen (local_host), local, sizeof local))
        return 0;

    return same_host (client, local) || same_host (local, client);
}
