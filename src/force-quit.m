/* force-quit.m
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

#import "quartz-wm.h"
#import "x-window.h"
#import "force-quit.h"
#import "client-process.h"
#include "hung.h"

#include <X11/extensions/applewm.h>

#include <dispatch/dispatch.h>
#include <errno.h>
#include <mach/mach_time.h>
#include <signal.h>
#include <stdlib.h>

#include <CoreFoundation/CoreFoundation.h>

/* A client can send _NET_CLOSE_WINDOW in a loop. Offers that no user input asked for wait this long after the last
 * offer, for all windows together.
 */
#define OFFER_COOL_DOWN 30.0

/* A process that got SIGTERM. It gets SIGKILL when the timer fires, if it still runs. */
struct pending_kill {
    pid_t pid;
    uint64_t start;                 /* qwm_process_start () of the process that got SIGTERM */
    CFRunLoopTimerRef timer;
    dispatch_source_t exit_source;  /* NULL if libdispatch gives no exit event */
    struct pending_kill *next;
};

/* The window of the offer that X11.app has not answered, or None. X11.app shows one alert at a time. */
static Window offer_window;
static BOOL offer_local;
static BOOL offer_running;          /* qwm_force_quit_offer is on the stack */
static uint64_t offer_closed_at;    /* mach_continuous_time () of the last offer end, 0 before the first */
static struct pending_kill *pending_kills;

static double
seconds_since (uint64_t then)
{
    static mach_timebase_info_data_t timebase;

    if (timebase.denom == 0)
        mach_timebase_info (&timebase);
    return (double) (mach_continuous_time () - then) * timebase.numer / timebase.denom / 1e9;
}

/* A monotonic clock keeps a change of the wall clock out of the cool-down. */
static void
offer_end (void)
{
    offer_closed_at = mach_continuous_time ();
    offer_window = None;
    offer_local = NO;
}

static void
pending_kill_free (struct pending_kill *p)
{
    struct pending_kill **pp;

    for (pp = &pending_kills; *pp != NULL; pp = &(*pp)->next)
    {
        if (*pp == p)
        {
            *pp = p->next;
            break;
        }
    }

    CFRunLoopTimerInvalidate (p->timer);
    CFRelease (p->timer);
    if (p->exit_source != NULL)
    {
        dispatch_source_cancel (p->exit_source);
        dispatch_release (p->exit_source);
    }
    free (p);
}

static void
pending_kill_fire (CFRunLoopTimerRef timer, void *info)
{
    struct pending_kill *p = info;

    (void) timer;

    /* The kernel can give the PID to a new process. Only the same start time proves the same process. */
    if (qwm_hung_same_process (p->start, qwm_process_start (p->pid)))
    {
        if (kill (p->pid, SIGKILL) == 0)
            qwm_log_warning ("force-quit SIGKILL: pid %d", (int) p->pid);
        else
            qwm_log_error ("force-quit SIGKILL: pid %d failed: %d", (int) p->pid, errno);
    }

    pending_kill_free (p);
}

/* The handler finds the entry by value, so an exit event that comes after the timer fired finds nothing. */
static void
pending_kill_exited (pid_t pid, uint64_t start)
{
    struct pending_kill *p;

    for (p = pending_kills; p != NULL; p = p->next)
    {
        if (p->pid == pid && p->start == start)
        {
            qwm_log_warning ("force-quit exit: pid %d exited before SIGKILL", (int) pid);
            pending_kill_free (p);
            return;
        }
    }
}

static void
pending_kill_add (pid_t pid, uint64_t start)
{
    CFRunLoopTimerContext context = { 0 };
    struct pending_kill *p;

    /* A start of 0 proves nothing, so the timer never sends SIGKILL. */
    if (start == 0)
        return;

    for (p = pending_kills; p != NULL; p = p->next)
    {
        if (p->pid == pid && p->start == start)
            return;
    }

    p = calloc (1, sizeof *p);
    if (p == NULL)
    {
        qwm_log_error ("force-quit SIGKILL: pid %d: no memory", (int) pid);
        return;
    }
    p->pid = pid;
    p->start = start;

    context.info = p;
    p->timer = CFRunLoopTimerCreate (NULL, CFAbsoluteTimeGetCurrent () + (CFTimeInterval) AppleWMForceQuitTermGrace,
                                     0, 0, 0,
                                     pending_kill_fire, &context);
    if (p->timer == NULL)
    {
        qwm_log_error ("force-quit SIGKILL: pid %d: no timer", (int) pid);
        free (p);
        return;
    }

    /* The handler finds the entry in the list, so the entry goes in before the source starts. */
    p->next = pending_kills;
    pending_kills = p;

    /* The exit event only cancels the SIGKILL early. The start time check in the timer carries the safety. */
    p->exit_source = dispatch_source_create (DISPATCH_SOURCE_TYPE_PROC, (uintptr_t) pid, DISPATCH_PROC_EXIT,
                                             dispatch_get_main_queue ());
    if (p->exit_source != NULL)
    {
        dispatch_source_set_event_handler (p->exit_source, ^{
            pending_kill_exited (pid, start);
        });
        dispatch_resume (p->exit_source);
    }

    /* The mode of the X socket source, so the SIGKILL comes while quartz-wm handles X events. */
    CFRunLoopAddTimer (CFRunLoopGetMain (), p->timer, kCFRunLoopDefaultMode);
}

