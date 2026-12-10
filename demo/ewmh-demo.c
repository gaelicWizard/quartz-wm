/* ewmh-demo.c: show the 10 new EWMH behaviors of quartz-wm, one section for each.
 *
 * Build:
 *   sh build.sh
 * which runs:
 *   cc -Wall -Wextra -O2 -I/opt/X11/include -L/opt/X11/lib -o ewmh-demo ewmh-demo.c -lX11 -lXext
 *
 * Run:
 *   ./ewmh-demo
 * It uses the display in DISPLAY. It needs only Xlib and the SYNC extension.
 *
 * Run against a test copy of XQuartz on display :7, with the quartz-wm of this worktree. APP is the test copy, for
 * example XQuartz-pr244.app, and DOMAIN its defaults domain, for example org.xquartz-pr244.X11:
 *   "$APP/Contents/MacOS/X11.bin" :7 -nolisten tcp -listen unix &
 *   DISPLAY=:7 ../build/src/quartz-wm --prefs-domain "$DOMAIN" &
 *   DISPLAY=:7 ./ewmh-demo
 * Stop the test server with pkill -9 -f "$APP/Contents/MacOS/X11.bin": it ignores SIGTERM.
 *
 * The window has a list of sections on the left. Press 1-9 or 0 (or click a name) to pick a section. Each
 * section has action buttons with the keys a, b, c, and so on, a text that tells what to look for, and the live
 * values of the properties. The demo reads the values again at each PropertyNotify. P prints the live values of the
 * section to standard output. Q quits.
 *
 *    1  The window builder: windows with a type, decorations, a parent, a state, size hints and an input model
 *       that you choose. Use it to test transience, window types and decoration types.
 *    2  _NET_WM_MOVERESIZE. The demo draws its own title strip and resize grips. A button 1 press there sends the
 *       message, as a GTK header bar does, and quartz-wm moves or resizes the window.
 *    3  _NET_FRAME_EXTENTS and _NET_REQUEST_FRAME_EXTENTS. The answer to the request before map, the live value, an
 *       undecorated mode (Motif hints) that changes the extents live, and requests for three unmapped windows.
 *    4  _NET_WM_PING. A 20 second hang. Close the window during the hang to see "(Not Responding)" and the Force
 *       Quit alert.
 *    5  _NET_WM_STATE_DEMANDS_ATTENTION and the WM_HINTS UrgencyHint, 5 seconds after the click. The title gets
 *       "(Needs Attention)", and the Dock icon bounces.
 *    6  _NET_WM_USER_TIME. New windows with a fresh, an old, a 0, and no user time. The window with the old time
 *       gets no focus and shows "(Needs Attention)".
 *    7  _NET_WM_STATE_ABOVE and _NET_WM_STATE_BELOW.
 *    8  _NET_WM_SYNC_REQUEST. A grid window with an XSync counter. It answers at once, after 100 ms, or never.
 *    9  _NET_RESTACK_WINDOW. Three windows A, B, C, restacked with a sibling or with TopIf, BottomIf, Opposite.
 *   10  _NET_WM_VISIBLE_NAME, _NET_WM_ICON_NAME and _NET_WM_VISIBLE_ICON_NAME.
 *   11  _NET_WM_STATE_FOCUSED. The title strip is blue while the state is set, gray while it is not.
 *   12  The desktops of the root window: _NET_NUMBER_OF_DESKTOPS, _NET_CURRENT_DESKTOP, _NET_SHOWING_DESKTOP.
 *   13  _NET_WM_DESKTOP, _NET_WM_STATE_STICKY and _NET_WM_ACTION_STICK.
 *   14  Maximize, fullscreen and shade requests.
 *   15  Iconify (WM_CHANGE_STATE), hidden, skip taskbar, skip pager and modal.
 *   16  ICCCM hints of a window: WM_NORMAL_HINTS, WM_HINTS, WM_PROTOCOLS, WM_STATE and WM_TRANSIENT_FOR.
 *   17  _NET_WORKAREA and the struts of dock windows.
 *   18  _NET_WM_WINDOW_OPACITY and the compositor hints.
 *   19  _NET_ACTIVE_WINDOW, _NET_CLOSE_WINDOW, _NET_MOVERESIZE_WINDOW and _NET_WM_ICON requests.
 *   20  The ICCCM manager selection WM_S<n>.
 * Each section name has a mark: "supported" when _NET_SUPPORTED on the root lists all the atoms of the section,
 * "unsupported" when it lists none, and "partial" when it lists some. A section with no atom to check shows
 * "unchecked", and the manager selection section checks the owner of WM_S<n>. Key T sends the requests of
 * sections 13 to 19 to the latest built window instead of the main window.
 *
 * The quartz-wm defaults keys that change what you see (defaults write DOMAIN KEY VALUE, then kill -HUP quartz-wm):
 *   wm_ping_timeout             seconds before "(Not Responding)" shows (default 5, 0 turns pings off)
 *   wm_force_quit_hung          false: the mark shows, but no Force Quit alert (default true)
 *   wm_urgency_critical         true: the urgency hint bounces the Dock icon until you switch to X11 (default false)
 *   wm_sync_request_timeout_ms  longest wait for a sync answer during a resize (default 200, 0 turns sync off)
 *   wm_dock_icon_name           true: the Dock labels a minimized window with its icon name (default false)
 *   wm_focus_on_new_window      false: a new window does not make X11 active (default true)
 *
 * The demo sets _NET_WM_PID, WM_CLIENT_MACHINE, WM_CLASS, WM_NAME and _NET_WM_NAME on each window, answers
 * WM_DELETE_WINDOW and _NET_WM_PING, and sets _NET_WM_USER_TIME on the window at each key and button press, with the
 * time of the event. It does not use _NET_WM_USER_TIME_WINDOW.
 */

#define N_SECTIONS 20

#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/cursorfont.h>
#include <X11/keysym.h>
#include <X11/extensions/sync.h>

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <time.h>
#include <unistd.h>

enum {
    A_UTF8_STRING,
    A_WM_PROTOCOLS,
    A_WM_DELETE_WINDOW,
    A_MOTIF_WM_HINTS,
    A_NET_SUPPORTED,
    A_NET_SUPPORTING_WM_CHECK,
    A_NET_WM_NAME,
    A_NET_WM_ICON_NAME,
    A_NET_WM_VISIBLE_NAME,
    A_NET_WM_VISIBLE_ICON_NAME,
    A_NET_WM_PID,
    A_NET_WM_PING,
    A_NET_WM_USER_TIME,
    A_NET_WM_USER_TIME_WINDOW,
    A_NET_WM_MOVERESIZE,
    A_NET_FRAME_EXTENTS,
    A_NET_REQUEST_FRAME_EXTENTS,
    A_NET_WM_STATE,
    A_NET_WM_STATE_ABOVE,
    A_NET_WM_STATE_BELOW,
    A_NET_WM_STATE_DEMANDS_ATTENTION,
    A_NET_WM_STATE_FOCUSED,
    A_NET_WM_ALLOWED_ACTIONS,
    A_NET_WM_ACTION_ABOVE,
    A_NET_WM_ACTION_BELOW,
    A_NET_WM_SYNC_REQUEST,
    A_NET_WM_SYNC_REQUEST_COUNTER,
    A_NET_RESTACK_WINDOW,
    A_NET_CLIENT_LIST_STACKING,
    A_NET_WM_WINDOW_TYPE,
    A_NET_WM_WINDOW_TYPE_NORMAL,
    A_NET_WM_WINDOW_TYPE_UTILITY,
    A_WM_TAKE_FOCUS,
    A_WM_CHANGE_STATE,
    A_WM_STATE,
    A_NET_NUMBER_OF_DESKTOPS,
    A_NET_CURRENT_DESKTOP,
    A_NET_DESKTOP_NAMES,
    A_NET_DESKTOP_GEOMETRY,
    A_NET_DESKTOP_VIEWPORT,
    A_NET_SHOWING_DESKTOP,
    A_NET_WORKAREA,
    A_NET_CLIENT_LIST,
    A_NET_ACTIVE_WINDOW,
    A_NET_CLOSE_WINDOW,
    A_NET_MOVERESIZE_WINDOW,
    A_NET_WM_DESKTOP,
    A_NET_WM_ICON,
    A_NET_WM_FULLSCREEN_MONITORS,
    A_NET_WM_STRUT,
    A_NET_WM_STRUT_PARTIAL,
    A_NET_WM_WINDOW_OPACITY,
    A_NET_WM_BYPASS_COMPOSITOR,
    A_NET_WM_OPAQUE_REGION,
    A_NET_WM_STATE_STICKY,
    A_NET_WM_STATE_MODAL,
    A_NET_WM_STATE_MAXIMIZED_VERT,
    A_NET_WM_STATE_MAXIMIZED_HORZ,
    A_NET_WM_STATE_FULLSCREEN,
    A_NET_WM_STATE_SHADED,
    A_NET_WM_STATE_HIDDEN,
    A_NET_WM_STATE_SKIP_TASKBAR,
    A_NET_WM_STATE_SKIP_PAGER,
    A_NET_WM_ACTION_MOVE,
    A_NET_WM_ACTION_RESIZE,
    A_NET_WM_ACTION_MINIMIZE,
    A_NET_WM_ACTION_SHADE,
    A_NET_WM_ACTION_STICK,
    A_NET_WM_ACTION_MAXIMIZE_HORZ,
    A_NET_WM_ACTION_MAXIMIZE_VERT,
    A_NET_WM_ACTION_FULLSCREEN,
    A_NET_WM_ACTION_CHANGE_DESKTOP,
    A_NET_WM_ACTION_CLOSE,
    A_NET_WM_WINDOW_TYPE_DIALOG,
    A_NET_WM_WINDOW_TYPE_TOOLBAR,
    A_NET_WM_WINDOW_TYPE_MENU,
    A_NET_WM_WINDOW_TYPE_SPLASH,
    A_NET_WM_WINDOW_TYPE_DOCK,
    A_NET_WM_WINDOW_TYPE_DESKTOP,
    A_NET_WM_WINDOW_TYPE_DROPDOWN_MENU,
    A_NET_WM_WINDOW_TYPE_POPUP_MENU,
    A_NET_WM_WINDOW_TYPE_TOOLTIP,
    A_NET_WM_WINDOW_TYPE_NOTIFICATION,
    A_NET_WM_WINDOW_TYPE_COMBO,
    A_NET_WM_WINDOW_TYPE_DND,
    A_COUNT
};

static const char *atom_names[A_COUNT] = {
    [A_UTF8_STRING] = "UTF8_STRING",
    [A_WM_PROTOCOLS] = "WM_PROTOCOLS",
    [A_WM_DELETE_WINDOW] = "WM_DELETE_WINDOW",
    [A_MOTIF_WM_HINTS] = "_MOTIF_WM_HINTS",
    [A_NET_SUPPORTED] = "_NET_SUPPORTED",
    [A_NET_SUPPORTING_WM_CHECK] = "_NET_SUPPORTING_WM_CHECK",
    [A_NET_WM_NAME] = "_NET_WM_NAME",
    [A_NET_WM_ICON_NAME] = "_NET_WM_ICON_NAME",
    [A_NET_WM_VISIBLE_NAME] = "_NET_WM_VISIBLE_NAME",
    [A_NET_WM_VISIBLE_ICON_NAME] = "_NET_WM_VISIBLE_ICON_NAME",
    [A_NET_WM_PID] = "_NET_WM_PID",
    [A_NET_WM_PING] = "_NET_WM_PING",
    [A_NET_WM_USER_TIME] = "_NET_WM_USER_TIME",
    [A_NET_WM_USER_TIME_WINDOW] = "_NET_WM_USER_TIME_WINDOW",
    [A_NET_WM_MOVERESIZE] = "_NET_WM_MOVERESIZE",
    [A_NET_FRAME_EXTENTS] = "_NET_FRAME_EXTENTS",
    [A_NET_REQUEST_FRAME_EXTENTS] = "_NET_REQUEST_FRAME_EXTENTS",
    [A_NET_WM_STATE] = "_NET_WM_STATE",
    [A_NET_WM_STATE_ABOVE] = "_NET_WM_STATE_ABOVE",
    [A_NET_WM_STATE_BELOW] = "_NET_WM_STATE_BELOW",
    [A_NET_WM_STATE_DEMANDS_ATTENTION] = "_NET_WM_STATE_DEMANDS_ATTENTION",
    [A_NET_WM_STATE_FOCUSED] = "_NET_WM_STATE_FOCUSED",
    [A_NET_WM_ALLOWED_ACTIONS] = "_NET_WM_ALLOWED_ACTIONS",
    [A_NET_WM_ACTION_ABOVE] = "_NET_WM_ACTION_ABOVE",
    [A_NET_WM_ACTION_BELOW] = "_NET_WM_ACTION_BELOW",
    [A_NET_WM_SYNC_REQUEST] = "_NET_WM_SYNC_REQUEST",
    [A_NET_WM_SYNC_REQUEST_COUNTER] = "_NET_WM_SYNC_REQUEST_COUNTER",
    [A_NET_RESTACK_WINDOW] = "_NET_RESTACK_WINDOW",
    [A_NET_CLIENT_LIST_STACKING] = "_NET_CLIENT_LIST_STACKING",
    [A_NET_WM_WINDOW_TYPE] = "_NET_WM_WINDOW_TYPE",
    [A_NET_WM_WINDOW_TYPE_NORMAL] = "_NET_WM_WINDOW_TYPE_NORMAL",
    [A_NET_WM_WINDOW_TYPE_UTILITY] = "_NET_WM_WINDOW_TYPE_UTILITY",
    [A_WM_TAKE_FOCUS] = "WM_TAKE_FOCUS",
    [A_WM_CHANGE_STATE] = "WM_CHANGE_STATE",
    [A_WM_STATE] = "WM_STATE",
    [A_NET_NUMBER_OF_DESKTOPS] = "_NET_NUMBER_OF_DESKTOPS",
    [A_NET_CURRENT_DESKTOP] = "_NET_CURRENT_DESKTOP",
    [A_NET_DESKTOP_NAMES] = "_NET_DESKTOP_NAMES",
    [A_NET_DESKTOP_GEOMETRY] = "_NET_DESKTOP_GEOMETRY",
    [A_NET_DESKTOP_VIEWPORT] = "_NET_DESKTOP_VIEWPORT",
    [A_NET_SHOWING_DESKTOP] = "_NET_SHOWING_DESKTOP",
    [A_NET_WORKAREA] = "_NET_WORKAREA",
    [A_NET_CLIENT_LIST] = "_NET_CLIENT_LIST",
    [A_NET_ACTIVE_WINDOW] = "_NET_ACTIVE_WINDOW",
    [A_NET_CLOSE_WINDOW] = "_NET_CLOSE_WINDOW",
    [A_NET_MOVERESIZE_WINDOW] = "_NET_MOVERESIZE_WINDOW",
    [A_NET_WM_DESKTOP] = "_NET_WM_DESKTOP",
    [A_NET_WM_ICON] = "_NET_WM_ICON",
    [A_NET_WM_FULLSCREEN_MONITORS] = "_NET_WM_FULLSCREEN_MONITORS",
    [A_NET_WM_STRUT] = "_NET_WM_STRUT",
    [A_NET_WM_STRUT_PARTIAL] = "_NET_WM_STRUT_PARTIAL",
    [A_NET_WM_WINDOW_OPACITY] = "_NET_WM_WINDOW_OPACITY",
    [A_NET_WM_BYPASS_COMPOSITOR] = "_NET_WM_BYPASS_COMPOSITOR",
    [A_NET_WM_OPAQUE_REGION] = "_NET_WM_OPAQUE_REGION",
    [A_NET_WM_STATE_STICKY] = "_NET_WM_STATE_STICKY",
    [A_NET_WM_STATE_MODAL] = "_NET_WM_STATE_MODAL",
    [A_NET_WM_STATE_MAXIMIZED_VERT] = "_NET_WM_STATE_MAXIMIZED_VERT",
    [A_NET_WM_STATE_MAXIMIZED_HORZ] = "_NET_WM_STATE_MAXIMIZED_HORZ",
    [A_NET_WM_STATE_FULLSCREEN] = "_NET_WM_STATE_FULLSCREEN",
    [A_NET_WM_STATE_SHADED] = "_NET_WM_STATE_SHADED",
    [A_NET_WM_STATE_HIDDEN] = "_NET_WM_STATE_HIDDEN",
    [A_NET_WM_STATE_SKIP_TASKBAR] = "_NET_WM_STATE_SKIP_TASKBAR",
    [A_NET_WM_STATE_SKIP_PAGER] = "_NET_WM_STATE_SKIP_PAGER",
    [A_NET_WM_ACTION_MOVE] = "_NET_WM_ACTION_MOVE",
    [A_NET_WM_ACTION_RESIZE] = "_NET_WM_ACTION_RESIZE",
    [A_NET_WM_ACTION_MINIMIZE] = "_NET_WM_ACTION_MINIMIZE",
    [A_NET_WM_ACTION_SHADE] = "_NET_WM_ACTION_SHADE",
    [A_NET_WM_ACTION_STICK] = "_NET_WM_ACTION_STICK",
    [A_NET_WM_ACTION_MAXIMIZE_HORZ] = "_NET_WM_ACTION_MAXIMIZE_HORZ",
    [A_NET_WM_ACTION_MAXIMIZE_VERT] = "_NET_WM_ACTION_MAXIMIZE_VERT",
    [A_NET_WM_ACTION_FULLSCREEN] = "_NET_WM_ACTION_FULLSCREEN",
    [A_NET_WM_ACTION_CHANGE_DESKTOP] = "_NET_WM_ACTION_CHANGE_DESKTOP",
    [A_NET_WM_ACTION_CLOSE] = "_NET_WM_ACTION_CLOSE",
    [A_NET_WM_WINDOW_TYPE_DIALOG] = "_NET_WM_WINDOW_TYPE_DIALOG",
    [A_NET_WM_WINDOW_TYPE_TOOLBAR] = "_NET_WM_WINDOW_TYPE_TOOLBAR",
    [A_NET_WM_WINDOW_TYPE_MENU] = "_NET_WM_WINDOW_TYPE_MENU",
    [A_NET_WM_WINDOW_TYPE_SPLASH] = "_NET_WM_WINDOW_TYPE_SPLASH",
    [A_NET_WM_WINDOW_TYPE_DOCK] = "_NET_WM_WINDOW_TYPE_DOCK",
    [A_NET_WM_WINDOW_TYPE_DESKTOP] = "_NET_WM_WINDOW_TYPE_DESKTOP",
    [A_NET_WM_WINDOW_TYPE_DROPDOWN_MENU] = "_NET_WM_WINDOW_TYPE_DROPDOWN_MENU",
    [A_NET_WM_WINDOW_TYPE_POPUP_MENU] = "_NET_WM_WINDOW_TYPE_POPUP_MENU",
    [A_NET_WM_WINDOW_TYPE_TOOLTIP] = "_NET_WM_WINDOW_TYPE_TOOLTIP",
    [A_NET_WM_WINDOW_TYPE_NOTIFICATION] = "_NET_WM_WINDOW_TYPE_NOTIFICATION",
    [A_NET_WM_WINDOW_TYPE_COMBO] = "_NET_WM_WINDOW_TYPE_COMBO",
    [A_NET_WM_WINDOW_TYPE_DND] = "_NET_WM_WINDOW_TYPE_DND",
};

static Atom atoms[A_COUNT];
#define ATOM(name) atoms[A_##name]

/* EWMH _NET_WM_MOVERESIZE directions */
enum {
    MR_TOPLEFT, MR_TOP, MR_TOPRIGHT, MR_RIGHT, MR_BOTTOMRIGHT, MR_BOTTOM, MR_BOTTOMLEFT, MR_LEFT, MR_MOVE
};
static const char *mr_names[] = {
    "SIZE_TOPLEFT", "SIZE_TOP", "SIZE_TOPRIGHT", "SIZE_RIGHT", "SIZE_BOTTOMRIGHT", "SIZE_BOTTOM",
    "SIZE_BOTTOMLEFT", "SIZE_LEFT", "MOVE"
};

/* The layout of the main window, in pixels */
#define EDGE        6       /* the edge resize grips */
#define CORNER      18      /* the corner resize grips */
#define STRIP_H     34      /* the client title strip, from the top of the window */
#define LIST_X      18
#define PANE_X      390
#define TOP         (STRIP_H + 14)
#define STATUS_H    24
#define LIST_ROW    19
#define MAIN_W      1130
#define MAIN_H      800

static Display *dpy;
static int screen;
static Window root, mainw;
static Pixmap back;
static int back_w, back_h;
static GC gc;
static XFontStruct *font, *bold;
static int line_h;
static int running = 1, dirty = 1;
static int win_w = MAIN_W, win_h = MAIN_H;
static int current;
static char status[300];

static unsigned long px_white, px_black, px_gray, px_light, px_dark, px_blue, px_select, px_red, px_green, px_orange;
static unsigned long px_dim;
static unsigned long px_helper[3];

/* State that the actions change */
static int undecorated, icon_name_on = 1, title_serial;
static int have_xfocus;
static int hang_drain;
static unsigned long pings_answered, closes_ignored;
static Time last_ping;
static Time last_user_time;
static char last_moveresize[160] = "none yet";
static char startup_extents[160] = "not asked";
static char title[100] = "EWMH demo";

/* The resize grips and the move strip, as InputOnly children of the main window */
struct grip {
    Window w;
    int dir;
};
static struct grip grips[9];

/* The unmapped windows of the frame extents request in section 3 */
struct probe {
    Window w;
    const char *name;
    char answer[100];
    double sent;
};
static struct probe probes[3] = { { 0, "normal", "", 0 }, { 0, "utility", "", 0 }, { 0, "undecorated", "", 0 } };

/* The other windows that the demo opens */
enum { H_USERTIME, H_PLAIN, H_RESTACK, H_SYNC, H_BUILT };
struct helper {
    Window w;
    int kind;
    char name[24];
    char text[5][120];
    int has_focus;
};
#define MAX_HELPERS 40
static struct helper helpers[MAX_HELPERS];
static int n_usertime;

/* The sync window of section 8 */
enum { SYNC_NORMAL, SYNC_SLOW, SYNC_NEVER };
static const char *sync_mode_names[] = { "normal", "slow (100 ms)", "never answer" };
static int have_sync;
static XSyncCounter sync_counter;
static int sync_mode, sync_protocol = 1, sync_waiting, sync_configured, sync_draw_pending;
static unsigned long sync_requests, sync_answers;
static unsigned long sync_lo;
static long sync_hi;
static int sync_w = 420, sync_h = 320;

/* Timers for the delayed actions */
enum { T_ATTENTION, T_URGENCY, T_NEW_WINDOW, T_PROBES, T_SYNC_DRAW, T_SYNC_FALLBACK };
struct timer {
    int used;
    double when;
    int kind;
    long arg;
    unsigned long data;
};
#define MAX_TIMERS 32
static struct timer timers[MAX_TIMERS];

/* The live values of the current section */
#define MAX_LIVE 30
static char live[MAX_LIVE][200];
static int n_live;

/* The atoms that _NET_SUPPORTED lists */
static Atom supported[1024];
static int n_supported;

static void draw_main (void);
static void handle_event (XEvent *e);