static void
force_quit (x_window *w, BOOL offered_local)
{
    BOOL local = NO;
    Window xid = w->_id;
    pid_t pid = w->_client_pid;
    uint64_t start = w->_client_pid_start;

    /* x_input_run can remove and release the window. */
    [w retain];

    /* The facts can change while the alert shows. Only an offer to stop the process leads to a signal. */
    if (offered_local)
        local = qwm_client_is_local_process (xid, pid, start);

    /* Drain any events that arrived before the answer or during the property reads above. */
    x_input_run ();
    if (w->_removed || !w->_ping.not_responding)
    {
        [w release];
        return;
    }

    /* The drain above can take long enough for the kernel to give the PID to a new process. */
    if (local && !qwm_hung_same_process (start, qwm_process_start (pid)))
        local = NO;

    /* SIGTERM lets the process clean up. If it does not quit in AppleWMForceQuitTermGrace seconds, it gets SIGKILL. */
    if (local)
    {
        if (kill (pid, SIGTERM) == 0)
        {
            qwm_log_warning ("force-quit SIGTERM: window 0x%lx pid %d", xid, (int) pid);
            pending_kill_add (pid, start);
        }
        else
            qwm_log_error ("force-quit SIGTERM: window 0x%lx pid %d failed: %d", xid, (int) pid, errno);
    }

    /* The disconnect removes every window of the connection, also for a process that the signal did not reach. */
    XKillClient (x_dpy, xid);
    XFlush (x_dpy);
    qwm_log_warning ("force-quit disconnect: window 0x%lx", xid);

    [w release];
}

void
qwm_force_quit_offer (x_window *w, BOOL user)
{
    NSString *title;
    NSUInteger used = 0;
    BOOL local;
    char buffer[AppleWMForceQuitTitleMaxLength];

    /* The event drain below runs close requests, which call this function again. */
    if (!force_quit_hung || !force_quit_supported || offer_window != None || offer_running || w->_removed ||
        !w->_ping.not_responding)
        return;

    if (!user && offer_closed_at != 0 && seconds_since (offer_closed_at) < OFFER_COOL_DOWN)
        return;

    /* The alert can take the key focus, and the button release of a drag on this window then goes missing. */
    x_input_end_drag (w);

    /* x_input_run can remove and release the window. */
    [w retain];
    offer_running = YES;

    local = qwm_client_is_local_process (w->_id, w->_client_pid, w->_client_pid_start);

    /* Drain any events that arrived during the property reads above before the offer. */
    x_input_run ();
    offer_running = NO;
    if (w->_removed || !w->_ping.not_responding || offer_window != None)
    {
        [w release];
        return;
    }

    /* The request holds at most AppleWMForceQuitTitleMaxLength bytes. This call cuts between characters only. */
    title = w->_title != nil ? w->_title : @"";
    if (![title getBytes:buffer maxLength:sizeof buffer usedLength:&used encoding:NSUTF8StringEncoding options:0
                   range:NSMakeRange (0, [title length]) remainingRange:NULL])
        used = 0;

    XAppleWMOfferForceQuit (x_dpy, w->_id, local ? AppleWMForceQuitLocal : 0, (unsigned int) used,
                            (const unsigned char *) buffer);
    XFlush (x_dpy);

    offer_window = w->_id;
    offer_local = local;

    qwm_log_warning ("force-quit offer: window 0x%lx local %d", w->_id, (int) local);
    [w release];
}

void
qwm_force_quit_answered (Window xid, BOOL accepted)
{
    BOOL local = offer_local;
    x_window *w;

    /* An answer for a window without an open offer is late. It follows a cancel. */
    if (offer_window == None || offer_window != xid)
        return;
    offer_end ();

    /* Wait, the timeout and another open alert keep the mark until a reply comes. */
    if (!accepted)
        return;

    w = x_get_window (xid);
    if (w != nil && w->_id == xid && !w->_removed && w->_ping.not_responding)
        force_quit (w, local);
}

void
qwm_force_quit_cancel (Window xid)
{
    if (offer_window == None || offer_window != xid)
        return;

    XAppleWMCancelForceQuit (x_dpy, xid);
    XFlush (x_dpy);
    offer_end ();
}

void
qwm_force_quit_cancel_all (void)
{
    if (offer_window == None)
        return;

    XAppleWMCancelForceQuit (x_dpy, None);
    XFlush (x_dpy);
    offer_end ();
}