static double
now (void)
{
    struct timespec ts;

    clock_gettime (CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

static void
set_status (const char *fmt, ...)
{
    va_list ap;

    va_start (ap, fmt);
    vsnprintf (status, sizeof status, fmt, ap);
    va_end (ap);
    printf ("ewmh-demo: %s\n", status);
    dirty = 1;
}

static void
live_add (const char *fmt, ...)
{
    va_list ap;

    if (n_live >= MAX_LIVE)
        return;
    va_start (ap, fmt);
    vsnprintf (live[n_live++], sizeof live[0], fmt, ap);
    va_end (ap);
}

static void
add_timer (double delay, int kind, long arg, unsigned long data)
{
    int i;

    for (i = 0; i < MAX_TIMERS; i++) {
        if (!timers[i].used) {
            timers[i].used = 1;
            timers[i].when = now () + delay;
            timers[i].kind = kind;
            timers[i].arg = arg;
            timers[i].data = data;
            return;
        }
    }
}

static void
cancel_timers (int kind)
{
    int i;

    for (i = 0; i < MAX_TIMERS; i++)
        if (timers[i].used && timers[i].kind == kind)
            timers[i].used = 0;
}

/* Return the time in seconds to the next timer, or -1 when no timer waits. */
static double
next_timer_delay (void)
{
    double t = now (), best = -1;
    int i;

    for (i = 0; i < MAX_TIMERS; i++) {
        if (timers[i].used) {
            double d = timers[i].when - t;

            if (d < 0)
                d = 0;
            if (best < 0 || d < best)
                best = d;
        }
    }
    return best;
}

/* Property helpers. Each one reads the server again, so the values are always live. */

/* Read up to MAX items of a format-32 property into OUT. Return the count, or -1 when the property is missing. */
static long
get_longs (Window w, Atom prop, unsigned long *out, long max)
{
    Atom actual;
    int format;
    unsigned long n = 0, after, i;
    unsigned char *data = NULL;

    if (XGetWindowProperty (dpy, w, prop, 0, max, False, AnyPropertyType, &actual, &format, &n, &after,
                            &data) != Success)
        return -1;
    if (actual == None || format != 32) {
        if (data != NULL)
            XFree (data);
        return -1;
    }
    for (i = 0; i < n && i < (unsigned long)max; i++)
        out[i] = ((unsigned long *)data)[i] & 0xffffffffUL;
    XFree (data);
    return (long)n;
}

/* Read a format-8 property into BUF, as text in quotes. A NUL between strings shows as "|". */
static void
get_text (Window w, Atom prop, char *buf, size_t size)
{
    Atom actual;
    int format;
    unsigned long n = 0, after, i;
    unsigned char *data = NULL;
    size_t len = 0;

    if (XGetWindowProperty (dpy, w, prop, 0, 1024, False, AnyPropertyType, &actual, &format, &n, &after,
                            &data) != Success || actual == None || format != 8) {
        if (data != NULL)
            XFree (data);
        snprintf (buf, size, "(not set)");
        return;
    }
    /* A list of strings ends with a NUL. */
    if (n > 0 && data[n - 1] == '\0')
        n--;
    buf[len++] = '"';
    for (i = 0; i < n && len + 2 < size; i++)
        buf[len++] = data[i] == '\0' ? '|' : (char)data[i];
    buf[len++] = '"';
    buf[len] = '\0';
    XFree (data);
}

/* Write the atoms of an atom-list property into BUF. STRIP is a prefix to leave out of each name. */
static void
get_atoms_text (Window w, Atom prop, const char *strip, char *buf, size_t size)
{
    unsigned long list[64];
    long n = get_longs (w, prop, list, 64), i;
    size_t len = 0, skip = strip != NULL ? strlen (strip) : 0;

    if (n < 0) {
        snprintf (buf, size, "(not set)");
        return;
    }
    if (n == 0) {
        snprintf (buf, size, "(empty)");
        return;
    }
    buf[0] = '\0';
    for (i = 0; i < n && i < 64; i++) {
        char *name = XGetAtomName (dpy, (Atom)list[i]);
        const char *s = name != NULL ? name : "?";

        if (skip > 0 && strncmp (s, strip, skip) == 0)
            s += skip;
        len += (size_t)snprintf (buf + len, len < size ? size - len : 0, "%s%s", i > 0 ? " " : "", s);
        if (name != NULL)
            XFree (name);
        if (len >= size)
            break;
    }
}

static int
has_atom (Window w, Atom prop, Atom value)
{
    unsigned long list[64];
    long n = get_longs (w, prop, list, 64), i;

    for (i = 0; i < n && i < 64; i++)
        if ((Atom)list[i] == value)
            return 1;
    return 0;
}

static void
read_supported (void)
{
    unsigned long list[1024];
    long n = get_longs (root, ATOM (NET_SUPPORTED), list, 1024), i;

    n_supported = 0;
    for (i = 0; i < n && i < 1024; i++)
        supported[n_supported++] = (Atom)list[i];
}

static int
is_supported (Atom a)
{
    int i;

    for (i = 0; i < n_supported; i++)
        if (supported[i] == a)
            return 1;
    return 0;
}

static void
set_utf8 (Window w, Atom prop, const char *s)
{
    XChangeProperty (dpy, w, prop, ATOM (UTF8_STRING), 8, PropModeReplace, (const unsigned char *)s, (int)strlen (s));
}

static void
set_cardinal (Window w, Atom prop, unsigned long value)
{
    XChangeProperty (dpy, w, prop, XA_CARDINAL, 32, PropModeReplace, (unsigned char *)&value, 1);
}

/* Send a client message to the root, as EWMH asks for requests to the window manager. */
static void
send_wm_message (Window w, Atom type, long l0, long l1, long l2, long l3, long l4)
{
    XEvent e;

    memset (&e, 0, sizeof e);
    e.xclient.type = ClientMessage;
    e.xclient.window = w;
    e.xclient.message_type = type;
    e.xclient.format = 32;
    e.xclient.data.l[0] = l0;
    e.xclient.data.l[1] = l1;
    e.xclient.data.l[2] = l2;
    e.xclient.data.l[3] = l3;
    e.xclient.data.l[4] = l4;
    XSendEvent (dpy, root, False, SubstructureRedirectMask | SubstructureNotifyMask, &e);
}

/* _NET_WM_STATE request: ACTION 0 removes, 1 adds, 2 toggles. Source 1 is an application. */
static void
request_state (Window w, long action, Atom state)
{
    send_wm_message (w, ATOM (NET_WM_STATE), action, (long)state, 0, 1, 0);
}

static unsigned long
alloc_color (const char *spec, unsigned long fallback)
{
    XColor c;
    Colormap cmap = DefaultColormap (dpy, screen);

    if (XParseColor (dpy, cmap, spec, &c) && XAllocColor (dpy, cmap, &c))
        return c.pixel;
    return fallback;
}

/* Windows */

static struct helper *
find_helper (Window w)
{
    int i;

    for (i = 0; i < MAX_HELPERS; i++)
        if (helpers[i].w != None && helpers[i].w == w)
            return &helpers[i];
    return NULL;
}

static struct helper *
find_helper_kind (int kind, const char *name)
{
    int i;

    for (i = 0; i < MAX_HELPERS; i++)
        if (helpers[i].w != None && helpers[i].kind == kind && (name == NULL || strcmp (helpers[i].name, name) == 0))
            return &helpers[i];
    return NULL;
}

static void
set_protocols (Window w, int with_sync)
{
    Atom p[3];
    int n = 0;

    p[n++] = ATOM (WM_DELETE_WINDOW);
    p[n++] = ATOM (NET_WM_PING);
    if (with_sync)
        p[n++] = ATOM (NET_WM_SYNC_REQUEST);
    XSetWMProtocols (dpy, w, p, n);
}

/* Set the ICCCM and EWMH properties that every top-level window of the demo has. */
static void
set_common_properties (Window w, const char *name, int x, int y, int width, int height, int min_w, int min_h,
                       int with_position, char **argv, int argc)
{
    XTextProperty tp;
    XSizeHints *size = XAllocSizeHints ();
    XWMHints *hints = XAllocWMHints ();
    XClassHint *cls = XAllocClassHint ();
    char *list[1];

    list[0] = (char *)name;
    XStringListToTextProperty (list, 1, &tp);
    size->flags = PSize | PMinSize | (with_position ? USPosition | PPosition : 0);
    size->x = x;
    size->y = y;
    size->width = width;
    size->height = height;
    size->min_width = min_w;
    size->min_height = min_h;
    hints->flags = InputHint | StateHint;
    hints->input = True;
    hints->initial_state = NormalState;
    cls->res_name = "ewmh-demo";
    cls->res_class = "EwmhDemo";

    /* This also sets WM_CLIENT_MACHINE to the host name, which quartz-wm checks before it signals the process. */
    XSetWMProperties (dpy, w, &tp, NULL, argv, argc, size, hints, cls);
    XFree (tp.value);
    XFree (size);
    XFree (hints);
    XFree (cls);

    set_utf8 (w, ATOM (NET_WM_NAME), name);
    set_cardinal (w, ATOM (NET_WM_PID), (unsigned long)getpid ());
}

static struct helper *
make_helper (int kind, const char *name, const char *wtitle, int x, int y, int width, int height, unsigned long bg)
{
    struct helper *h = NULL;
    int i;

    for (i = 0; i < MAX_HELPERS; i++) {
        if (helpers[i].w == None) {
            h = &helpers[i];
            break;
        }
    }
    if (h == NULL) {
        set_status ("Too many open windows. Close some first.");
        return NULL;
    }
    memset (h, 0, sizeof *h);
    h->kind = kind;
    snprintf (h->name, sizeof h->name, "%s", name);
    h->w = XCreateSimpleWindow (dpy, root, x, y, (unsigned)width, (unsigned)height, 0, px_black, bg);
    set_common_properties (h->w, wtitle, x, y, width, height, 120, 80, kind == H_RESTACK, NULL, 0);
    set_protocols (h->w, kind == H_SYNC && sync_protocol);
    XSelectInput (dpy, h->w, ExposureMask | KeyPressMask | ButtonPressMask | StructureNotifyMask
                  | PropertyChangeMask | FocusChangeMask);
    return h;
}

static void
close_helper (struct helper *h)
{
    if (h->kind == H_SYNC) {
        cancel_timers (T_SYNC_DRAW);
        cancel_timers (T_SYNC_FALLBACK);
        sync_draw_pending = 0;
        sync_waiting = 0;
    }
    XDestroyWindow (dpy, h->w);
    h->w = None;
    dirty = 1;
}

/* Drawing */

static void
draw_string (Drawable d, XFontStruct *f, unsigned long fg, int x, int y, const char *s)
{
    XSetFont (dpy, gc, f->fid);
    XSetForeground (dpy, gc, fg);
    XDrawString (dpy, d, gc, x, y, s, (int)strlen (s));
}

static int
text_width (XFontStruct *f, const char *s)
{
    return XTextWidth (f, s, (int)strlen (s));
}

static void
draw_helper (struct helper *h)
{
    XWindowAttributes wa;
    int i;

    if (h->kind == H_SYNC)
        return;
    XGetWindowAttributes (dpy, h->w, &wa);
    XClearWindow (dpy, h->w);
    if (h->kind == H_RESTACK) {
        /* A big letter, so that the order of A, B and C is clear. */
        XSetForeground (dpy, gc, px_dark);
        XFillRectangle (dpy, h->w, gc, 12, 12, 44, 44);
        draw_string (h->w, bold, px_white, 30, 40, h->name);
    }
    for (i = 0; i < 5; i++)
        if (h->text[i][0] != '\0')
            draw_string (h->w, font, px_black, 12, (h->kind == H_RESTACK ? 80 : 24) + i * line_h, h->text[i]);
    if (h->kind == H_USERTIME || h->kind == H_BUILT) {
        char buf[120];

        snprintf (buf, sizeof buf, "X focus: %s", h->has_focus ? "yes (FocusIn)" : "no");
        draw_string (h->w, bold, h->has_focus ? px_green : px_red, 12, wa.height - 14, buf);
    }
}

/* The sync window: a grid, two diagonals and a thick red border that fill the window. A slow redraw then leaves white
 * gaps and a torn border where the frame grew before the content.
 */
static void
draw_sync (void)
{
    struct helper *h = find_helper_kind (H_SYNC, NULL);
    char buf[160];
    int x, y, w = sync_w, ht = sync_h;

    if (h == NULL)
        return;
    XSetForeground (dpy, gc, px_white);
    XFillRectangle (dpy, h->w, gc, 0, 0, (unsigned)w, (unsigned)ht);
    for (x = 0; x < w; x += 20) {
        XSetForeground (dpy, gc, x % 100 == 0 ? px_dark : px_light);
        XDrawLine (dpy, h->w, gc, x, 0, x, ht);
    }
    for (y = 0; y < ht; y += 20) {
        XSetForeground (dpy, gc, y % 100 == 0 ? px_dark : px_light);
        XDrawLine (dpy, h->w, gc, 0, y, w, y);
    }
    XSetLineAttributes (dpy, gc, 2, LineSolid, CapButt, JoinMiter);
    XSetForeground (dpy, gc, px_blue);
    XDrawLine (dpy, h->w, gc, 0, 0, w - 1, ht - 1);
    XDrawLine (dpy, h->w, gc, w - 1, 0, 0, ht - 1);
    XSetLineAttributes (dpy, gc, 8, LineSolid, CapButt, JoinMiter);
    XSetForeground (dpy, gc, px_red);
    XDrawRectangle (dpy, h->w, gc, 4, 4, (unsigned)(w - 8), (unsigned)(ht - 8));
    XSetLineAttributes (dpy, gc, 0, LineSolid, CapButt, JoinMiter);

    XSetForeground (dpy, gc, px_white);
    XFillRectangle (dpy, h->w, gc, w / 2 - 150, ht / 2 - 40, 300, 4 * line_h + 12);
    snprintf (buf, sizeof buf, "%d x %d", w, ht);
    draw_string (h->w, bold, px_black, w / 2 - text_width (bold, buf) / 2, ht / 2 - 22, buf);
    snprintf (buf, sizeof buf, "mode: %s", sync_mode_names[sync_mode]);
    draw_string (h->w, font, px_black, w / 2 - text_width (font, buf) / 2, ht / 2 - 22 + line_h, buf);
    snprintf (buf, sizeof buf, "sync protocol: %s", sync_protocol ? "on" : "off");
    draw_string (h->w, font, px_black, w / 2 - text_width (font, buf) / 2, ht / 2 - 22 + 2 * line_h, buf);
    snprintf (buf, sizeof buf, "requests %lu, answers %lu", sync_requests, sync_answers);
    draw_string (h->w, font, px_black, w / 2 - text_width (font, buf) / 2, ht / 2 - 22 + 3 * line_h, buf);
}

/* Sync protocol */

static void
sync_answer (void)
{
    XSyncValue v;

    if (!sync_waiting || sync_mode == SYNC_NEVER)
        return;
    XSyncIntsToValue (&v, (unsigned int)sync_lo, (int)sync_hi);
    XSyncSetCounter (dpy, sync_counter, v);
    sync_answers++;
    sync_waiting = 0;
    dirty = 1;
}

static void
sync_schedule_draw (void)
{
    if (!sync_draw_pending) {
        sync_draw_pending = 1;
        add_timer (0.1, T_SYNC_DRAW, 0, 0);
    }
}

/* EWMH: the client sets the counter to the request value after it handles the ConfigureNotify and draws. */
static void
sync_request (XClientMessageEvent *ce)
{
    sync_lo = (unsigned long)ce->data.l[2] & 0xffffffffUL;
    sync_hi = (long)(int)(ce->data.l[3] & 0xffffffffL);
    sync_requests++;
    sync_waiting = 1;
    sync_configured = 0;
    dirty = 1;
    /* quartz-wm can send a request for a size that does not change, and then no ConfigureNotify comes. */
    if (sync_mode != SYNC_NEVER)
        add_timer (0.05, T_SYNC_FALLBACK, 0, 0);
}

static void
sync_configure (int w, int h)
{
    sync_w = w;
    sync_h = h;
    sync_configured = 1;
    if (sync_mode == SYNC_SLOW) {
        sync_schedule_draw ();
    } else {
        draw_sync ();
        sync_answer ();
    }
}

/* Main window drawing */

struct action {
    char key;
    const char *label;
    void (*run) (Time t);
    /* The atom that _NET_SUPPORTED must list for the action, as an index into atoms[] plus 1, or 0 for none. The
     * button is shaded when the window manager does not list it.
     */
    int needs;
};

struct section {
    char key;
    const char *name;
    const char *title;
    int atoms[20];
    struct action actions[14];
    const char *help[20];
    /* The support of the section, when _NET_SUPPORTED does not tell: 0 no, 1 partly, 2 yes */
    int (*check) (void);
};

static void act_undecorated (Time t);
static void act_probes (Time t);
static void act_hang (Time t);
static void act_attention (Time t);
static void act_urgency (Time t);
static void act_clear_attention (Time t);
static void act_ut_fresh (Time t);
static void act_ut_old (Time t);
static void act_ut_zero (Time t);
static void act_ut_none (Time t);
static void act_ut_close (Time t);
static void act_above (Time t);
static void act_below (Time t);
static void act_plain (Time t);
static void act_sync_open (Time t);
static void act_sync_mode (Time t);
static void act_sync_protocol (Time t);
static void act_restack_open (Time t);
static void act_a_above_b (Time t);
static void act_a_below_b (Time t);
static void act_c_below_a (Time t);
static void act_b_topif (Time t);
static void act_b_bottomif (Time t);
static void act_b_opposite (Time t);
static void act_b_type (Time t);
static void act_b_decor (Time t);
static void act_b_transient (Time t);
static void act_b_state (Time t);
static void act_b_hints (Time t);
static void act_b_input (Time t);
static void act_b_initial (Time t);
static void act_b_group (Time t);
static void act_b_override (Time t);
static void act_b_urgency (Time t);
static void act_b_size (Time t);
static void act_b_reset (Time t);
static void act_b_create (Time t);
static void act_b_close_all (Time t);
static void act_strut_sample (Time t);
static void act_desk_goto0 (Time t);
static void act_desk_goto1 (Time t);
static void act_desk_show (Time t);
static void act_desk_hide (Time t);
static void act_desk_count (Time t);
static void act_win_sticky (Time t);
static void act_win_desk0 (Time t);
static void act_win_desk1 (Time t);
static void act_win_all (Time t);
static void act_new_all_desktops (Time t);
static void act_new_desktop0 (Time t);
static void act_t_fullscreen (Time t);
static void act_t_shaded (Time t);
static void act_t_horz (Time t);
static void act_t_vert (Time t);
static void act_t_hidden (Time t);
static void act_t_modal (Time t);
static void act_t_taskbar (Time t);
static void act_t_pager (Time t);
static void act_t_maximized (Time t);
static void act_t_normal (Time t);
static void act_t_monitors (Time t);
static void act_t_iconify (Time t);
static void act_t_activate (Time t);
static void act_h_fixed (Time t);
static void act_h_min (Time t);
static void act_h_max (Time t);
static void act_h_inc (Time t);
static void act_h_aspect (Time t);
static void act_h_clear (Time t);
static void act_h_input_off (Time t);
static void act_h_input_on (Time t);
static void act_h_take_focus (Time t);
static void act_h_transient (Time t);
static void act_strut_top (Time t);
static void act_strut_left (Time t);
static void act_strut_bottom (Time t);
static void act_strut_close (Time t);
static void act_op_half (Time t);
static void act_op_clear (Time t);
static void act_op_bypass (Time t);
static void act_op_region (Time t);
static void act_rq_active_app (Time t);
static void act_rq_active_pager (Time t);
static void act_rq_close (Time t);
static void act_rq_moveresize (Time t);
static void act_rq_icon (Time t);
static void act_rq_icon_clear (Time t);
static void act_sel_take (Time t);
static int check_manager_selection (void);
static void act_icon_name (Time t);
static void act_title (Time t);
static void act_unfocus (Time t);

static const struct section sections[N_SECTIONS] = {
    { '1', "Window builder", "1. Windows with a type, decorations, a parent and hints that you choose",
      { A_NET_WM_WINDOW_TYPE_NORMAL, A_NET_WM_WINDOW_TYPE_DIALOG, A_NET_WM_WINDOW_TYPE_UTILITY,
        A_NET_WM_WINDOW_TYPE_TOOLBAR, A_NET_WM_WINDOW_TYPE_MENU, A_NET_WM_WINDOW_TYPE_SPLASH,
        A_NET_WM_WINDOW_TYPE_DOCK, A_NET_WM_WINDOW_TYPE_DESKTOP, A_NET_WM_WINDOW_TYPE_DROPDOWN_MENU,
        A_NET_WM_WINDOW_TYPE_POPUP_MENU, A_NET_WM_WINDOW_TYPE_TOOLTIP, A_NET_WM_WINDOW_TYPE_NOTIFICATION,
        A_NET_WM_WINDOW_TYPE_COMBO, A_NET_WM_WINDOW_TYPE_DND, -1 },
      { { 'a', "Type", act_b_type }, { 'b', "Decorations", act_b_decor }, { 'c', "Transient for", act_b_transient },
        { 'd', "State", act_b_state }, { 'e', "Size hints", act_b_hints }, { 'f', "Input model", act_b_input },
        { 'g', "Initial state", act_b_initial }, { 'h', "Group", act_b_group },
        { 'i', "Override-redirect", act_b_override }, { 'j', "Urgency", act_b_urgency },
        { 'k', "Size", act_b_size }, { 'l', "Reset", act_b_reset }, { 'm', "Create the window", act_b_create },
        { 'n', "Close all", act_b_close_all } },
      { "Each button from [a] to [k] cycles one option. [m] creates a window with the choices, and the live",
        "values show the latest window. Escape closes a built window. Key T makes the latest built window",
        "the target of the buttons of the other sections.",
        "Try: a dialog that is transient for the main window; a utility window (a small title bar);",
        "a window with no decorations; a fixed size window (no zoom button); a modal dialog; a window of",
        "an unknown type (expected to be managed as a normal window); a dock, a desktop or a tooltip window.",
        "An override-redirect window is not managed: it has no frame and takes no focus.",
        "A transient for itself, for a missing window or for a cycle must not hang quartz-wm.",
        "Input models: a passive window gets focus from the click. A locally and a globally active one",
        "get WM_TAKE_FOCUS, and a window with no input never gets the focus.", NULL },
      NULL },
    { '2', "Move and resize", "2. _NET_WM_MOVERESIZE: move and resize from the client",
      { A_NET_WM_MOVERESIZE, -1 },
      { { 'a', "Undecorated mode on or off", act_undecorated } },
      { "This window draws its own title strip and resize grips, as a GTK header bar does.",
        "Press button 1 on the strip at the top and drag: quartz-wm moves the window.",
        "Press on a dark corner square or on an edge of the window and drag: quartz-wm resizes it.",
        "On the press, the demo releases its pointer grab and sends _NET_WM_MOVERESIZE to the root.",
        "The drag ends when you release the button.",
        "Turn on the undecorated mode ([a]): quartz-wm then draws no title bar, and the strip and the",
        "grips are the only way to move and resize the window.",
        "An old quartz-wm ignores the message, and nothing moves.", NULL } },
    { '3', "Frame extents", "3. _NET_FRAME_EXTENTS and _NET_REQUEST_FRAME_EXTENTS",
      { A_NET_FRAME_EXTENTS, A_NET_REQUEST_FRAME_EXTENTS, -1 },
      { { 'a', "Undecorated mode on or off", act_undecorated },
        { 'b', "Ask for the extents of three unmapped windows", act_probes, A_NET_REQUEST_FRAME_EXTENTS + 1 } },
      { "Before it mapped this window, the demo sent _NET_REQUEST_FRAME_EXTENTS and waited 1 second.",
        "quartz-wm answers with an estimate, also for a window that it does not manage yet.",
        "The values are left, right, top, bottom. quartz-wm adds only a title bar: for example 22",
        "pixels for a normal window, 16 for a utility window, and 0 for a window with no decorations.",
        "[a] sets or deletes _MOTIF_WM_HINTS on this mapped window. The title bar goes away or comes",
        "back, the content stays in place on the screen, and _NET_FRAME_EXTENTS changes at once.",
        "[b] makes three unmapped windows (normal, utility, undecorated) and asks for their extents.",
        NULL } },
    { '4', "Ping, Force Quit", "4. _NET_WM_PING: not responding and Force Quit",
      { A_NET_WM_PING, A_NET_WM_PID, -1 },
      { { 'a', "Hang for 20 seconds", act_hang, A_NET_WM_PING + 1 } },
      { "The demo answers each _NET_WM_PING at once, except during the hang.",
        "1. Press [a]. The demo stops reading events for 20 seconds.",
        "2. Click the close button in the quartz-wm title bar (undecorated mode off).",
        "   quartz-wm sends WM_DELETE_WINDOW and a _NET_WM_PING.",
        "3. After wm_ping_timeout seconds (default 5) the title shows (Not Responding), and an alert",
        "   asks you to Wait or Force Quit.",
        "Wait: the process keeps running. At the end of the hang the demo answers the ping, the mark",
        "goes away, and the demo ignores the close request that came during the hang.",
        "Force Quit: quartz-wm disconnects the demo and sends SIGTERM to it. If the same process still",
        "runs after 5 seconds, it gets SIGKILL. quartz-wm signals the process only when the server,",
        "_NET_WM_PID and WM_CLIENT_MACHINE agree that it is a local process of the user.",
        "Keys: wm_ping_timeout (0 turns pings off), wm_force_quit_hung (false: the mark, no alert).",
        NULL } },
    { '5', "Attention", "5. _NET_WM_STATE_DEMANDS_ATTENTION and the urgency hint",
      { A_NET_WM_STATE_DEMANDS_ATTENTION, -1 },
      { { 'a', "Demand attention in 5 s", act_attention, A_NET_WM_STATE_DEMANDS_ATTENTION + 1 },
        { 'b', "Set the urgency hint in 5 s", act_urgency },
        { 'c', "Clear both now", act_clear_attention, A_NET_WM_STATE_DEMANDS_ATTENTION + 1 } },
      { "[a] and [b] wait 5 seconds and then ask for attention. Switch to another app in that time.",
        "The title bar and the Window menu then show (Needs Attention), and the X11 icon in the Dock",
        "bounces. If X11 is active when the window asks, the icon bounces when you leave X11.",
        "The mark goes away when this window gets the focus while X11 is active. Thus if this window",
        "has the focus and X11 is active when it asks, the request ends at once.",
        "[a] adds _NET_WM_STATE_DEMANDS_ATTENTION. quartz-wm removes it when the window gets attention.",
        "[b] sets UrgencyHint in WM_HINTS. quartz-wm never changes WM_HINTS: use [c] to clear it, and",
        "clear and set it again to ask again.",
        "The icon bounces once. With wm_urgency_critical true, the urgency hint makes it bounce until",
        "you switch to X11. Without an action of yours, it bounces at most once in 10 seconds.",
        NULL } },
    { '6', "User time", "6. _NET_WM_USER_TIME: focus stealing prevention",
      { A_NET_WM_USER_TIME, A_NET_WM_USER_TIME_WINDOW, -1 },
      { { 'a', "New window in 3 s, fresh time", act_ut_fresh, A_NET_WM_USER_TIME + 1 },
        { 'b', "New window in 3 s, old time", act_ut_old, A_NET_WM_USER_TIME + 1 },
        { 'c', "New window in 3 s, time 0", act_ut_zero, A_NET_WM_USER_TIME + 1 },
        { 'd', "New window in 3 s, no time", act_ut_none, A_NET_WM_USER_TIME + 1 },
        { 'e', "Close the test windows", act_ut_close } },
      { "The demo sets _NET_WM_USER_TIME on this window at each key press and button press.",
        "Each of [a] to [d] opens a window after 3 seconds, with _NET_WM_USER_TIME set before map:",
        "[a] the time of your click: the new window gets the focus.",
        "[b] 60 seconds before your click: no focus, and the new window shows (Needs Attention).",
        "[c] 0: no focus and no mark.",
        "[d] no _NET_WM_USER_TIME: the new window gets the focus, as before.",
        "Do not click or type during the delay: a later action makes the time of the window old.",
        "If you leave X11 during the delay, [a] gets no focus either and the Dock icon bounces,",
        "because its time is before the time you left X11.",
        "wm_focus_on_new_window false keeps X11 in the background. The rules apply in both cases.",
        NULL } },
    { '7', "Above and below", "7. _NET_WM_STATE_ABOVE and _NET_WM_STATE_BELOW",
      { A_NET_WM_STATE_ABOVE, A_NET_WM_STATE_BELOW, A_NET_WM_ACTION_ABOVE, A_NET_WM_ACTION_BELOW, -1 },
      { { 'a', "Always on top on or off", act_above, A_NET_WM_STATE_ABOVE + 1 },
        { 'b', "Always below on or off", act_below, A_NET_WM_STATE_BELOW + 1 },
        { 'c', "Open a plain window to compare", act_plain } },
      { "[a] toggles _NET_WM_STATE_ABOVE. The window then stays above the normal windows, of X11",
        "and of the other apps, also when you click them.",
        "[b] toggles _NET_WM_STATE_BELOW. The window then stays below the other X11 windows, also when",
        "you click it.",
        "The two states exclude each other: one request clears the other state.",
        "quartz-wm lists _NET_WM_ACTION_ABOVE and _NET_WM_ACTION_BELOW in _NET_WM_ALLOWED_ACTIONS",
        "for normal and dialog windows only.",
        "[c] opens a plain window. Click it and this window in turn to see the order.",
        NULL } },
    { '8', "Sync resize", "8. _NET_WM_SYNC_REQUEST: resize in step with the redraw",
      { A_NET_WM_SYNC_REQUEST, A_NET_WM_SYNC_REQUEST_COUNTER, -1 },
      { { 'a', "Open the sync window", act_sync_open, A_NET_WM_SYNC_REQUEST + 1 },
        { 'b', "Next mode: normal, slow, never", act_sync_mode, A_NET_WM_SYNC_REQUEST + 1 },
        { 'c', "Sync protocol on or off", act_sync_protocol, A_NET_WM_SYNC_REQUEST + 1 } },
      { "[a] opens a window with a grid, two diagonals and a red border that fill it. Drag a corner",
        "of its quartz-wm frame to resize it, and watch the right and bottom edges.",
        "normal: the demo draws and answers at once. The red border stays at the edge of the frame.",
        "slow: the demo waits 100 ms before each redraw. With sync on, the frame waits too and grows",
        "in steps, with no gaps. With sync off ([c]), white gaps and a torn border show.",
        "never: the demo does not answer. quartz-wm waits wm_sync_request_timeout_ms (200 ms) once,",
        "then stops waiting for this window. The frame then runs ahead of the content.",
        "quartz-wm waits again after a late answer: switch to normal, and the demo answers at once.",
        "A sync timeout never marks the window as not responding.",
        NULL } },
    { '9', "Restack", "9. _NET_RESTACK_WINDOW: restack from a pager",
      { A_NET_RESTACK_WINDOW, -1 },
      { { 'a', "Open A, B, C", act_restack_open, A_NET_RESTACK_WINDOW + 1 },
        { 'b', "A above B", act_a_above_b, A_NET_RESTACK_WINDOW + 1 },
        { 'c', "A below B", act_a_below_b, A_NET_RESTACK_WINDOW + 1 },
        { 'd', "C below A", act_c_below_a, A_NET_RESTACK_WINDOW + 1 },
        { 'e', "B TopIf", act_b_topif, A_NET_RESTACK_WINDOW + 1 },
        { 'f', "B BottomIf", act_b_bottomif, A_NET_RESTACK_WINDOW + 1 },
        { 'g', "B Opposite", act_b_opposite, A_NET_RESTACK_WINDOW + 1 } },
      { "[a] opens three windows A, B and C in a cascade. C is on top.",
        "[b] to [d] send _NET_RESTACK_WINDOW with source 2 (a pager), a sibling, and Above or Below.",
        "[e] to [g] send it with no sibling, and the stack mode TopIf, BottomIf or Opposite:",
        "TopIf raises B if another window covers it. BottomIf lowers B if it covers another window.",
        "Opposite does the one of the two that applies.",
        "The list below shows _NET_CLIENT_LIST_STACKING from the bottom to the top.",
        "A restack never changes the focus. A window comes in front of other apps only while X11",
        "is the active app.",
        NULL } },
    { '0', "Visible names", "10. _NET_WM_VISIBLE_NAME, _NET_WM_ICON_NAME, _NET_WM_VISIBLE_ICON_NAME",
      { A_NET_WM_VISIBLE_NAME, A_NET_WM_ICON_NAME, A_NET_WM_VISIBLE_ICON_NAME, -1 },
      { { 'a', "Icon name on or off", act_icon_name, A_NET_WM_ICON_NAME + 1 },
        { 'b', "Change the title", act_title },
        { 'c', "Demand attention in 5 s", act_attention, A_NET_WM_STATE_DEMANDS_ATTENTION + 1 } },
      { "quartz-wm writes _NET_WM_VISIBLE_NAME while a mark shows in the title, (Not Responding) or",
        "(Needs Attention), and deletes it when the mark goes away. [c] shows the attention mark;",
        "section 4 shows the other one.",
        "[a] sets an icon name (_NET_WM_ICON_NAME and WM_ICON_NAME) that differs from the title, or",
        "deletes it. [b] changes the title.",
        "_NET_WM_VISIBLE_ICON_NAME is the Dock label of the minimized window, when it differs from",
        "the icon name. The Dock shows the title by default, and the icon name with the key",
        "wm_dock_icon_name true. Minimize this window to see the Dock label.",
        NULL } },
    { 0, "Focused state", "11. _NET_WM_STATE_FOCUSED: the active look",
      { A_NET_WM_STATE_FOCUSED, -1 },
      { { 'a', "Ask quartz-wm to remove FOCUSED", act_unfocus, A_NET_WM_STATE_FOCUSED + 1 } },
      { "The title strip at the top follows _NET_WM_STATE_FOCUSED, as a client-side decorated app",
        "does: blue while the state is set, gray while it is not.",
        "quartz-wm sets the state when the window has the X focus and X11 is the active app.",
        "Click another app or another X11 window: the strip turns gray. Click here: it turns blue.",
        "The X focus line shows the FocusIn and FocusOut events, to compare. With X11 in the",
        "background, the window keeps the X focus but loses FOCUSED.",
        "[a] asks quartz-wm to remove FOCUSED. quartz-wm ignores the request: only it sets the state.",
        NULL } },
    { 0, "Desktops", "12. Desktops of the root window: _NET_NUMBER_OF_DESKTOPS and the others",
      { A_NET_NUMBER_OF_DESKTOPS, A_NET_CURRENT_DESKTOP, A_NET_DESKTOP_NAMES, A_NET_DESKTOP_GEOMETRY,
        A_NET_DESKTOP_VIEWPORT, A_NET_SHOWING_DESKTOP, -1 },
      { { 'a', "Go to desktop 0", act_desk_goto0, A_NET_CURRENT_DESKTOP + 1 }, { 'b', "Go to desktop 1", act_desk_goto1, A_NET_CURRENT_DESKTOP + 1 },
        { 'c', "Show the desktop", act_desk_show, A_NET_SHOWING_DESKTOP + 1 }, { 'd', "Stop showing the desktop", act_desk_hide, A_NET_SHOWING_DESKTOP + 1 },
        { 'e', "Ask for 3 desktops", act_desk_count, A_NET_NUMBER_OF_DESKTOPS + 1 } },
      { "quartz-wm has one desktop. It publishes _NET_NUMBER_OF_DESKTOPS 1, _NET_CURRENT_DESKTOP 0, the",
        "geometry and the viewport of that desktop, and a name for it.",
        "[a] and [b] send _NET_CURRENT_DESKTOP. Desktop 1 does not exist, so the request does nothing.",
        "[c] sends _NET_SHOWING_DESKTOP 1: quartz-wm hides the windows. [d] brings them back. A new",
        "window also ends the show-desktop mode.",
        "[e] asks for 3 desktops. A window manager with one desktop ignores it.",
        "Spaces: a macOS Space is not an EWMH desktop, and this window manager does not map one to the",
        "other. The values stay the same when you switch Spaces.", NULL } },
    { 0, "Window desktop", "13. _NET_WM_DESKTOP, _NET_WM_STATE_STICKY and _NET_WM_ACTION_STICK",
      { A_NET_WM_DESKTOP, A_NET_WM_STATE_STICKY, A_NET_WM_ACTION_STICK, A_NET_WM_ACTION_CHANGE_DESKTOP, -1 },
      { { 'a', "Toggle sticky", act_win_sticky, A_NET_WM_STATE_STICKY + 1 }, { 'b', "Move to desktop 0", act_win_desk0, A_NET_WM_DESKTOP + 1 },
        { 'c', "Move to desktop 1", act_win_desk1, A_NET_WM_DESKTOP + 1 }, { 'd', "All desktops", act_win_all, A_NET_WM_DESKTOP + 1 },
        { 'e', "New window: all desktops", act_new_all_desktops, A_NET_WM_DESKTOP + 1 },
        { 'f', "New window: desktop 0", act_new_desktop0, A_NET_WM_DESKTOP + 1 } },
      { "The requests go to the target window. Key T switches between the main window and the latest",
        "built window.",
        "quartz-wm writes _NET_WM_DESKTOP: 0, or 0xFFFFFFFF while the window is sticky. A sticky window",
        "shows on all Spaces (it is stationary).",
        "[a] toggles _NET_WM_STATE_STICKY. The window then shows on every Space, and _NET_WM_DESKTOP",
        "changes to 0xFFFFFFFF. Switch Spaces to check.",
        "[b] and [c] ask for a desktop. The window keeps its place on the one desktop 0, and desktop 1",
        "does not exist. [d] asks for all desktops, which means sticky.",
        "[e] and [f] open a window that has _NET_WM_DESKTOP before the map. All desktops at the map",
        "starts the window as sticky.", NULL } },
    { 0, "Maximize, fullscreen", "14. Maximize, fullscreen and shade requests",
      { A_NET_WM_STATE_MAXIMIZED_HORZ, A_NET_WM_STATE_MAXIMIZED_VERT, A_NET_WM_STATE_FULLSCREEN,
        A_NET_WM_STATE_SHADED, A_NET_WM_ACTION_MAXIMIZE_HORZ, A_NET_WM_ACTION_MAXIMIZE_VERT,
        A_NET_WM_ACTION_FULLSCREEN, A_NET_WM_ACTION_SHADE, A_NET_WM_FULLSCREEN_MONITORS, -1 },
      { { 'a', "Maximize (both)", act_t_maximized, A_NET_WM_STATE_MAXIMIZED_HORZ + 1 }, { 'b', "Maximize horizontally", act_t_horz, A_NET_WM_STATE_MAXIMIZED_HORZ + 1 },
        { 'c', "Maximize vertically", act_t_vert, A_NET_WM_STATE_MAXIMIZED_VERT + 1 }, { 'd', "Fullscreen", act_t_fullscreen, A_NET_WM_STATE_FULLSCREEN + 1 },
        { 'e', "Shade", act_t_shaded, A_NET_WM_STATE_SHADED + 1 }, { 'f', "Fullscreen monitors", act_t_monitors, A_NET_WM_FULLSCREEN_MONITORS + 1 },
        { 'g', "Back to normal", act_t_normal } },
      { "The requests go to the target window. Key T switches between the main window and the latest",
        "built window. Each button toggles the state, and the live values show the answer.",
        "quartz-wm has one zoom state, so a request for one axis is expected to maximize both.",
        "Fullscreen hides the title bar and fills the screen. Shade rolls the window up to its title bar.",
        "[f] sends _NET_WM_FULLSCREEN_MONITORS, which quartz-wm does not implement.",
        "A window with fixed size hints, or with the resize function off, should have no maximize action in",
        "_NET_WM_ALLOWED_ACTIONS. Make such a window in section 1 and compare.", NULL } },
    { 0, "Iconify, skip, modal", "15. Iconify, hidden, skip taskbar, skip pager and modal",
      { A_NET_WM_STATE_HIDDEN, A_NET_WM_STATE_MODAL, A_NET_WM_STATE_SKIP_TASKBAR, A_NET_WM_STATE_SKIP_PAGER,
        A_NET_WM_ACTION_MINIMIZE, A_NET_WM_ACTION_CLOSE, A_NET_WM_ACTION_MOVE, A_NET_WM_ACTION_RESIZE, -1 },
      { { 'a', "Iconify (WM_CHANGE_STATE)", act_t_iconify }, { 'b', "Toggle hidden", act_t_hidden, A_NET_WM_STATE_HIDDEN + 1 },
        { 'c', "Toggle skip taskbar", act_t_taskbar, A_NET_WM_STATE_SKIP_TASKBAR + 1 }, { 'd', "Toggle skip pager", act_t_pager, A_NET_WM_STATE_SKIP_PAGER + 1 },
        { 'e', "Toggle modal", act_t_modal, A_NET_WM_STATE_MODAL + 1 }, { 'f', "Activate", act_t_activate, A_NET_ACTIVE_WINDOW + 1 } },
      { "The requests go to the target window. Key T switches between the main window and the latest",
        "built window.",
        "[a] is the ICCCM way to iconify: a WM_CHANGE_STATE message with IconicState. The window goes to",
        "the Dock, and WM_STATE becomes IconicState. [f] sends _NET_ACTIVE_WINDOW to bring it back.",
        "[b]: a request for _NET_WM_STATE_HIDDEN minimizes the window, and a second one restores it.",
        "[c]: skip taskbar removes the window from the Window menu. [d]: skip pager only sets the state, because",
        "quartz-wm has no pager. The two states are independent.",
        "[e]: modal asks that the window blocks input to the window that it is transient for. Make a",
        "transient window with the state modal in section 1 to see it.", NULL } },
    { 0, "ICCCM hints", "16. ICCCM: WM_NORMAL_HINTS, WM_HINTS, WM_PROTOCOLS, WM_STATE, WM_TRANSIENT_FOR",
      { -1 },
      { { 'a', "Fixed size", act_h_fixed }, { 'b', "Minimum 300x200", act_h_min },
        { 'c', "Maximum 500x400", act_h_max }, { 'd', "Increments 20x20", act_h_inc },
        { 'e', "Aspect 2:1", act_h_aspect }, { 'f', "Restore the hints", act_h_clear },
        { 'g', "Input false", act_h_input_off }, { 'h', "Input true", act_h_input_on },
        { 'i', "Toggle WM_TAKE_FOCUS", act_h_take_focus }, { 'j', "Toggle WM_TRANSIENT_FOR", act_h_transient } },
      { "The buttons change the hints of the target window on the mapped window. Key T switches between",
        "the main window and the latest built window. Resize the window afterwards.",
        "[a] to [e]: expected: the limits, the increments and the aspect hold at once in a resize, and a",
        "fixed size window has no zoom.",
        "[g]: with input false and no WM_TAKE_FOCUS the window never gets the focus. [i] adds or removes",
        "WM_TAKE_FOCUS: with it in the list, the window manager is expected to send it at a click.",
        "[j] adds or removes WM_TRANSIENT_FOR on a mapped built window. Section 1 makes a built window.",
        "The live values show what is set, as the window manager reads it.", NULL },
      NULL },
    { 0, "Struts, work area", "17. _NET_WORKAREA, _NET_WM_STRUT and _NET_WM_STRUT_PARTIAL",
      { A_NET_WORKAREA, A_NET_WM_STRUT, A_NET_WM_STRUT_PARTIAL, -1 },
      { { 'a', "Dock at the top", act_strut_top, A_NET_WM_STRUT + 1 }, { 'b', "Dock at the left", act_strut_left, A_NET_WM_STRUT + 1 },
        { 'c', "Dock at the bottom", act_strut_bottom, A_NET_WM_STRUT + 1 }, { 'd', "Close the docks", act_strut_close },
        { 'e', "Sample dock (no strut)", act_strut_sample } },
      { "A panel or a dock window reserves screen space with _NET_WM_STRUT or _NET_WM_STRUT_PARTIAL, and",
        "the window manager keeps maximized windows out of that space.",
        "[a] to [c] open a dock window with the strut on one edge.",
        "[e] opens a small DOCK window with no strut, to see the window type alone.",
        "quartz-wm does not list the struts in _NET_SUPPORTED. _NET_WORKAREA follows the menu bar and the Dock.",
        "Maximize the main window ([a] in section 14) with a dock open and see whether it stays out of the",
        "dock area.", NULL } },
    { 0, "Opacity, compositor", "18. _NET_WM_WINDOW_OPACITY, _NET_WM_BYPASS_COMPOSITOR, _NET_WM_OPAQUE_REGION",
      { A_NET_WM_WINDOW_OPACITY, A_NET_WM_BYPASS_COMPOSITOR, A_NET_WM_OPAQUE_REGION, -1 },
      { { 'a', "Opacity 50%", act_op_half, A_NET_WM_WINDOW_OPACITY + 1 }, { 'b', "Bypass compositor", act_op_bypass, A_NET_WM_BYPASS_COMPOSITOR + 1 },
        { 'c', "Opaque region", act_op_region, A_NET_WM_OPAQUE_REGION + 1 }, { 'd', "Delete them", act_op_clear } },
      { "These properties are hints for a compositing window manager. The buttons set them on the target",
        "window. Key T switches between the main window and the latest built window.",
        "quartz-wm does not list them in _NET_SUPPORTED, and the window is expected to stay opaque. The",
        "live values only show that the property is set.", NULL } },
    { 0, "Requests", "19. _NET_ACTIVE_WINDOW, _NET_CLOSE_WINDOW, _NET_MOVERESIZE_WINDOW and _NET_WM_ICON",
      { A_NET_CLIENT_LIST, A_NET_ACTIVE_WINDOW, A_NET_CLOSE_WINDOW, A_NET_MOVERESIZE_WINDOW, A_NET_WM_ICON,
        -1 },
      { { 'a', "Activate (application)", act_rq_active_app, A_NET_ACTIVE_WINDOW + 1 }, { 'b', "Activate (pager, time 0)", act_rq_active_pager, A_NET_ACTIVE_WINDOW + 1 },
        { 'c', "Close", act_rq_close, A_NET_CLOSE_WINDOW + 1 }, { 'd', "Move and resize", act_rq_moveresize, A_NET_MOVERESIZE_WINDOW + 1 },
        { 'e', "Set the icon", act_rq_icon, A_NET_WM_ICON + 1 }, { 'f', "Delete the icon", act_rq_icon_clear } },
      { "The requests go to the target window. Key T switches between the main window and the latest",
        "built window.",
        "[a] and [b] ask to activate the window. Expected: an application request with the last user time is",
        "honored, and a pager request is honored too. An application request with an old time makes the",
        "window ask for attention instead.",
        "[c] asks the window to close: the demo gets WM_DELETE_WINDOW. [d] moves the window to 200,160 and",
        "sizes it 520x360. [e] sets a 32x32 icon that the title bar and the Dock tile can show.", NULL } },
    { 0, "Manager selection", "20. ICCCM manager selection WM_S<n> and the MANAGER message",
      { -1 },
      { { 'a', "Take WM_S0 (quartz-wm exits)", act_sel_take } },
      { "A window manager owns the selection WM_S<n> of each screen. A second window manager sees the",
        "owner and stops, or it takes the selection and the first one gives up.",
        "The live values show the owner window of WM_S0 and its _NET_WM_NAME.",
        "[a] takes WM_S0 away from quartz-wm. quartz-wm gets SelectionClear and exits, and the windows",
        "lose their frames. Restart quartz-wm after that.", NULL },
      check_manager_selection },
};

/* The rectangles of the buttons and of the section names, for the clicks */
static XRectangle button_rects[14];
static int n_button_rects;
static XRectangle list_rects[N_SECTIONS];

/* 0 unsupported, 1 partial, 2 supported, 3 unchecked */
static int
section_support (int s)
{
    int i, n = 0, yes = 0;

    if (sections[s].check != NULL)
        return sections[s].check ();
    if (sections[s].atoms[0] < 0)
        return 3;
    for (i = 0; sections[s].atoms[i] >= 0; i++) {
        n++;
        if (is_supported (atoms[sections[s].atoms[i]]))
            yes++;
    }
    return yes == n ? 2 : yes > 0 ? 1 : 0;
}

static const char *
wm_name (char *buf, size_t size)
{
    unsigned long check;

    if (get_longs (root, ATOM (NET_SUPPORTING_WM_CHECK), &check, 1) != 1) {
        snprintf (buf, size, "(no _NET_SUPPORTING_WM_CHECK)");
        return buf;
    }
    get_text ((Window)check, ATOM (NET_WM_NAME), buf, size);
    return buf;
}

static void
live_atoms (Window w, Atom prop, const char *label, const char *strip)
{
    char buf[600];
    size_t len, start = 0;

    get_atoms_text (w, prop, strip, buf, sizeof buf);
    len = strlen (buf);
    /* Wrap long lists at a space. */
    while (len - start > 66) {
        size_t cut = start + 66;

        while (cut > start && buf[cut] != ' ')
            cut--;
        if (cut == start)
            cut = start + 66;
        live_add ("%s%.*s", start == 0 ? label : "    ", (int)(cut - start), buf + start);
        start = cut + 1;
    }
    live_add ("%s%s", start == 0 ? label : "    ", buf + start);
}

static void
live_longs (Window w, Atom prop, const char *label, int hex)
{
    unsigned long v[8];
    long n = get_longs (w, prop, v, 8), i;
    char buf[160];
    size_t len = 0;

    if (n < 0) {
        live_add ("%snot set", label);
        return;
    }
    buf[0] = '\0';
    for (i = 0; i < n && i < 8; i++)
        len += (size_t)snprintf (buf + len, sizeof buf - len, hex ? "%s0x%lX" : "%s%lu", i > 0 ? " " : "", v[i]);
    live_add ("%s%s", label, n == 0 ? "(empty)" : buf);
}

static void
live_text (Window w, Atom prop, const char *label)
{
    char buf[200];

    get_text (w, prop, buf, sizeof buf);
    live_add ("%s%s", label, buf);
}

static const char *
stacking_name (Window w, char *buf, size_t size)
{
    struct helper *h;

    if (w == mainw)
        return "demo";
    h = find_helper (w);
    if (h != NULL)
        return h->name;
    snprintf (buf, size, "0x%lx", w);
    return buf;
}

/* The window builder of section 1 and the target of the requests */

struct build_cfg {
    int type, decor, transient, state, hints, input, initial, group, override_redirect, urgency, size;
    long desktop;               /* -2: _NET_WM_DESKTOP is not set at map */
    int strut[4];               /* left, right, top, bottom, or -1 for none */
    int geom[4];                /* x, y, width, height, or a width of 0 for the size option */
};

static const struct build_cfg build_default = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, -2, { -1, -1, -1, -1 }, { 0, 0, 0, 0 } };
static struct build_cfg cfg;
static int n_built;
static Window last_built;
static int target_built;

#define NELEM(a) (sizeof (a) / sizeof ((a)[0]))

static const char *type_names[] = {
    "(none)", "NORMAL", "DIALOG", "UTILITY", "TOOLBAR", "MENU", "SPLASH", "DOCK", "DESKTOP", "DROPDOWN_MENU",
    "POPUP_MENU", "TOOLTIP", "NOTIFICATION", "COMBO", "DND", "unknown atom", "DIALOG, then NORMAL"
};

/* MWM flags, functions and decorations. Bit 0 of a list means all but the listed items. */
static const struct {
    const char *name;
    long flags, functions, decorations;
} decor_table[] = {
    { "default (no hint)", 0, 0, 0 },
    { "none", 2, 0, 0 },
    { "all", 2, 0, 1 },
    { "border only", 2, 0, 2 },
    { "title only", 2, 0, 8 },
    { "title and menu", 2, 0, 24 },
    { "all but maximize", 2, 0, 1 | 64 },
    { "no resize (function)", 1, 1 | 2, 0 },
    { "no move (function)", 1, 1 | 4, 0 },
    { "no close (function)", 1, 1 | 32, 0 },
    { "no minimize or maximize (function)", 1, 1 | 8 | 16, 0 },
    { "no functions", 1, 0, 0 },
};

static const char *transient_names[] = {
    "none", "the main window", "the previous built window", "itself (invalid)", "the root window",
    "a missing window"
};

static const struct {
    const char *name;
    const char *atoms[3];
} state_table[] = {
    { "(none)", { NULL } },
    { "modal", { "_NET_WM_STATE_MODAL", NULL } },
    { "above", { "_NET_WM_STATE_ABOVE", NULL } },
    { "below", { "_NET_WM_STATE_BELOW", NULL } },
    { "fullscreen", { "_NET_WM_STATE_FULLSCREEN", NULL } },
    { "maximized", { "_NET_WM_STATE_MAXIMIZED_HORZ", "_NET_WM_STATE_MAXIMIZED_VERT", NULL } },
    { "maximized horizontally", { "_NET_WM_STATE_MAXIMIZED_HORZ", NULL } },
    { "maximized vertically", { "_NET_WM_STATE_MAXIMIZED_VERT", NULL } },
    { "shaded", { "_NET_WM_STATE_SHADED", NULL } },
    { "sticky", { "_NET_WM_STATE_STICKY", NULL } },
    { "hidden", { "_NET_WM_STATE_HIDDEN", NULL } },
    { "skip taskbar", { "_NET_WM_STATE_SKIP_TASKBAR", NULL } },
    { "skip pager", { "_NET_WM_STATE_SKIP_PAGER", NULL } },
    { "skip taskbar and pager", { "_NET_WM_STATE_SKIP_TASKBAR", "_NET_WM_STATE_SKIP_PAGER", NULL } },
    { "demands attention", { "_NET_WM_STATE_DEMANDS_ATTENTION", NULL } },
    { "modal and above", { "_NET_WM_STATE_MODAL", "_NET_WM_STATE_ABOVE", NULL } },
};

static const char *hints_names[] = {
    "none beyond size and minimum size", "fixed size (minimum = maximum)", "minimum size 300x200",
    "maximum size 500x400", "resize increments 20x20, base 40x40", "aspect ratio 2:1",
    "size limits, gravity SouthEast", "user position (USPosition)", "program position (PPosition)"
};

static const char *input_names[] = {
    "passive (Input true)", "locally active (Input true and WM_TAKE_FOCUS)",
    "globally active (Input false and WM_TAKE_FOCUS)", "no input (Input false)"
};

static const char *initial_names[] = { "normal", "iconic" };
static const char *group_names[] = { "none", "the main window", "itself" };
static const char *size_names[] = { "small 300x180", "medium 460x300", "large 700x460" };
static const int size_table[][2] = { { 300, 180 }, { 460, 300 }, { 700, 460 } };

static Window
target_window (void)
{
    if (target_built && last_built != None && find_helper (last_built) != NULL)
        return last_built;
    return mainw;
}

static const char *
target_name (void)
{
    struct helper *h = find_helper (target_window ());

    return h != NULL ? h->name : "the main window";
}

/* "x,y WxH" of the window on the screen, or "(gone)" */
static void
live_geometry (Window w, const char *label)
{
    XWindowAttributes wa;
    Window child;
    int x, y;

    if (!XGetWindowAttributes (dpy, w, &wa)) {
        live_add ("%s(gone)", label);
        return;
    }
    XTranslateCoordinates (dpy, w, root, 0, 0, &x, &y, &child);
    live_add ("%s%d,%d %dx%d (client window, on the screen)", label, x, y, wa.width, wa.height);
}

static void
live_wm_state (Window w, const char *label)
{
    unsigned long v[2];
    long n = get_longs (w, ATOM (WM_STATE), v, 2);

    if (n < 1) {
        live_add ("%snot set", label);
        return;
    }
    live_add ("%s%s (%lu)", label, v[0] == 1 ? "NormalState" : v[0] == 3 ? "IconicState" : v[0] == 0
              ? "WithdrawnState" : "?", v[0]);
}

static void
live_window_ids (Window w, Atom prop, const char *label)
{
    unsigned long list[64];
    long n = get_longs (w, prop, list, 64), i;
    char line[600], name[32];
    size_t len = 0;

    if (n < 0) {
        live_add ("%snot set", label);
        return;
    }
    line[0] = '\0';
    for (i = 0; i < n && i < 64; i++)
        len += (size_t)snprintf (line + len, len < sizeof line ? sizeof line - len : 0, "%s%s", i > 0 ? " " : "",
                                 stacking_name ((Window)list[i], name, sizeof name));
    live_add ("%s%.80s", label, n == 0 ? "(empty)" : line);
    if (len > 80)
        live_add ("    %.90s", line + 80);
}

static void
live_normal_hints (Window w)
{
    XSizeHints sh;
    long supplied;

    if (!XGetWMNormalHints (dpy, w, &sh, &supplied)) {
        live_add ("WM_NORMAL_HINTS: not set");
        return;
    }
    live_add ("WM_NORMAL_HINTS flags 0x%lx:%s%s%s%s%s%s%s%s", (unsigned long)sh.flags,
              sh.flags & USPosition ? " USPosition" : "", sh.flags & PPosition ? " PPosition" : "",
              sh.flags & USSize ? " USSize" : "", sh.flags & PSize ? " PSize" : "",
              sh.flags & PMinSize ? " PMinSize" : "", sh.flags & PMaxSize ? " PMaxSize" : "",
              sh.flags & PResizeInc ? " PResizeInc" : "", sh.flags & PAspect ? " PAspect" : "");
    if (sh.flags & (PMinSize | PMaxSize))
        live_add ("    min %dx%d, max %dx%d", sh.min_width, sh.min_height, sh.max_width, sh.max_height);
    if (sh.flags & PResizeInc)
        live_add ("    increments %dx%d, base %dx%d", sh.width_inc, sh.height_inc,
                  (sh.flags & PBaseSize) ? sh.base_width : 0, (sh.flags & PBaseSize) ? sh.base_height : 0);
    if (sh.flags & PAspect)
        live_add ("    aspect %d/%d to %d/%d", sh.min_aspect.x, sh.min_aspect.y, sh.max_aspect.x, sh.max_aspect.y);
    if (sh.flags & PWinGravity)
        live_add ("    gravity %d", sh.win_gravity);
}

static void
live_wm_hints (Window w)
{
    XWMHints *h = XGetWMHints (dpy, w);

    if (h == NULL) {
        live_add ("WM_HINTS: not set");
        return;
    }
    live_add ("WM_HINTS flags 0x%lx: input %s, initial state %s, urgency %s, group 0x%lx", h->flags,
              (h->flags & InputHint) ? (h->input ? "true" : "false") : "unset",
              (h->flags & StateHint) ? (h->initial_state == IconicState ? "iconic" : "normal") : "unset",
              (h->flags & XUrgencyHint) ? "set" : "not set", (h->flags & WindowGroupHint) ? h->window_group : 0UL);
    XFree (h);
}

static void
live_transient (Window w)
{
    Window parent;

    if (!XGetTransientForHint (dpy, w, &parent))
        live_add ("WM_TRANSIENT_FOR: not set");
    else if (parent == root)
        live_add ("WM_TRANSIENT_FOR: the root window");
    else {
        char name[32];

        live_add ("WM_TRANSIENT_FOR: %s", stacking_name (parent, name, sizeof name));
    }
}

static int
selection_owned (void)
{
    char name[16];

    snprintf (name, sizeof name, "WM_S%d", screen);
    return XGetSelectionOwner (dpy, XInternAtom (dpy, name, False)) != None;
}

static int check_manager_selection (void) { return selection_owned () ? 2 : 0; }

static void
live_builder (void)
{
    struct helper *h;
    char buf[300];
    Window w = last_built;

    live_add ("Type: %s", type_names[cfg.type]);
    live_add ("Decorations (_MOTIF_WM_HINTS): %s", decor_table[cfg.decor].name);
    live_add ("Transient for: %s", transient_names[cfg.transient]);
    live_add ("Initial _NET_WM_STATE: %s", state_table[cfg.state].name);
    live_add ("Size hints: %s", hints_names[cfg.hints]);
    live_add ("Input model: %s", input_names[cfg.input]);
    live_add ("Initial state: %s. Group leader: %s", initial_names[cfg.initial], group_names[cfg.group]);
    live_add ("Override-redirect: %s. Urgency hint: %s. Size: %s", cfg.override_redirect ? "yes" : "no",
              cfg.urgency ? "yes" : "no", size_names[cfg.size]);
    live_add ("Open built windows: %d. Target of the requests (key T): %s", n_built, target_name ());
    h = find_helper (w);
    if (h == NULL)
        return;
    live_add ("Latest built window %s (0x%lx):", h->name, (unsigned long)w);
    get_atoms_text (w, ATOM (NET_WM_STATE), "_NET_WM_STATE_", buf, sizeof buf);
    live_add ("    _NET_WM_STATE: %s", buf);
    live_longs (w, ATOM (NET_FRAME_EXTENTS), "    _NET_FRAME_EXTENTS: ", 0);
    live_wm_state (w, "    WM_STATE: ");
    live_transient (w);
}

/* Fill the live values of section S. */
static void
fill_live (int s)
{
    char buf[300];
    struct helper *h;
    int i;

    n_live = 0;
    switch (s) {
    case 0:
        live_builder ();
        break;
    case 1:
        live_add ("Last message: %s", last_moveresize);
        live_add ("Undecorated mode: %s", undecorated ? "on (_MOTIF_WM_HINTS decorations 0)" : "off");
        live_longs (mainw, ATOM (NET_FRAME_EXTENTS), "_NET_FRAME_EXTENTS: ", 0);
        live_atoms (mainw, ATOM (NET_WM_ALLOWED_ACTIONS), "_NET_WM_ALLOWED_ACTIONS: ", "_NET_WM_ACTION_");
        break;
    case 2:
        live_add ("Answer before map: %s", startup_extents);
        live_longs (mainw, ATOM (NET_FRAME_EXTENTS), "_NET_FRAME_EXTENTS now (left right top bottom): ", 0);
        live_add ("Undecorated mode: %s", undecorated ? "on" : "off");
        for (i = 0; i < 3; i++)
            if (probes[i].answer[0] != '\0')
                live_add ("Unmapped %s window: %s", probes[i].name, probes[i].answer);
        break;
    case 3:
        live_longs (mainw, ATOM (NET_WM_PID), "_NET_WM_PID: ", 0);
        live_text (mainw, XA_WM_CLIENT_MACHINE, "WM_CLIENT_MACHINE: ");
        live_add ("Pings answered: %lu (last ping time %lu)", pings_answered, (unsigned long)last_ping);
        live_add ("Close requests ignored after a hang: %lu", closes_ignored);
        live_text (mainw, ATOM (NET_WM_VISIBLE_NAME), "_NET_WM_VISIBLE_NAME: ");
        break;
    case 4: {
        XWMHints *hints = XGetWMHints (dpy, mainw);

        live_atoms (mainw, ATOM (NET_WM_STATE), "_NET_WM_STATE: ", "_NET_WM_STATE_");
        live_add ("WM_HINTS UrgencyHint: %s", hints != NULL && (hints->flags & XUrgencyHint) ? "set" : "not set");
        if (hints != NULL)
            XFree (hints);
        live_text (mainw, ATOM (NET_WM_VISIBLE_NAME), "_NET_WM_VISIBLE_NAME: ");
        break;
    }
    case 5:
        live_longs (mainw, ATOM (NET_WM_USER_TIME), "_NET_WM_USER_TIME of this window: ", 0);
        for (i = 0; i < MAX_HELPERS; i++) {
            h = &helpers[i];
            if (h->w == None || h->kind != H_USERTIME)
                continue;
            get_atoms_text (h->w, ATOM (NET_WM_STATE), "_NET_WM_STATE_", buf, sizeof buf);
            live_add ("%s: %s, X focus %s, _NET_WM_STATE %s", h->name, h->text[0], h->has_focus ? "yes" : "no",
                      buf);
        }
        break;
    case 6:
        live_atoms (mainw, ATOM (NET_WM_STATE), "_NET_WM_STATE: ", "_NET_WM_STATE_");
        live_atoms (mainw, ATOM (NET_WM_ALLOWED_ACTIONS), "_NET_WM_ALLOWED_ACTIONS: ", "_NET_WM_ACTION_");
        break;
    case 7:
        if (!have_sync) {
            live_add ("The server has no SYNC extension.");
            break;
        }
        h = find_helper_kind (H_SYNC, NULL);
        live_add ("Sync window: %s", h != NULL ? "open" : "not open");
        live_add ("Mode: %s. Sync protocol in WM_PROTOCOLS: %s", sync_mode_names[sync_mode],
                  sync_protocol ? "on" : "off");
        live_add ("Counter: 0x%lx", (unsigned long)sync_counter);
        live_add ("Requests: %lu. Answers: %lu. Last serial: %ld:%lu%s", sync_requests, sync_answers, sync_hi,
                  sync_lo, sync_waiting ? " (not answered)" : "");
        live_add ("Size: %d x %d", sync_w, sync_h);
        break;
    case 8: {
        unsigned long list[256];
        long n = get_longs (root, ATOM (NET_CLIENT_LIST_STACKING), list, 256), j;
        size_t len = 0;
        char line[600], name[32];

        line[0] = '\0';
        for (j = 0; j < n && j < 256; j++)
            len += (size_t)snprintf (line + len, len < sizeof line ? sizeof line - len : 0, "%s%s",
                                     j > 0 ? " < " : "", stacking_name ((Window)list[j], name, sizeof name));
        live_add ("_NET_CLIENT_LIST_STACKING, bottom to top:");
        live_add ("  %.90s", n < 0 ? "(not set)" : line);
        if (len > 90)
            live_add ("  %.90s", line + 90);
        live_add ("Open: %s %s %s", find_helper_kind (H_RESTACK, "A") ? "A" : "-",
                  find_helper_kind (H_RESTACK, "B") ? "B" : "-", find_helper_kind (H_RESTACK, "C") ? "C" : "-");
        break;
    }
    case 9:
        live_text (mainw, XA_WM_NAME, "WM_NAME: ");
        live_text (mainw, ATOM (NET_WM_NAME), "_NET_WM_NAME: ");
        live_text (mainw, XA_WM_ICON_NAME, "WM_ICON_NAME: ");
        live_text (mainw, ATOM (NET_WM_ICON_NAME), "_NET_WM_ICON_NAME: ");
        live_text (mainw, ATOM (NET_WM_VISIBLE_NAME), "_NET_WM_VISIBLE_NAME: ");
        live_text (mainw, ATOM (NET_WM_VISIBLE_ICON_NAME), "_NET_WM_VISIBLE_ICON_NAME: ");
        live_add ("_NET_WM_NAME of the check window: %s", wm_name (buf, sizeof buf));
        break;
    case 10:
        live_add ("_NET_WM_STATE_FOCUSED: %s", has_atom (mainw, ATOM (NET_WM_STATE), ATOM (NET_WM_STATE_FOCUSED))
                  ? "set" : "not set");
        live_add ("X focus (FocusIn and FocusOut): %s", have_xfocus ? "yes" : "no");
        live_atoms (mainw, ATOM (NET_WM_STATE), "_NET_WM_STATE: ", NULL);
        break;
    case 11: {
        char name[32];
        unsigned long v[4];
        long n;

        live_longs (root, ATOM (NET_NUMBER_OF_DESKTOPS), "_NET_NUMBER_OF_DESKTOPS: ", 0);
        live_longs (root, ATOM (NET_CURRENT_DESKTOP), "_NET_CURRENT_DESKTOP: ", 0);
        live_text (root, ATOM (NET_DESKTOP_NAMES), "_NET_DESKTOP_NAMES: ");
        live_longs (root, ATOM (NET_DESKTOP_GEOMETRY), "_NET_DESKTOP_GEOMETRY: ", 0);
        live_longs (root, ATOM (NET_DESKTOP_VIEWPORT), "_NET_DESKTOP_VIEWPORT: ", 0);
        live_longs (root, ATOM (NET_SHOWING_DESKTOP), "_NET_SHOWING_DESKTOP: ", 0);
        n = get_longs (root, ATOM (NET_WORKAREA), v, 4);
        if (n >= 4)
            live_add ("_NET_WORKAREA: %lu,%lu %lux%lu", v[0], v[1], v[2], v[3]);
        else
            live_add ("_NET_WORKAREA: not set");
        (void)name;
        break;
    }
    case 12:
        live_add ("Target of the requests (key T): %s", target_name ());
        live_longs (target_window (), ATOM (NET_WM_DESKTOP), "_NET_WM_DESKTOP: ", 1);
        live_atoms (target_window (), ATOM (NET_WM_STATE), "_NET_WM_STATE: ", "_NET_WM_STATE_");
        live_atoms (target_window (), ATOM (NET_WM_ALLOWED_ACTIONS), "_NET_WM_ALLOWED_ACTIONS: ", "_NET_WM_ACTION_");
        live_longs (root, ATOM (NET_CURRENT_DESKTOP), "_NET_CURRENT_DESKTOP: ", 0);
        break;
    case 13:
    case 14:
        live_add ("Target of the requests (key T): %s", target_name ());
        live_atoms (target_window (), ATOM (NET_WM_STATE), "_NET_WM_STATE: ", "_NET_WM_STATE_");
        live_atoms (target_window (), ATOM (NET_WM_ALLOWED_ACTIONS), "_NET_WM_ALLOWED_ACTIONS: ", "_NET_WM_ACTION_");
        live_wm_state (target_window (), "WM_STATE: ");
        live_longs (target_window (), ATOM (NET_FRAME_EXTENTS), "_NET_FRAME_EXTENTS: ", 0);
        live_geometry (target_window (), "Geometry: ");
        break;
    case 15:
        live_add ("Target of the requests (key T): %s", target_name ());
        live_normal_hints (target_window ());
        live_wm_hints (target_window ());
        live_atoms (target_window (), ATOM (WM_PROTOCOLS), "WM_PROTOCOLS: ", NULL);
        live_wm_state (target_window (), "WM_STATE: ");
        live_transient (target_window ());
        live_text (target_window (), XA_WM_CLASS, "WM_CLASS: ");
        live_text (target_window (), XA_WM_CLIENT_MACHINE, "WM_CLIENT_MACHINE: ");
        live_text (target_window (), XA_WM_COMMAND, "WM_COMMAND: ");
        live_geometry (target_window (), "Geometry: ");
        break;
    case 16: {
        unsigned long v[4];
        long n = get_longs (root, ATOM (NET_WORKAREA), v, 4);

        if (n >= 4)
            live_add ("_NET_WORKAREA: %lu,%lu %lux%lu", v[0], v[1], v[2], v[3]);
        else
            live_add ("_NET_WORKAREA: not set");
        live_add ("Screen: %dx%d", DisplayWidth (dpy, screen), DisplayHeight (dpy, screen));
        for (i = 0; i < MAX_HELPERS; i++) {
            h = &helpers[i];
            if (h->w == None || strncmp (h->name, "Dock", 4) != 0)
                continue;
            live_add ("%s is open", h->name);
            live_longs (h->w, ATOM (NET_WM_STRUT), "    _NET_WM_STRUT (left right top bottom): ", 0);
            live_longs (h->w, ATOM (NET_WM_STRUT_PARTIAL), "    _NET_WM_STRUT_PARTIAL: ", 0);
        }
        live_geometry (mainw, "Main window: ");
        break;
    }
    case 17:
        live_add ("Target of the requests (key T): %s", target_name ());
        live_longs (target_window (), ATOM (NET_WM_WINDOW_OPACITY), "_NET_WM_WINDOW_OPACITY: ", 1);
        live_longs (target_window (), ATOM (NET_WM_BYPASS_COMPOSITOR), "_NET_WM_BYPASS_COMPOSITOR: ", 0);
        live_longs (target_window (), ATOM (NET_WM_OPAQUE_REGION), "_NET_WM_OPAQUE_REGION: ", 0);
        break;
    case 18: {
        unsigned long icon_head[2];

        live_add ("Target of the requests (key T): %s", target_name ());
        live_window_ids (root, ATOM (NET_CLIENT_LIST), "_NET_CLIENT_LIST: ");
        live_window_ids (root, ATOM (NET_ACTIVE_WINDOW), "_NET_ACTIVE_WINDOW: ");
        live_geometry (target_window (), "Geometry: ");
        live_add ("_NET_WM_ICON of the target: %s",
                  get_longs (target_window (), ATOM (NET_WM_ICON), icon_head, 2) > 0 ? "set" : "not set");
        live_add ("Last user time of the demo: %lu", (unsigned long)last_user_time);
        break;
    }
    case 19: {
        char name[16];
        Window owner;
        Atom sel;

        snprintf (name, sizeof name, "WM_S%d", screen);
        sel = XInternAtom (dpy, name, False);
        owner = XGetSelectionOwner (dpy, sel);
        if (owner == None) {
            live_add ("%s: no owner", name);
        } else {
            live_add ("%s owner: 0x%lx", name, (unsigned long)owner);
            live_text (owner, ATOM (NET_WM_NAME), "    _NET_WM_NAME of the owner: ");
        }
        live_add ("_NET_WM_NAME of the check window: %s", wm_name (buf, sizeof buf));
        break;
    }
    }
}

static void
ensure_back_buffer (void)
{
    if (back != None && back_w == win_w && back_h == win_h)
        return;
    if (back != None)
        XFreePixmap (dpy, back);
    back = XCreatePixmap (dpy, mainw, (unsigned)win_w, (unsigned)win_h,
                          (unsigned)DefaultDepth (dpy, screen));
    back_w = win_w;
    back_h = win_h;
}

static void
draw_main (void)
{
    const struct section *sec = &sections[current];
    int focused = has_atom (mainw, ATOM (NET_WM_STATE), ATOM (NET_WM_STATE_FOCUSED));
    unsigned long strip_bg = focused ? px_blue : px_light, strip_fg = focused ? px_white : px_dark;
    char buf[300];
    int i, x, y;

    ensure_back_buffer ();
    read_supported ();

    XSetForeground (dpy, gc, px_white);
    XFillRectangle (dpy, back, gc, 0, 0, (unsigned)win_w, (unsigned)win_h);

    /* The client title strip, in the look that _NET_WM_STATE_FOCUSED asks for */
    XSetForeground (dpy, gc, strip_bg);
    XFillRectangle (dpy, back, gc, 0, 0, (unsigned)win_w, STRIP_H);
    snprintf (buf, sizeof buf, "%s  -  drag this strip to move the window", title);
    draw_string (back, bold, strip_fg, CORNER + 8, 22, buf);
    snprintf (buf, sizeof buf, "%s", focused ? "FOCUSED" : "not focused");
    draw_string (back, bold, strip_fg, win_w - CORNER - 8 - text_width (bold, buf), 22, buf);

    /* The resize grips: dark corner squares and a gray edge */
    XSetForeground (dpy, gc, px_gray);
    XFillRectangle (dpy, back, gc, 0, STRIP_H, EDGE, (unsigned)(win_h - STRIP_H));
    XFillRectangle (dpy, back, gc, win_w - EDGE, STRIP_H, EDGE, (unsigned)(win_h - STRIP_H));
    XFillRectangle (dpy, back, gc, 0, win_h - EDGE, (unsigned)win_w, EDGE);
    XSetForeground (dpy, gc, px_dark);
    XFillRectangle (dpy, back, gc, 0, 0, CORNER, CORNER);
    XFillRectangle (dpy, back, gc, win_w - CORNER, 0, CORNER, CORNER);
    XFillRectangle (dpy, back, gc, 0, win_h - CORNER, CORNER, CORNER);
    XFillRectangle (dpy, back, gc, win_w - CORNER, win_h - CORNER, CORNER, CORNER);

    /* The section list */
    draw_string (back, bold, px_black, LIST_X, TOP + 14, "Sections");
    for (i = 0; i < N_SECTIONS; i++) {
        static const char *marks[] = { "unsupported", "partial", "supported", "unchecked" };
        static unsigned long *mark_colors[] = { &px_red, &px_orange, &px_green, &px_dark };
        int support = section_support (i);

        y = TOP + 22 + i * LIST_ROW;
        list_rects[i].x = LIST_X - 4;
        list_rects[i].y = (short)y;
        list_rects[i].width = PANE_X - LIST_X - 20;
        list_rects[i].height = LIST_ROW - 1;
        if (i == current) {
            XSetForeground (dpy, gc, px_select);
            XFillRectangles (dpy, back, gc, &list_rects[i], 1);
        }
        snprintf (buf, sizeof buf, "%2d %s", i + 1, sections[i].name);
        draw_string (back, i == current ? bold : font, px_black, LIST_X, y + 14, buf);
        draw_string (back, bold, *mark_colors[support], PANE_X - 20 - text_width (bold, marks[support]), y + 14,
                     marks[support]);
    }

    y = TOP + 22 + N_SECTIONS * LIST_ROW + 18;
    draw_string (back, font, px_black, LIST_X, y, "1-9, 0, Up, Down or a click pick a");
    draw_string (back, font, px_black, LIST_X, y + line_h, "section. a, b, c... run an action.");
    draw_string (back, font, px_black, LIST_X, y + 2 * line_h, "T: target of the requests.");
    draw_string (back, font, px_black, LIST_X, y + 3 * line_h, "P prints the live values. Q quits.");
    y += 4 * line_h + 8;
    snprintf (buf, sizeof buf, "Target: %s", target_name ());
    draw_string (back, bold, px_black, LIST_X, y, buf);
    y += line_h + 8;
    draw_string (back, font, px_black, LIST_X, y, "supported: _NET_SUPPORTED lists all");
    draw_string (back, font, px_black, LIST_X, y + line_h, "the atoms of the section, unsupported:");
    draw_string (back, font, px_black, LIST_X, y + 2 * line_h, "none, partial: some, unchecked: the");
    draw_string (back, font, px_black, LIST_X, y + 3 * line_h, "section has no atom to check.");
    y += 4 * line_h + 8;
    draw_string (back, bold, px_black, LIST_X, y, "Window manager:");
    draw_string (back, font, px_black, LIST_X, y + line_h, wm_name (buf, sizeof buf));
    snprintf (buf, sizeof buf, "_NET_SUPPORTED: %d atoms", n_supported);
    draw_string (back, font, px_black, LIST_X, y + 2 * line_h, buf);
    snprintf (buf, sizeof buf, "SYNC extension: %s", have_sync ? "yes" : "no");
    draw_string (back, font, px_black, LIST_X, y + 3 * line_h, buf);

    XSetForeground (dpy, gc, px_light);
    XDrawLine (dpy, back, gc, PANE_X - 12, TOP, PANE_X - 12, win_h - STATUS_H - 8);

    /* The current section: title, buttons, help, live values */
    draw_string (back, bold, px_black, PANE_X, TOP + 14, sec->title);
    x = PANE_X;
    y = TOP + 28;
    n_button_rects = 0;
    for (i = 0; i < 14 && sec->actions[i].key != 0; i++) {
        int w;

        snprintf (buf, sizeof buf, "%c  %s", sec->actions[i].key, sec->actions[i].label);
        w = text_width (font, buf) + 16;
        if (x + w > win_w - 16) {
            x = PANE_X;
            y += 28;
        }
        button_rects[i].x = (short)x;
        button_rects[i].y = (short)y;
        button_rects[i].width = (unsigned short)w;
        button_rects[i].height = 22;
        {
            int shaded = sec->actions[i].needs != 0 && !is_supported (atoms[sec->actions[i].needs - 1]);

            XSetForeground (dpy, gc, shaded ? px_light : px_select);
            XFillRectangles (dpy, back, gc, &button_rects[i], 1);
            XSetForeground (dpy, gc, shaded ? px_gray : px_dark);
            XDrawRectangle (dpy, back, gc, x, y, (unsigned)w, 22);
            draw_string (back, font, shaded ? px_dim : px_black, x + 8, y + 16, buf);
        }
        x += w + 10;
        n_button_rects++;
    }
    y += 22 + 24;

    draw_string (back, bold, px_black, PANE_X, y, "What to look for:");
    y += line_h + 2;
    for (i = 0; sec->help[i] != NULL; i++, y += line_h)
        draw_string (back, font, px_black, PANE_X, y, sec->help[i]);
    y += 12;

    draw_string (back, bold, px_black, PANE_X, y, "Live values:");
    y += line_h + 2;
    fill_live (current);
    for (i = 0; i < n_live && y < win_h - STATUS_H - 3 * line_h; i++, y += line_h)
        draw_string (back, font, px_blue, PANE_X, y, live[i]);
    y += 10;

    /* The atoms of the section that the window manager lists */
    if (sec->atoms[0] >= 0) {
        size_t len = 0, start = 0;
        char list[1600];

        list[0] = '\0';
        for (i = 0; sec->atoms[i] >= 0; i++)
            len += (size_t)snprintf (list + len, sizeof list - len, "%s%s %s", i > 0 ? ", " : "",
                                     atom_names[sec->atoms[i]], is_supported (atoms[sec->atoms[i]]) ? "yes" : "NO");
        if (len >= sizeof list)
            len = sizeof list - 1;
        draw_string (back, bold, px_black, PANE_X, y, "In _NET_SUPPORTED:");
        y += line_h;
        while (start < len && y < win_h - STATUS_H - 2 * line_h) {
            size_t cut = len;

            if (len - start > 100) {
                cut = start + 100;
                while (cut > start && list[cut] != ',')
                    cut--;
                if (cut == start)
                    cut = start + 100;
            }
            {
                char saved = list[cut];

                list[cut] = '\0';
                draw_string (back, font, px_black, PANE_X, y, list + start);
                list[cut] = saved;
            }
            start = cut;
            while (start < len && (list[start] == ',' || list[start] == ' '))
                start++;
            y += line_h;
        }
    }

    /* The status line */
    XSetForeground (dpy, gc, px_light);
    XFillRectangle (dpy, back, gc, EDGE, win_h - STATUS_H - EDGE, (unsigned)(win_w - 2 * EDGE), STATUS_H);
    draw_string (back, font, px_black, LIST_X, win_h - EDGE - 7, status);

    XCopyArea (dpy, back, mainw, gc, 0, 0, (unsigned)win_w, (unsigned)win_h, 0, 0);
}

/* The grips and the strip */

static void
layout_grips (void)
{
    int w = win_w, h = win_h;
    XRectangle r[9] = {
        { 0, 0, CORNER, CORNER },
        { CORNER, 0, (unsigned short)(w - 2 * CORNER), EDGE },
        { (short)(w - CORNER), 0, CORNER, CORNER },
        { (short)(w - EDGE), CORNER, EDGE, (unsigned short)(h - 2 * CORNER) },
        { (short)(w - CORNER), (short)(h - CORNER), CORNER, CORNER },
        { CORNER, (short)(h - EDGE), (unsigned short)(w - 2 * CORNER), EDGE },
        { 0, (short)(h - CORNER), CORNER, CORNER },
        { 0, CORNER, EDGE, (unsigned short)(h - 2 * CORNER) },
        { CORNER, EDGE, (unsigned short)(w - 2 * CORNER), STRIP_H - EDGE },
    };
    int i;

    for (i = 0; i < 9; i++)
        XMoveResizeWindow (dpy, grips[i].w, r[i].x, r[i].y, r[i].width, r[i].height);
}

static void
make_grips (void)
{
    static const unsigned int shapes[9] = {
        XC_top_left_corner, XC_top_side, XC_top_right_corner, XC_right_side, XC_bottom_right_corner,
        XC_bottom_side, XC_bottom_left_corner, XC_left_side, XC_fleur
    };
    XSetWindowAttributes a;
    int i;

    for (i = 0; i < 9; i++) {
        a.cursor = XCreateFontCursor (dpy, shapes[i]);
        a.event_mask = ButtonPressMask | ButtonReleaseMask;
        grips[i].dir = i;
        grips[i].w = XCreateWindow (dpy, mainw, 0, 0, 10, 10, 0, 0, InputOnly, CopyFromParent,
                                    CWCursor | CWEventMask, &a);
    }
    layout_grips ();
}

static void
note_user_time (Window w, Time t)
{
    if (w == mainw)
        last_user_time = t;
    set_cardinal (w, ATOM (NET_WM_USER_TIME), (unsigned long)t);
}

/* A button 1 press on a grip: release the implicit grab and let quartz-wm run the drag, as GTK does. */
static void
start_moveresize (struct grip *g, XButtonEvent *be)
{
    XUngrabPointer (dpy, be->time);
    send_wm_message (mainw, ATOM (NET_WM_MOVERESIZE), be->x_root, be->y_root, g->dir, (long)be->button, 1);
    snprintf (last_moveresize, sizeof last_moveresize, "direction %d (%s) at %d,%d, button %u, time %lu", g->dir,
              mr_names[g->dir], be->x_root, be->y_root, be->button, (unsigned long)be->time);
    set_status ("Sent _NET_WM_MOVERESIZE %s.", mr_names[g->dir]);
}

/* Actions */

static void
act_undecorated (Time t)
{
    (void)t;
    undecorated = !undecorated;
    if (undecorated) {
        /* flags MWM_HINTS_DECORATIONS, functions 0, decorations 0 */
        long hints[5] = { 2, 0, 0, 0, 0 };

        XChangeProperty (dpy, mainw, ATOM (MOTIF_WM_HINTS), ATOM (MOTIF_WM_HINTS), 32, PropModeReplace,
                         (unsigned char *)hints, 5);
        set_status ("Set _MOTIF_WM_HINTS with no decorations. Use the strip and the grips to move and resize.");
    } else {
        XDeleteProperty (dpy, mainw, ATOM (MOTIF_WM_HINTS));
        set_status ("Deleted _MOTIF_WM_HINTS. The quartz-wm title bar comes back.");
    }
}

static void
act_probes (Time t)
{
    int i;

    (void)t;
    for (i = 0; i < 3; i++) {
        struct probe *p = &probes[i];

        if (p->w != None)
            XDestroyWindow (dpy, p->w);
        p->w = XCreateSimpleWindow (dpy, root, 0, 0, 200, 100, 0, px_black, px_white);
        XSelectInput (dpy, p->w, PropertyChangeMask);
        if (i == 1) {
            Atom type = ATOM (NET_WM_WINDOW_TYPE_UTILITY);

            XChangeProperty (dpy, p->w, ATOM (NET_WM_WINDOW_TYPE), XA_ATOM, 32, PropModeReplace,
                             (unsigned char *)&type, 1);
        } else if (i == 2) {
            long hints[5] = { 2, 0, 0, 0, 0 };

            XChangeProperty (dpy, p->w, ATOM (MOTIF_WM_HINTS), ATOM (MOTIF_WM_HINTS), 32, PropModeReplace,
                             (unsigned char *)hints, 5);
        }
        snprintf (p->answer, sizeof p->answer, "waiting");
        p->sent = now ();
        send_wm_message (p->w, ATOM (NET_REQUEST_FRAME_EXTENTS), 0, 0, 0, 0, 0);
    }
    cancel_timers (T_PROBES);
    add_timer (2.0, T_PROBES, 0, 0);
    set_status ("Sent _NET_REQUEST_FRAME_EXTENTS for three unmapped windows.");
}

static void
probe_answer (struct probe *p)
{
    unsigned long v[4];

    if (get_longs (p->w, ATOM (NET_FRAME_EXTENTS), v, 4) == 4)
        snprintf (p->answer, sizeof p->answer, "%lu %lu %lu %lu (after %.0f ms)", v[0], v[1], v[2], v[3],
                  (now () - p->sent) * 1000);
    else
        snprintf (p->answer, sizeof p->answer, "bad value");
    printf ("ewmh-demo: frame extents of the unmapped %s window: %s\n", p->name, p->answer);
    XDestroyWindow (dpy, p->w);
    p->w = None;
    dirty = 1;
}

static void
act_hang (Time t)
{
    unsigned int left = 20;
    int n, i;

    (void)t;
    set_status ("Hang: no events for 20 seconds. Close this window from its title bar now.");
    draw_main ();
    XSync (dpy, False);
    while (left > 0)
        left = sleep (left);

    /* Handle what came during the hang. Answer the pings late, but ignore the close requests. XSync reads all the
     * events that the server sent before its reply into the queue.
     */
    XSync (dpy, False);
    n = XEventsQueued (dpy, QueuedAlready);
    hang_drain = 1;
    for (i = 0; i < n && running; i++) {
        XEvent e;

        XNextEvent (dpy, &e);
        handle_event (&e);
    }
    hang_drain = 0;
    set_status ("The hang ended. The demo answered the pings that came during the hang.");
}

static void
act_attention (Time t)
{
    (void)t;
    cancel_timers (T_ATTENTION);
    add_timer (5.0, T_ATTENTION, 0, 0);
    set_status ("In 5 seconds the demo adds _NET_WM_STATE_DEMANDS_ATTENTION. Switch to another app now.");
}

static void
act_urgency (Time t)
{
    (void)t;
    cancel_timers (T_URGENCY);
    add_timer (5.0, T_URGENCY, 0, 0);
    set_status ("In 5 seconds the demo sets UrgencyHint in WM_HINTS. Switch to another app now.");
}

static void
set_urgency (int on)
{
    XWMHints *hints = XGetWMHints (dpy, mainw);

    if (hints == NULL) {
        hints = XAllocWMHints ();
        if (hints == NULL)
            return;
        hints->flags = InputHint;
        hints->input = True;
    }
    if (on)
        hints->flags |= XUrgencyHint;
    else
        hints->flags &= ~XUrgencyHint;
    XSetWMHints (dpy, mainw, hints);
    XFree (hints);
}

static void
act_clear_attention (Time t)
{
    (void)t;
    cancel_timers (T_ATTENTION);
    cancel_timers (T_URGENCY);
    request_state (mainw, 0, ATOM (NET_WM_STATE_DEMANDS_ATTENTION));
    set_urgency (0);
    set_status ("Removed _NET_WM_STATE_DEMANDS_ATTENTION and cleared UrgencyHint.");
}

enum { UT_FRESH, UT_OLD, UT_ZERO, UT_NONE };

static void
schedule_usertime (Time t, int kind)
{
    static const char *what[] = { "a fresh time", "an old time", "time 0", "no time" };

    add_timer (3.0, T_NEW_WINDOW, kind, (unsigned long)t);
    set_status ("In 3 seconds a new window opens with %s. Do not click or type until then.", what[kind]);
}

static void act_ut_fresh (Time t) { schedule_usertime (t, UT_FRESH); }
static void act_ut_old (Time t) { schedule_usertime (t, UT_OLD); }
static void act_ut_zero (Time t) { schedule_usertime (t, UT_ZERO); }
static void act_ut_none (Time t) { schedule_usertime (t, UT_NONE); }

static void
open_usertime_window (int kind, Time click)
{
    static const char *what[] = { "fresh", "old", "zero", "none" };
    static const char *expect[] = {
        "Expect: this window has the focus.",
        "Expect: no focus, and (Needs Attention).",
        "Expect: no focus and no mark.",
        "Expect: this window has the focus.",
    };
    unsigned long value = 0;
    char name[24], wtitle[80];
    struct helper *h;
    int k = n_usertime++ % 6;

    if (kind == UT_FRESH)
        value = click;
    else if (kind == UT_OLD)
        value = click > 60000 ? click - 60000 : 1;
    snprintf (name, sizeof name, "UT%d", n_usertime);
    snprintf (wtitle, sizeof wtitle, "User time test %d (%s)", n_usertime, what[kind]);
    h = make_helper (H_USERTIME, name, wtitle, 160 + 40 * k, 160 + 40 * k, 420, 150, px_white);
    if (h == NULL)
        return;
    if (kind == UT_NONE)
        snprintf (h->text[0], sizeof h->text[0], "_NET_WM_USER_TIME: not set");
    else
        snprintf (h->text[0], sizeof h->text[0], "_NET_WM_USER_TIME: %lu (%s)", value, what[kind]);
    snprintf (h->text[1], sizeof h->text[1], "The click on the button was at %lu.", (unsigned long)click);
    snprintf (h->text[2], sizeof h->text[2], "%s", expect[kind]);
    snprintf (h->text[3], sizeof h->text[3], "Close this window, or press [e] in the demo.");
    if (kind != UT_NONE)
        set_cardinal (h->w, ATOM (NET_WM_USER_TIME), value);
    XMapWindow (dpy, h->w);
    set_status ("Opened %s with %s.", wtitle, h->text[0]);
}

static void
act_ut_close (Time t)
{
    int i;

    (void)t;
    cancel_timers (T_NEW_WINDOW);
    for (i = 0; i < MAX_HELPERS; i++)
        if (helpers[i].w != None && helpers[i].kind == H_USERTIME)
            close_helper (&helpers[i]);
    set_status ("Closed the user time test windows.");
}

static void
act_above (Time t)
{
    (void)t;
    request_state (mainw, 2, ATOM (NET_WM_STATE_ABOVE));
    set_status ("Asked quartz-wm to toggle _NET_WM_STATE_ABOVE.");
}

static void
act_below (Time t)
{
    (void)t;
    request_state (mainw, 2, ATOM (NET_WM_STATE_BELOW));
    set_status ("Asked quartz-wm to toggle _NET_WM_STATE_BELOW.");
}

static void
act_plain (Time t)
{
    struct helper *h;

    (void)t;
    h = make_helper (H_PLAIN, "plain", "Plain window", 220, 220, 420, 160, px_white);
    if (h == NULL)
        return;
    snprintf (h->text[0], sizeof h->text[0], "A normal window with no layer state.");
    snprintf (h->text[1], sizeof h->text[1], "Click it and the demo window in turn.");
    XMapWindow (dpy, h->w);
    set_status ("Opened a plain window.");
}

static void
act_sync_open (Time t)
{
    struct helper *h;

    (void)t;
    if (!have_sync) {
        set_status ("The server has no SYNC extension.");
        return;
    }
    if (find_helper_kind (H_SYNC, NULL) != NULL) {
        set_status ("The sync window is already open.");
        return;
    }
    sync_w = 420;
    sync_h = 320;
    h = make_helper (H_SYNC, "sync", "Sync resize test", 200, 200, sync_w, sync_h, px_white);
    if (h == NULL)
        return;
    /* No background: the demo draws all of the window, and a slow redraw leaves the old pixels or the gaps. */
    XSetWindowBackgroundPixmap (dpy, h->w, None);
    set_cardinal (h->w, ATOM (NET_WM_SYNC_REQUEST_COUNTER), (unsigned long)sync_counter);
    XMapWindow (dpy, h->w);
    set_status ("Opened the sync window. Resize it by a corner of its frame.");
}

static void
act_sync_mode (Time t)
{
    (void)t;
    sync_mode = (sync_mode + 1) % 3;
    if (sync_mode != SYNC_NEVER && sync_waiting) {
        /* A late answer: quartz-wm waits for this window again after it. */
        draw_sync ();
        sync_answer ();
    }
    draw_sync ();
    set_status ("Sync mode: %s.", sync_mode_names[sync_mode]);
}

static void
act_sync_protocol (Time t)
{
    struct helper *h = find_helper_kind (H_SYNC, NULL);

    (void)t;
    sync_protocol = !sync_protocol;
    if (h != NULL)
        set_protocols (h->w, sync_protocol);
    draw_sync ();
    set_status ("_NET_WM_SYNC_REQUEST is %s WM_PROTOCOLS of the sync window.", sync_protocol ? "in" : "not in");
}

static void
act_restack_open (Time t)
{
    static const char *names[] = { "A", "B", "C" };
    int i;

    (void)t;
    for (i = 0; i < 3; i++) {
        struct helper *h = find_helper_kind (H_RESTACK, names[i]);
        char wtitle[40];

        if (h != NULL)
            continue;
        snprintf (wtitle, sizeof wtitle, "Restack %s", names[i]);
        h = make_helper (H_RESTACK, names[i], wtitle, 120 + i * 120, 140 + i * 90, 320, 220, px_helper[i]);
        if (h == NULL)
            return;
        snprintf (h->text[0], sizeof h->text[0], "Window %s", names[i]);
        snprintf (h->text[1], sizeof h->text[1], "The demo restacks it with");
        snprintf (h->text[2], sizeof h->text[2], "_NET_RESTACK_WINDOW.");
        XMapWindow (dpy, h->w);
    }
    set_status ("Opened A, B and C.");
}

static void
restack (const char *name, const char *sibling, int mode)
{
    static const char *modes[] = { "Above", "Below", "TopIf", "BottomIf", "Opposite" };
    struct helper *h = find_helper_kind (H_RESTACK, name);
    struct helper *s = sibling != NULL ? find_helper_kind (H_RESTACK, sibling) : NULL;

    if (h == NULL || (sibling != NULL && s == NULL)) {
        set_status ("Open A, B and C first ([a]).");
        return;
    }
    send_wm_message (h->w, ATOM (NET_RESTACK_WINDOW), 2, s != NULL ? (long)s->w : 0, mode, 0, 0);
    if (s != NULL)
        set_status ("Sent _NET_RESTACK_WINDOW: %s %s %s, source 2.", name, modes[mode], sibling);
    else
        set_status ("Sent _NET_RESTACK_WINDOW: %s %s, no sibling, source 2.", name, modes[mode]);
}

static void act_a_above_b (Time t) { (void)t; restack ("A", "B", Above); }
static void act_a_below_b (Time t) { (void)t; restack ("A", "B", Below); }
static void act_c_below_a (Time t) { (void)t; restack ("C", "A", Below); }
static void act_b_topif (Time t) { (void)t; restack ("B", NULL, TopIf); }
static void act_b_bottomif (Time t) { (void)t; restack ("B", NULL, BottomIf); }
static void act_b_opposite (Time t) { (void)t; restack ("B", NULL, Opposite); }

static void
set_icon_name (void)
{
    if (icon_name_on) {
        const char *s = "Demo icon name";

        XSetIconName (dpy, mainw, s);
        set_utf8 (mainw, ATOM (NET_WM_ICON_NAME), s);
    } else {
        XDeleteProperty (dpy, mainw, XA_WM_ICON_NAME);
        XDeleteProperty (dpy, mainw, ATOM (NET_WM_ICON_NAME));
    }
}

static void
act_icon_name (Time t)
{
    (void)t;
    icon_name_on = !icon_name_on;
    set_icon_name ();
    set_status (icon_name_on ? "Set the icon name." : "Deleted the icon name.");
}

static void
set_title (void)
{
    if (title_serial == 0)
        snprintf (title, sizeof title, "EWMH demo");
    else
        snprintf (title, sizeof title, "EWMH demo, title %d", title_serial);
    XStoreName (dpy, mainw, title);
    set_utf8 (mainw, ATOM (NET_WM_NAME), title);
}

static void
act_title (Time t)
{
    (void)t;
    title_serial++;
    set_title ();
    set_status ("Changed the title to \"%s\".", title);
}

static void
act_unfocus (Time t)
{
    (void)t;
    request_state (mainw, 0, ATOM (NET_WM_STATE_FOCUSED));
    set_status ("Asked quartz-wm to remove _NET_WM_STATE_FOCUSED. The state stays.");
}

static void
set_window_type (void)
{
    Atom type = ATOM (NET_WM_WINDOW_TYPE_NORMAL);

    XChangeProperty (dpy, mainw, ATOM (NET_WM_WINDOW_TYPE), XA_ATOM, 32, PropModeReplace, (unsigned char *)&type, 1);
}

/* Sections 1 and 12 to 20 */

static void
set_type_property (Window w, int type)
{
    Atom list[2];
    int n = 0;
    char name[80];

    if (type <= 0)
        return;
    if (type == 15) {
        list[n++] = XInternAtom (dpy, "_NET_WM_WINDOW_TYPE_XQUARTZ_UNKNOWN", False);
    } else if (type == 16) {
        list[n++] = ATOM (NET_WM_WINDOW_TYPE_DIALOG);
        list[n++] = ATOM (NET_WM_WINDOW_TYPE_NORMAL);
    } else {
        snprintf (name, sizeof name, "_NET_WM_WINDOW_TYPE_%s", type_names[type]);
        list[n++] = XInternAtom (dpy, name, False);
    }
    XChangeProperty (dpy, w, ATOM (NET_WM_WINDOW_TYPE), XA_ATOM, 32, PropModeReplace, (unsigned char *)list, n);
}

static void
set_motif (Window w, int decor)
{
    long hints[5];

    if (decor <= 0)
        return;
    hints[0] = decor_table[decor].flags;
    hints[1] = decor_table[decor].functions;
    hints[2] = decor_table[decor].decorations;
    hints[3] = 0;
    hints[4] = 0;
    XChangeProperty (dpy, w, ATOM (MOTIF_WM_HINTS), ATOM (MOTIF_WM_HINTS), 32, PropModeReplace,
                     (unsigned char *)hints, 5);
}

static void
set_state_property (Window w, int state)
{
    Atom list[3];
    int n = 0, i;

    for (i = 0; i < 3 && state_table[state].atoms[i] != NULL; i++)
        list[n++] = XInternAtom (dpy, state_table[state].atoms[i], False);
    if (n > 0)
        XChangeProperty (dpy, w, ATOM (NET_WM_STATE), XA_ATOM, 32, PropModeReplace, (unsigned char *)list, n);
}

static void
set_size_hints (Window w, int hints, int x, int y, int width, int height)
{
    XSizeHints sh;

    memset (&sh, 0, sizeof sh);
    sh.flags = PSize | PMinSize;
    sh.x = x;
    sh.y = y;
    sh.width = width;
    sh.height = height;
    sh.min_width = 120;
    sh.min_height = 80;
    switch (hints) {
    case 1:
        sh.flags |= PMaxSize;
        sh.min_width = sh.max_width = width;
        sh.min_height = sh.max_height = height;
        break;
    case 2:
        sh.min_width = 300;
        sh.min_height = 200;
        break;
    case 3:
        sh.flags |= PMaxSize;
        sh.max_width = 500;
        sh.max_height = 400;
        break;
    case 4:
        sh.flags |= PResizeInc | PBaseSize;
        sh.width_inc = sh.height_inc = 20;
        sh.base_width = sh.base_height = 40;
        break;
    case 5:
        sh.flags |= PAspect;
        sh.min_aspect.x = sh.max_aspect.x = 2;
        sh.min_aspect.y = sh.max_aspect.y = 1;
        break;
    case 6:
        sh.flags |= PMaxSize | PWinGravity;
        sh.max_width = 800;
        sh.max_height = 600;
        sh.win_gravity = SouthEastGravity;
        break;
    case 7:
        sh.flags |= USPosition;
        break;
    case 8:
        sh.flags |= PPosition;
        break;
    }
    XSetWMNormalHints (dpy, w, &sh);
}

/* Create and map a window of the configuration C. The window has the properties set before the map. */
static struct helper *
create_built (const struct build_cfg *c)
{
    struct helper *h = NULL;
    XWMHints *wh;
    XSetWindowAttributes a;
    Atom protocols[3];
    int i, n = 0, width, height, x, y;
    char title_buf[48];

    for (i = 0; i < MAX_HELPERS; i++) {
        if (helpers[i].w == None) {
            h = &helpers[i];
            break;
        }
    }
    if (h == NULL) {
        set_status ("Too many open windows. Close some first.");
        return NULL;
    }
    memset (h, 0, sizeof *h);
    h->kind = H_BUILT;
    n_built++;
    snprintf (h->name, sizeof h->name, "Built %d", n_built);
    width = c->geom[2] > 0 ? c->geom[2] : size_table[c->size][0];
    height = c->geom[2] > 0 ? c->geom[3] : size_table[c->size][1];
    /* Open the window over the main window: the window may be on another monitor than the origin of the screen, and
     * quartz-wm does not move an override-redirect window.
     */
    {
        Window child;
        int mx = 0, my = 0;

        XTranslateCoordinates (dpy, mainw, root, 0, 0, &mx, &my, &child);
        x = c->geom[2] > 0 ? c->geom[0] : mx + 60 + (n_built % 8) * 36;
        y = c->geom[2] > 0 ? c->geom[1] : my + 80 + (n_built % 8) * 30;
    }

    h->w = XCreateSimpleWindow (dpy, root, x, y, (unsigned)width, (unsigned)height, 0, px_black,
                                px_helper[n_built % 3]);
    if (c->override_redirect) {
        a.override_redirect = True;
        XChangeWindowAttributes (dpy, h->w, CWOverrideRedirect, &a);
    }
    snprintf (title_buf, sizeof title_buf, "%s (%s)", h->name, type_names[c->type]);
    set_common_properties (h->w, title_buf, x, y, width, height, 120, 80, 0, NULL, 0);
    set_size_hints (h->w, c->hints, x, y, width, height);

    protocols[n++] = ATOM (WM_DELETE_WINDOW);
    protocols[n++] = ATOM (NET_WM_PING);
    if (c->input == 1 || c->input == 2)
        protocols[n++] = ATOM (WM_TAKE_FOCUS);
    XSetWMProtocols (dpy, h->w, protocols, n);

    wh = XAllocWMHints ();
    wh->flags = InputHint | StateHint;
    wh->input = (c->input == 0 || c->input == 1) ? True : False;
    wh->initial_state = c->initial == 1 ? IconicState : NormalState;
    if (c->urgency)
        wh->flags |= XUrgencyHint;
    if (c->group != 0) {
        wh->flags |= WindowGroupHint;
        wh->window_group = c->group == 1 ? mainw : h->w;
    }
    XSetWMHints (dpy, h->w, wh);
    XFree (wh);

    set_type_property (h->w, c->type);
    set_motif (h->w, c->decor);
    set_state_property (h->w, c->state);
    switch (c->transient) {
    case 1:
        XSetTransientForHint (dpy, h->w, mainw);
        break;
    case 2:
        XSetTransientForHint (dpy, h->w, find_helper (last_built) != NULL ? last_built : mainw);
        break;
    case 3:
        XSetTransientForHint (dpy, h->w, h->w);
        break;
    case 4:
        XSetTransientForHint (dpy, h->w, root);
        break;
    case 5:
        XSetTransientForHint (dpy, h->w, 1);
        break;
    }
    if (c->desktop != -2)
        set_cardinal (h->w, ATOM (NET_WM_DESKTOP), (unsigned long)c->desktop & 0xffffffffUL);
    if (c->strut[0] >= 0) {
        unsigned long strut[4], partial[12];

        for (i = 0; i < 4; i++)
            strut[i] = (unsigned long)c->strut[i];
        XChangeProperty (dpy, h->w, ATOM (NET_WM_STRUT), XA_CARDINAL, 32, PropModeReplace,
                         (unsigned char *)strut, 4);
        memset (partial, 0, sizeof partial);
        for (i = 0; i < 4; i++)
            partial[i] = strut[i];
        partial[5] = 0;
        partial[4] = 0;
        XChangeProperty (dpy, h->w, ATOM (NET_WM_STRUT_PARTIAL), XA_CARDINAL, 32, PropModeReplace,
                         (unsigned char *)partial, 12);
    }

    snprintf (h->text[0], sizeof h->text[0], "%s", h->name);
    snprintf (h->text[1], sizeof h->text[1], "type %s", type_names[c->type]);
    snprintf (h->text[2], sizeof h->text[2], "decorations: %s", decor_table[c->decor].name);
    snprintf (h->text[3], sizeof h->text[3], "state: %s", state_table[c->state].name);
    snprintf (h->text[4], sizeof h->text[4], "Esc closes this window.");
    XSelectInput (dpy, h->w, ExposureMask | KeyPressMask | ButtonPressMask | StructureNotifyMask
                  | PropertyChangeMask | FocusChangeMask);
    XMapWindow (dpy, h->w);
    last_built = h->w;
    set_status ("Created %s: type %s, decorations %s, state %s.", h->name, type_names[c->type],
                decor_table[c->decor].name, state_table[c->state].name);
    dirty = 1;
    return h;
}

/* Section 1: the builder */

#define CYCLE(field, names, what)                                                                              \
    do {                                                                                                       \
        cfg.field = (cfg.field + 1) % (int)NELEM (names);                                                      \
        set_status (what ": %s", names[cfg.field]);                                                            \
    } while (0)

static void
act_b_type (Time t)
{
    (void)t;
    CYCLE (type, type_names, "Type");
}

static void
act_b_decor (Time t)
{
    (void)t;
    cfg.decor = (cfg.decor + 1) % (int)NELEM (decor_table);
    set_status ("Decorations: %s", decor_table[cfg.decor].name);
}

static void
act_b_transient (Time t)
{
    (void)t;
    CYCLE (transient, transient_names, "Transient for");
}

static void
act_b_state (Time t)
{
    (void)t;
    cfg.state = (cfg.state + 1) % (int)NELEM (state_table);
    set_status ("Initial state: %s", state_table[cfg.state].name);
}

static void
act_b_hints (Time t)
{
    (void)t;
    CYCLE (hints, hints_names, "Size hints");
}

static void
act_b_input (Time t)
{
    (void)t;
    CYCLE (input, input_names, "Input model");
}

static void
act_b_initial (Time t)
{
    (void)t;
    CYCLE (initial, initial_names, "Initial state");
}

static void
act_b_group (Time t)
{
    (void)t;
    CYCLE (group, group_names, "Group leader");
}

static void
act_b_override (Time t)
{
    (void)t;
    cfg.override_redirect = !cfg.override_redirect;
    set_status ("Override-redirect: %s", cfg.override_redirect ? "yes (quartz-wm does not manage the window)" : "no");
}

static void
act_b_urgency (Time t)
{
    (void)t;
    cfg.urgency = !cfg.urgency;
    set_status ("Urgency hint at map: %s", cfg.urgency ? "yes" : "no");
}

static void
act_b_size (Time t)
{
    (void)t;
    CYCLE (size, size_names, "Size");
}

static void
act_b_reset (Time t)
{
    (void)t;
    cfg = build_default;
    set_status ("The configuration is back to the defaults.");
}

static void
act_b_create (Time t)
{
    (void)t;
    create_built (&cfg);
}

static void
close_matching (const char *prefix)
{
    int i;
    size_t len = strlen (prefix);

    for (i = 0; i < MAX_HELPERS; i++)
        if (helpers[i].w != None && strncmp (helpers[i].name, prefix, len) == 0)
            close_helper (&helpers[i]);
}

static void
act_b_close_all (Time t)
{
    (void)t;
    close_matching ("Built");
    close_matching ("Dock");
    n_built = 0;
    last_built = None;
    set_status ("Closed the built windows.");
}

/* The target of the requests: the main window, or the latest built window (key T) */

static void
toggle_target (void)
{
    target_built = !target_built;
    if (target_built && find_helper (last_built) == NULL) {
        target_built = 0;
        set_status ("No built window is open. The target stays the main window.");
        return;
    }
    set_status ("The target of the requests is %s.", target_name ());
}

/* Section 12: desktops */

static void
act_desk_goto0 (Time t)
{
    (void)t;
    send_wm_message (root, ATOM (NET_CURRENT_DESKTOP), 0, 0, 0, 0, 0);
    set_status ("Asked for _NET_CURRENT_DESKTOP 0.");
}

static void
act_desk_goto1 (Time t)
{
    (void)t;
    send_wm_message (root, ATOM (NET_CURRENT_DESKTOP), 1, 0, 0, 0, 0);
    set_status ("Asked for _NET_CURRENT_DESKTOP 1. With one desktop the request has no effect.");
}

static void
act_desk_show (Time t)
{
    (void)t;
    send_wm_message (root, ATOM (NET_SHOWING_DESKTOP), 1, 0, 0, 0, 0);
    set_status ("Asked for _NET_SHOWING_DESKTOP 1.");
}

static void
act_desk_hide (Time t)
{
    (void)t;
    send_wm_message (root, ATOM (NET_SHOWING_DESKTOP), 0, 0, 0, 0, 0);
    set_status ("Asked for _NET_SHOWING_DESKTOP 0.");
}

static void
act_desk_count (Time t)
{
    (void)t;
    send_wm_message (root, ATOM (NET_NUMBER_OF_DESKTOPS), 3, 0, 0, 0, 0);
    set_status ("Asked for _NET_NUMBER_OF_DESKTOPS 3. quartz-wm keeps one desktop.");
}

/* Section 13: the desktop of a window */

static void
act_win_sticky (Time t)
{
    (void)t;
    request_state (target_window (), 2, ATOM (NET_WM_STATE_STICKY));
    set_status ("Toggled _NET_WM_STATE_STICKY of %s.", target_name ());
}

static void
move_to_desktop (unsigned long d)
{
    send_wm_message (target_window (), ATOM (NET_WM_DESKTOP), (long)d, 1, 0, 0, 0);
    set_status ("Asked for _NET_WM_DESKTOP 0x%lx for %s.", d, target_name ());
}

static void act_win_desk0 (Time t) { (void)t; move_to_desktop (0); }
static void act_win_desk1 (Time t) { (void)t; move_to_desktop (1); }
static void act_win_all (Time t) { (void)t; move_to_desktop (0xffffffffUL); }

static void
act_new_all_desktops (Time t)
{
    struct build_cfg c = build_default;

    (void)t;
    c.desktop = (long)0xffffffffUL;
    create_built (&c);
}

static void
act_new_desktop0 (Time t)
{
    struct build_cfg c = build_default;

    (void)t;
    c.desktop = 0;
    create_built (&c);
}

/* Sections 14 and 15: states and actions of the target */

#define TOGGLE_STATE(fn, atom, what)                                                                           \
    static void fn (Time t)                                                                                    \
    {                                                                                                          \
        (void)t;                                                                                               \
        request_state (target_window (), 2, ATOM (atom));                                                      \
        set_status ("Toggled " what " of %s.", target_name ());                                                \
    }

TOGGLE_STATE (act_t_fullscreen, NET_WM_STATE_FULLSCREEN, "_NET_WM_STATE_FULLSCREEN")
TOGGLE_STATE (act_t_shaded, NET_WM_STATE_SHADED, "_NET_WM_STATE_SHADED")
TOGGLE_STATE (act_t_horz, NET_WM_STATE_MAXIMIZED_HORZ, "_NET_WM_STATE_MAXIMIZED_HORZ")
TOGGLE_STATE (act_t_vert, NET_WM_STATE_MAXIMIZED_VERT, "_NET_WM_STATE_MAXIMIZED_VERT")
TOGGLE_STATE (act_t_hidden, NET_WM_STATE_HIDDEN, "_NET_WM_STATE_HIDDEN")
TOGGLE_STATE (act_t_modal, NET_WM_STATE_MODAL, "_NET_WM_STATE_MODAL")
TOGGLE_STATE (act_t_taskbar, NET_WM_STATE_SKIP_TASKBAR, "_NET_WM_STATE_SKIP_TASKBAR")
TOGGLE_STATE (act_t_pager, NET_WM_STATE_SKIP_PAGER, "_NET_WM_STATE_SKIP_PAGER")

static void
act_t_maximized (Time t)
{
    (void)t;
    send_wm_message (target_window (), ATOM (NET_WM_STATE), 2, (long)ATOM (NET_WM_STATE_MAXIMIZED_HORZ),
                     (long)ATOM (NET_WM_STATE_MAXIMIZED_VERT), 1, 0);
    set_status ("Toggled both maximized states of %s in one message.", target_name ());
}

static void
act_t_normal (Time t)
{
    Window w = target_window ();
    Atom list[] = { ATOM (NET_WM_STATE_FULLSCREEN), ATOM (NET_WM_STATE_SHADED), ATOM (NET_WM_STATE_HIDDEN),
                    ATOM (NET_WM_STATE_MAXIMIZED_HORZ), ATOM (NET_WM_STATE_MAXIMIZED_VERT) };
    size_t i;

    (void)t;
    for (i = 0; i < NELEM (list); i++)
        request_state (w, 0, list[i]);
    set_status ("Asked to remove the fullscreen, shaded, hidden and maximized states of %s.", target_name ());
}

static void
act_t_monitors (Time t)
{
    (void)t;
    send_wm_message (target_window (), ATOM (NET_WM_FULLSCREEN_MONITORS), 0, 0, 0, 0, 1);
    set_status ("Sent _NET_WM_FULLSCREEN_MONITORS (all four edges on monitor 0) for %s.", target_name ());
}

static void
act_t_iconify (Time t)
{
    (void)t;
    send_wm_message (target_window (), ATOM (WM_CHANGE_STATE), IconicState, 0, 0, 0, 0);
    set_status ("Sent WM_CHANGE_STATE IconicState for %s. Click its Dock tile to restore it.", target_name ());
}

static void
act_t_activate (Time t)
{
    (void)t;
    send_wm_message (target_window (), ATOM (NET_ACTIVE_WINDOW), 1, (long)last_user_time, 0, 0, 0);
    set_status ("Sent _NET_ACTIVE_WINDOW for %s (source application).", target_name ());
}

/* Section 16: ICCCM hints of the target */

static void
restore_hints (Window w)
{
    XSizeHints sh;
    XWMHints *wh = XAllocWMHints ();

    memset (&sh, 0, sizeof sh);
    sh.flags = PSize | PMinSize;
    sh.width = w == mainw ? win_w : 300;
    sh.height = w == mainw ? win_h : 180;
    sh.min_width = w == mainw ? MAIN_W - 20 : 120;
    sh.min_height = w == mainw ? 720 : 80;
    XSetWMNormalHints (dpy, w, &sh);
    wh->flags = InputHint | StateHint;
    wh->input = True;
    wh->initial_state = NormalState;
    XSetWMHints (dpy, w, wh);
    XFree (wh);
}

static void
set_target_hints (int kind)
{
    Window w = target_window ();
    XWindowAttributes wa;

    XGetWindowAttributes (dpy, w, &wa);
    if (kind == 0)
        restore_hints (w);
    else
        set_size_hints (w, kind, wa.x, wa.y, wa.width, wa.height);
    set_status ("Set WM_NORMAL_HINTS of %s: %s.", target_name (), hints_names[kind]);
}

static void act_h_fixed (Time t) { (void)t; set_target_hints (1); }
static void act_h_min (Time t) { (void)t; set_target_hints (2); }
static void act_h_max (Time t) { (void)t; set_target_hints (3); }
static void act_h_inc (Time t) { (void)t; set_target_hints (4); }
static void act_h_aspect (Time t) { (void)t; set_target_hints (5); }
static void act_h_clear (Time t) { (void)t; set_target_hints (0); }

static void
set_target_input (int input)
{
    Window w = target_window ();
    XWMHints *wh = XGetWMHints (dpy, w);

    if (wh == NULL)
        wh = XAllocWMHints ();
    wh->flags |= InputHint;
    wh->input = input ? True : False;
    XSetWMHints (dpy, w, wh);
    XFree (wh);
    set_status ("Set WM_HINTS input %s for %s.", input ? "true" : "false", target_name ());
}

static void act_h_input_off (Time t) { (void)t; set_target_input (0); }
static void act_h_input_on (Time t) { (void)t; set_target_input (1); }

static void
act_h_take_focus (Time t)
{
    Window w = target_window ();
    Atom *list = NULL, out[8];
    int n = 0, i, found = 0;

    (void)t;
    if (XGetWMProtocols (dpy, w, &list, &n)) {
        int m = 0;

        for (i = 0; i < n && m < 7; i++) {
            if (list[i] == ATOM (WM_TAKE_FOCUS))
                found = 1;
            else
                out[m++] = list[i];
        }
        XFree (list);
        n = m;
    } else {
        n = 0;
    }
    if (!found)
        out[n++] = ATOM (WM_TAKE_FOCUS);
    XSetWMProtocols (dpy, w, out, n);
    set_status ("%s WM_TAKE_FOCUS in WM_PROTOCOLS of %s.", found ? "Removed" : "Added", target_name ());
}

static void
act_h_transient (Time t)
{
    Window w = target_window (), parent;

    (void)t;
    if (w == mainw) {
        set_status ("The main window cannot be transient for itself. Press T to pick a built window.");
        return;
    }
    if (XGetTransientForHint (dpy, w, &parent) != 0) {
        XDeleteProperty (dpy, w, XA_WM_TRANSIENT_FOR);
        set_status ("Deleted WM_TRANSIENT_FOR of %s.", target_name ());
    } else {
        XSetTransientForHint (dpy, w, mainw);
        set_status ("Set WM_TRANSIENT_FOR of %s to the main window, on the mapped window.", target_name ());
    }
}

/* Section 17: struts */

static void
open_dock (const char *name, int edge)
{
    struct build_cfg c = build_default;
    int sw = DisplayWidth (dpy, screen), sh = DisplayHeight (dpy, screen);

    c.type = 7;
    c.decor = 1;
    switch (edge) {
    case 0:
        c.strut[0] = 0; c.strut[1] = 0; c.strut[2] = 40; c.strut[3] = 0;
        c.geom[0] = 0; c.geom[1] = 0; c.geom[2] = sw; c.geom[3] = 40;
        break;
    case 1:
        c.strut[0] = 80; c.strut[1] = 0; c.strut[2] = 0; c.strut[3] = 0;
        c.geom[0] = 0; c.geom[1] = 0; c.geom[2] = 80; c.geom[3] = sh;
        break;
    default:
        c.strut[0] = 0; c.strut[1] = 0; c.strut[2] = 0; c.strut[3] = 40;
        c.geom[0] = 0; c.geom[1] = sh - 40; c.geom[2] = sw; c.geom[3] = 40;
        break;
    }
    if (create_built (&c) != NULL) {
        struct helper *h = find_helper (last_built);

        snprintf (h->name, sizeof h->name, "%s", name);
        snprintf (h->text[0], sizeof h->text[0], "%s", name);
    }
}

static void act_strut_top (Time t) { (void)t; open_dock ("Dock top", 0); }
static void act_strut_left (Time t) { (void)t; open_dock ("Dock left", 1); }
static void act_strut_bottom (Time t) { (void)t; open_dock ("Dock bottom", 2); }

static void
act_strut_sample (Time t)
{
    struct build_cfg c = build_default;

    (void)t;
    c.type = 7;
    c.decor = 1;
    c.geom[0] = DisplayWidth (dpy, screen) / 2 - 150;
    c.geom[1] = DisplayHeight (dpy, screen) - 120;
    c.geom[2] = 300;
    c.geom[3] = 60;
    if (create_built (&c) != NULL) {
        struct helper *h = find_helper (last_built);

        snprintf (h->name, sizeof h->name, "Dock sample");
        snprintf (h->text[0], sizeof h->text[0], "Dock sample");
    }
}

static void
act_strut_close (Time t)
{
    int i, n = 0;

    (void)t;
    for (i = 0; i < MAX_HELPERS; i++) {
        unsigned long types[8];
        long j, count;
        int is_dock = 0;

        if (helpers[i].w == None)
            continue;
        count = get_longs (helpers[i].w, ATOM (NET_WM_WINDOW_TYPE), types, 8);
        for (j = 0; j < count; j++)
            if (types[j] == ATOM (NET_WM_WINDOW_TYPE_DOCK))
                is_dock = 1;
        /* The builder (section 1) also makes DOCK windows, named "Built n" */
        if (is_dock || strncmp (helpers[i].name, "Dock", 4) == 0) {
            close_helper (&helpers[i]);
            n++;
        }
    }
    set_status (n > 0 ? "Closed %d dock window(s)." : "No dock windows are open.", n);
}

/* Section 18: opacity and compositor hints of the target */

static void
act_op_half (Time t)
{
    (void)t;
    set_cardinal (target_window (), ATOM (NET_WM_WINDOW_OPACITY), 0x7fffffffUL);
    set_status ("Set _NET_WM_WINDOW_OPACITY to 50%% for %s.", target_name ());
}

static void
act_op_clear (Time t)
{
    (void)t;
    XDeleteProperty (dpy, target_window (), ATOM (NET_WM_WINDOW_OPACITY));
    XDeleteProperty (dpy, target_window (), ATOM (NET_WM_BYPASS_COMPOSITOR));
    XDeleteProperty (dpy, target_window (), ATOM (NET_WM_OPAQUE_REGION));
    set_status ("Deleted the opacity and compositor properties of %s.", target_name ());
}

static void
act_op_bypass (Time t)
{
    (void)t;
    set_cardinal (target_window (), ATOM (NET_WM_BYPASS_COMPOSITOR), 1);
    set_status ("Set _NET_WM_BYPASS_COMPOSITOR to 1 for %s.", target_name ());
}

static void
act_op_region (Time t)
{
    unsigned long r[4] = { 0, 0, 100, 100 };

    (void)t;
    XChangeProperty (dpy, target_window (), ATOM (NET_WM_OPAQUE_REGION), XA_CARDINAL, 32, PropModeReplace,
                     (unsigned char *)r, 4);
    set_status ("Set _NET_WM_OPAQUE_REGION to 0,0 100x100 for %s.", target_name ());
}

/* Section 19: requests to the window manager */

static void
act_rq_active_app (Time t)
{
    (void)t;
    send_wm_message (target_window (), ATOM (NET_ACTIVE_WINDOW), 1, (long)last_user_time, 0, 0, 0);
    set_status ("Sent _NET_ACTIVE_WINDOW for %s: application, time %lu.", target_name (),
                (unsigned long)last_user_time);
}

static void
act_rq_active_pager (Time t)
{
    (void)t;
    send_wm_message (target_window (), ATOM (NET_ACTIVE_WINDOW), 2, 0, 0, 0, 0);
    set_status ("Sent _NET_ACTIVE_WINDOW for %s: pager, time 0.", target_name ());
}

static void
act_rq_close (Time t)
{
    (void)t;
    send_wm_message (target_window (), ATOM (NET_CLOSE_WINDOW), (long)t, 2, 0, 0, 0);
    set_status ("Sent _NET_CLOSE_WINDOW for %s.", target_name ());
}

static void
act_rq_moveresize (Time t)
{
    /* Gravity 0 (the hint), the four value bits, and source 1 (application). */
    long flags = 0 | (1 << 8) | (1 << 9) | (1 << 10) | (1 << 11) | (1 << 12);

    (void)t;
    send_wm_message (target_window (), ATOM (NET_MOVERESIZE_WINDOW), flags, 200, 160, 520, 360);
    set_status ("Sent _NET_MOVERESIZE_WINDOW 200,160 520x360 for %s.", target_name ());
}

static void
act_rq_icon (Time t)
{
    static unsigned long icon[2 + 32 * 32];
    int x, y;

    (void)t;
    icon[0] = 32;
    icon[1] = 32;
    for (y = 0; y < 32; y++)
        for (x = 0; x < 32; x++)
            icon[2 + y * 32 + x] = ((x / 8 + y / 8) % 2 == 0) ? 0xffd02020UL : 0xff2a62c9UL;
    XChangeProperty (dpy, target_window (), ATOM (NET_WM_ICON), XA_CARDINAL, 32, PropModeReplace,
                     (unsigned char *)icon, 2 + 32 * 32);
    set_status ("Set _NET_WM_ICON (a 32x32 checkerboard) on %s.", target_name ());
}

static void
act_rq_icon_clear (Time t)
{
    (void)t;
    XDeleteProperty (dpy, target_window (), ATOM (NET_WM_ICON));
    set_status ("Deleted _NET_WM_ICON of %s.", target_name ());
}

/* Section 20: the manager selection */

static void
act_sel_take (Time t)
{
    char name[16];
    Window w;

    snprintf (name, sizeof name, "WM_S%d", screen);
    w = XCreateSimpleWindow (dpy, root, -1, -1, 1, 1, 0, 0, 0);
    XSetSelectionOwner (dpy, XInternAtom (dpy, name, False), w, t != 0 ? t : CurrentTime);
    set_status ("Took %s. A window manager that listens for SelectionClear gives the screen up.", name);
}

/* Timers */

static void
fire_timer (struct timer *t)
{
    int i;

    switch (t->kind) {
    case T_ATTENTION:
        request_state (mainw, 1, ATOM (NET_WM_STATE_DEMANDS_ATTENTION));
        set_status ("Added _NET_WM_STATE_DEMANDS_ATTENTION.");
        break;
    case T_URGENCY:
        set_urgency (1);
        set_status ("Set UrgencyHint in WM_HINTS. Press [c] in section 5 to clear it.");
        break;
    case T_NEW_WINDOW:
        open_usertime_window ((int)t->arg, (Time)t->data);
        break;
    case T_PROBES:
        for (i = 0; i < 3; i++) {
            if (probes[i].w != None) {
                snprintf (probes[i].answer, sizeof probes[i].answer, "no answer in 2 seconds");
                XDestroyWindow (dpy, probes[i].w);
                probes[i].w = None;
            }
        }
        dirty = 1;
        break;
    case T_SYNC_DRAW:
        sync_draw_pending = 0;
        draw_sync ();
        if (sync_configured)
            sync_answer ();
        break;
    case T_SYNC_FALLBACK:
        if (sync_waiting && !sync_configured) {
            draw_sync ();
            sync_answer ();
        }
        break;
    }
}

static void
run_timers (void)
{
    double t = now ();
    int i;

    for (i = 0; i < MAX_TIMERS; i++) {
        if (timers[i].used && timers[i].when <= t) {
            struct timer copy = timers[i];

            timers[i].used = 0;
            fire_timer (&copy);
        }
    }
}

/* Events */

static void
run_action (int index, Time t)
{
    const struct section *sec = &sections[current];

    if (index < 0 || index >= 14 || sec->actions[index].key == 0)
        return;
    sec->actions[index].run (t);
    dirty = 1;
}

static void
handle_key (XKeyEvent *ke)
{
    char c = 0;
    KeySym sym;
    int i;

    XLookupString (ke, &c, 1, &sym, NULL);
    if (c == 'Q') {
        running = 0;
        return;
    }
    if (c == 'P') {
        fill_live (current);
        printf ("ewmh-demo: live values of section %d:\n", current + 1);
        for (i = 0; i < n_live; i++)
            printf ("    %s\n", live[i]);
        return;
    }
    if (sym == XK_Down || sym == XK_Tab) {
        current = (current + 1) % N_SECTIONS;
        dirty = 1;
        return;
    }
    if (sym == XK_Up || sym == XK_ISO_Left_Tab) {
        current = (current + N_SECTIONS - 1) % N_SECTIONS;
        dirty = 1;
        return;
    }
    if (c == 't') {
        toggle_target ();
        return;
    }
    for (i = 0; i < N_SECTIONS; i++) {
        if (c != 0 && c == sections[i].key) {
            current = i;
            dirty = 1;
            return;
        }
    }
    if (c >= 'a' && c <= 'n')
        run_action (c - 'a', ke->time);
}

static int
in_rect (const XRectangle *r, int x, int y)
{
    return x >= r->x && x < r->x + r->width && y >= r->y && y < r->y + r->height;
}

static void
handle_click (XButtonEvent *be)
{
    int i;

    if (be->button != Button1)
        return;
    for (i = 0; i < N_SECTIONS; i++) {
        if (in_rect (&list_rects[i], be->x, be->y)) {
            current = i;
            dirty = 1;
            return;
        }
    }
    for (i = 0; i < n_button_rects; i++) {
        if (in_rect (&button_rects[i], be->x, be->y)) {
            run_action (i, be->time);
            return;
        }
    }
}

static void
answer_ping (XClientMessageEvent *ce)
{
    XEvent r;

    memset (&r, 0, sizeof r);
    r.xclient = *ce;
    r.xclient.window = root;
    XSendEvent (dpy, root, False, SubstructureNotifyMask | SubstructureRedirectMask, &r);
    pings_answered++;
    last_ping = (Time)ce->data.l[1];
    dirty = 1;
}

static void
handle_client_message (XClientMessageEvent *ce)
{
    struct helper *h = find_helper (ce->window);
    Atom p;

    if (ce->message_type != ATOM (WM_PROTOCOLS) || ce->format != 32)
        return;
    p = (Atom)ce->data.l[0];
    if (p == ATOM (NET_WM_PING)) {
        answer_ping (ce);
    } else if (p == ATOM (WM_DELETE_WINDOW)) {
        if (hang_drain) {
            closes_ignored++;
            set_status ("Ignored a close request that came during the hang.");
        } else if (ce->window == mainw) {
            running = 0;
        } else if (h != NULL) {
            close_helper (h);
        }
    } else if (p == ATOM (NET_WM_SYNC_REQUEST) && h != NULL && h->kind == H_SYNC) {
        sync_request (ce);
    } else if (p == ATOM (WM_TAKE_FOCUS) && (h != NULL || ce->window == mainw)) {
        XSetInputFocus (dpy, ce->window, RevertToParent, (Time)ce->data.l[1]);
        set_status ("Got WM_TAKE_FOCUS for %s and took the focus.", h != NULL ? h->name : "the main window");
    }
}

static void
handle_focus (XFocusChangeEvent *fe)
{
    struct helper *h;
    int in = fe->type == FocusIn;

    /* A keyboard grab and the pointer focus do not change which window has the focus. */
    if (fe->mode == NotifyGrab || fe->mode == NotifyUngrab || fe->detail == NotifyPointer
        || fe->detail == NotifyInferior)
        return;
    if (fe->window == mainw) {
        have_xfocus = in;
        dirty = 1;
        return;
    }
    h = find_helper (fe->window);
    if (h != NULL) {
        h->has_focus = in;
        draw_helper (h);
        dirty = 1;
    }
}

static void
handle_event (XEvent *e)
{
    struct helper *h;
    int i;

    switch (e->type) {
    case Expose:
        if (e->xexpose.window == mainw) {
            dirty = 1;
        } else if ((h = find_helper (e->xexpose.window)) != NULL && e->xexpose.count == 0) {
            if (h->kind == H_SYNC) {
                if (sync_mode == SYNC_SLOW)
                    sync_schedule_draw ();
                else
                    draw_sync ();
            } else {
                draw_helper (h);
            }
        }
        break;

    case ConfigureNotify:
        if (e->xconfigure.window == mainw) {
            if (e->xconfigure.width != win_w || e->xconfigure.height != win_h) {
                win_w = e->xconfigure.width;
                win_h = e->xconfigure.height;
                layout_grips ();
                dirty = 1;
            }
        } else if ((h = find_helper (e->xconfigure.window)) != NULL && h->kind == H_SYNC) {
            sync_configure (e->xconfigure.width, e->xconfigure.height);
            dirty = 1;
        }
        break;

    case PropertyNotify:
        for (i = 0; i < 3; i++) {
            if (probes[i].w != None && e->xproperty.window == probes[i].w
                && e->xproperty.atom == ATOM (NET_FRAME_EXTENTS) && e->xproperty.state == PropertyNewValue) {
                probe_answer (&probes[i]);
                return;
            }
        }
        if (e->xproperty.window == mainw || e->xproperty.window == root || find_helper (e->xproperty.window))
            dirty = 1;
        break;

    case FocusIn:
    case FocusOut:
        handle_focus (&e->xfocus);
        break;

    case KeyPress:
        if (e->xkey.window == mainw) {
            note_user_time (mainw, e->xkey.time);
            handle_key (&e->xkey);
        } else if ((h = find_helper (e->xkey.window)) != NULL) {
            note_user_time (h->w, e->xkey.time);
            if (h->kind == H_BUILT && XLookupKeysym (&e->xkey, 0) == XK_Escape)
                close_helper (h);
        }
        break;

    case ButtonPress:
        for (i = 0; i < 9; i++) {
            if (e->xbutton.window == grips[i].w) {
                note_user_time (mainw, e->xbutton.time);
                if (e->xbutton.button == Button1)
                    start_moveresize (&grips[i], &e->xbutton);
                return;
            }
        }
        if (e->xbutton.window == mainw) {
            note_user_time (mainw, e->xbutton.time);
            handle_click (&e->xbutton);
        } else if ((h = find_helper (e->xbutton.window)) != NULL) {
            note_user_time (h->w, e->xbutton.time);
        }
        break;

    case ClientMessage:
        handle_client_message (&e->xclient);
        break;
    }
}

static Bool
is_frame_extents_event (Display *d, XEvent *e, XPointer arg)
{
    (void)d;
    (void)arg;
    return e->type == PropertyNotify && e->xproperty.window == mainw && e->xproperty.atom == ATOM (NET_FRAME_EXTENTS);
}

/* EWMH 4.5: ask for the frame extents before the map, as Java AWT does, and wait up to 1 second for the answer. */
static void
ask_frame_extents_before_map (void)
{
    double start = now (), left;
    XEvent e;

    send_wm_message (mainw, ATOM (NET_REQUEST_FRAME_EXTENTS), 0, 0, 0, 0, 0);
    XFlush (dpy);
    while ((left = 1.0 - (now () - start)) > 0) {
        if (XCheckIfEvent (dpy, &e, is_frame_extents_event, NULL)) {
            unsigned long v[4];

            if (get_longs (mainw, ATOM (NET_FRAME_EXTENTS), v, 4) == 4)
                snprintf (startup_extents, sizeof startup_extents, "%lu %lu %lu %lu (after %.0f ms)", v[0], v[1],
                          v[2], v[3], (now () - start) * 1000);
            else
                snprintf (startup_extents, sizeof startup_extents, "bad value");
            printf ("ewmh-demo: _NET_REQUEST_FRAME_EXTENTS answer before map: %s\n", startup_extents);
            return;
        } else {
            int fd = ConnectionNumber (dpy);
            fd_set fds;
            struct timeval tv = { 0, 20000 };

            FD_ZERO (&fds);
            FD_SET (fd, &fds);
            select (fd + 1, &fds, NULL, NULL, &tv);
        }
    }
    snprintf (startup_extents, sizeof startup_extents, "no answer in 1 second (an old quartz-wm)");
    printf ("ewmh-demo: _NET_REQUEST_FRAME_EXTENTS: no answer before map\n");
}

static void
wait_for_events (double timeout)
{
    int fd = ConnectionNumber (dpy);
    fd_set fds;
    struct timeval tv, *tvp = NULL;

    if (timeout >= 0) {
        tv.tv_sec = (long)timeout;
        tv.tv_usec = (long)((timeout - (double)tv.tv_sec) * 1e6);
        tvp = &tv;
    }
    FD_ZERO (&fds);
    FD_SET (fd, &fds);
    select (fd + 1, &fds, NULL, NULL, tvp);
}

int
main (int argc, char **argv)
{
    XGCValues gcv;
    int sync_event, sync_error, sync_major, sync_minor;
    XSyncValue zero;

    setvbuf (stdout, NULL, _IOLBF, 0);

    dpy = XOpenDisplay (NULL);
    if (dpy == NULL) {
        fprintf (stderr, "ewmh-demo: cannot open display\n");
        return 1;
    }
    screen = DefaultScreen (dpy);
    root = RootWindow (dpy, screen);
    XInternAtoms (dpy, (char **)atom_names, A_COUNT, False, atoms);

    font = XLoadQueryFont (dpy, "7x14");
    if (font == NULL)
        font = XLoadQueryFont (dpy, "fixed");
    if (font == NULL) {
        fprintf (stderr, "ewmh-demo: cannot load a font\n");
        return 1;
    }
    bold = XLoadQueryFont (dpy, "7x14bold");
    if (bold == NULL)
        bold = font;
    line_h = font->ascent + font->descent + 2;

    px_white = WhitePixel (dpy, screen);
    px_black = BlackPixel (dpy, screen);
    px_gray = alloc_color ("#c8c8c8", px_black);
    px_light = alloc_color ("#e4e4e4", px_white);
    px_dark = alloc_color ("#505050", px_black);
    px_blue = alloc_color ("#2a62c9", px_black);
    px_select = alloc_color ("#d4e2fa", px_white);
    px_red = alloc_color ("#d02020", px_black);
    px_green = alloc_color ("#178a2e", px_black);
    px_orange = alloc_color ("#c87000", px_black);
    px_dim = alloc_color ("#9a9a9a", px_gray);
    px_helper[0] = alloc_color ("#f6c8c8", px_white);
    px_helper[1] = alloc_color ("#c8f0c8", px_white);
    px_helper[2] = alloc_color ("#c8d8f8", px_white);

    have_sync = XSyncQueryExtension (dpy, &sync_event, &sync_error)
                && XSyncInitialize (dpy, &sync_major, &sync_minor);
    if (have_sync) {
        XSyncIntToValue (&zero, 0);
        sync_counter = XSyncCreateCounter (dpy, zero);
    }

    cfg = build_default;
    mainw = XCreateSimpleWindow (dpy, root, 80, 60, MAIN_W, MAIN_H, 0, px_black, px_white);
    gc = XCreateGC (dpy, mainw, 0, &gcv);
    /* The demo draws all of the window from a back buffer, so the server needs to paint no background. */
    XSetWindowBackgroundPixmap (dpy, mainw, None);
    set_common_properties (mainw, title, 80, 60, MAIN_W, MAIN_H, MAIN_W - 20, 720, 0, argv, argc);
    set_protocols (mainw, 0);
    set_window_type ();
    set_icon_name ();
    XSelectInput (dpy, mainw, ExposureMask | KeyPressMask | ButtonPressMask | StructureNotifyMask
                  | PropertyChangeMask | FocusChangeMask);
    XSelectInput (dpy, root, PropertyChangeMask);
    make_grips ();

    read_supported ();
    printf ("ewmh-demo: _NET_SUPPORTED lists %d atoms.\n", n_supported);
    ask_frame_extents_before_map ();

    XMapSubwindows (dpy, mainw);
    XMapWindow (dpy, mainw);
    set_status ("Pick a section on the left. Each section tells what to look for.");

    while (running) {
        while (running && XPending (dpy)) {
            XEvent e;

            XNextEvent (dpy, &e);
            handle_event (&e);
        }
        if (!running)
            break;
        run_timers ();
        if (dirty) {
            dirty = 0;
            draw_main ();
        }
        XFlush (dpy);
        if (XPending (dpy))
            continue;
        wait_for_events (next_timer_delay ());
    }

    XCloseDisplay (dpy);
    return 0;
}
