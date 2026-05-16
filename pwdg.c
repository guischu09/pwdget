#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static Atom CLIPBOARD, TARGETS, TIMESTAMP, MULTIPLE, UTF8, TEXT, ATOM_PAIR;
static Time owner_time;
static const char *cwd_data;
static size_t cwd_len;

static int x_error_handler(Display *dpy, XErrorEvent *e) {
    /* Non-fatal: a requestor window may have vanished, etc.
       Default handler calls exit(); we just continue. */
    (void)dpy; (void)e;
    return 0;
}

static int write_target(Display *dpy, Window requestor, Atom target, Atom property) {
    if (property == None) property = target;  /* ICCCM legacy clients */

    if (target == TARGETS) {
        Atom list[] = { TARGETS, TIMESTAMP, MULTIPLE, UTF8, XA_STRING, TEXT };
        XChangeProperty(dpy, requestor, property, XA_ATOM, 32, PropModeReplace,
                        (unsigned char *)list, sizeof list / sizeof list[0]);
        return 1;
    }
    if (target == TIMESTAMP) {
        long t = (long)owner_time;
        XChangeProperty(dpy, requestor, property, XA_INTEGER, 32, PropModeReplace,
                        (unsigned char *)&t, 1);
        return 1;
    }
    if (target == UTF8 || target == XA_STRING || target == TEXT) {
        Atom return_type = (target == TEXT) ? UTF8 : target;
        XChangeProperty(dpy, requestor, property, return_type, 8, PropModeReplace,
                        (unsigned char *)cwd_data, (int)cwd_len);
        return 1;
    }
    return 0;
}

static Atom handle_request(Display *dpy, XSelectionRequestEvent *req) {
    if (req->target == MULTIPLE) {
        if (req->property == None) return None;

        Atom actual_type;
        int actual_format;
        unsigned long n_items, bytes_after;
        unsigned char *data = NULL;
        if (XGetWindowProperty(dpy, req->requestor, req->property,
                               0, ~0L, False, ATOM_PAIR,
                               &actual_type, &actual_format,
                               &n_items, &bytes_after, &data) != Success || !data) {
            return None;
        }

        Atom *pairs = (Atom *)data;
        for (unsigned long i = 0; i + 1 < n_items; i += 2) {
            if (!write_target(dpy, req->requestor, pairs[i], pairs[i + 1])) {
                pairs[i + 1] = None;  /* signal refusal for this pair */
            }
        }
        XChangeProperty(dpy, req->requestor, req->property, ATOM_PAIR, 32,
                        PropModeReplace, data, (int)n_items);
        XFree(data);
        return req->property;
    }

    if (!write_target(dpy, req->requestor, req->target, req->property)) {
        return None;
    }
    return req->property == None ? req->target : req->property;
}

int main(void) {
    char cwd[4096];
    if (!getcwd(cwd, sizeof cwd)) { perror("getcwd"); return 1; }
    cwd_len = strlen(cwd);
    cwd_data = cwd;

    /* SIGPIPE on a broken stdout shouldn't kill us before clipboard is set. */
    signal(SIGPIPE, SIG_IGN);

    puts(cwd);
    fflush(stdout);

    /* Fork BEFORE opening the X display: Xlib's connection state
       (mutexes, buffers, fd) is not safe to share across fork(). */
    pid_t pid = fork();
    if (pid < 0) { perror("fork"); return 1; }
    if (pid > 0) return 0;

    /* --- child --- */
    setsid();

    Display *dpy = XOpenDisplay(NULL);
    if (!dpy) {
        dprintf(STDERR_FILENO, "pwdc: no X display; clipboard skipped\n");
        _exit(0);
    }

    /* Detach from the terminal now that X is up. Reopen 0/1/2 onto /dev/null
       so any later library call to {read,write,fprintf} can't land on a
       reused low fd. */
    int devnull = open("/dev/null", O_RDWR | O_CLOEXEC);
    if (devnull >= 0) {
        dup2(devnull, STDIN_FILENO);
        dup2(devnull, STDOUT_FILENO);
        dup2(devnull, STDERR_FILENO);
        if (devnull > 2) close(devnull);
    }

    XSetErrorHandler(x_error_handler);

    int screen = DefaultScreen(dpy);
    Window root = RootWindow(dpy, screen);
    Window win = XCreateSimpleWindow(dpy, root, 0, 0, 1, 1, 0, 0, 0);
    XSelectInput(dpy, win, PropertyChangeMask);

    CLIPBOARD = XInternAtom(dpy, "CLIPBOARD",    False);
    TARGETS   = XInternAtom(dpy, "TARGETS",      False);
    TIMESTAMP = XInternAtom(dpy, "TIMESTAMP",    False);
    MULTIPLE  = XInternAtom(dpy, "MULTIPLE",     False);
    UTF8      = XInternAtom(dpy, "UTF8_STRING",  False);
    TEXT      = XInternAtom(dpy, "TEXT",         False);
    ATOM_PAIR = XInternAtom(dpy, "ATOM_PAIR",    False);

    /* Get a real server timestamp via a zero-length property change.
       ICCCM requires a server-issued timestamp on XSetSelectionOwner. */
    XChangeProperty(dpy, win, XA_WM_NAME, XA_STRING, 8, PropModeAppend,
                    (unsigned char *)"", 0);
    XEvent ev;
    do { XNextEvent(dpy, &ev); }
    while (ev.type != PropertyNotify || ev.xproperty.window != win);
    owner_time = ev.xproperty.time;

    XSetSelectionOwner(dpy, CLIPBOARD, win, owner_time);
    if (XGetSelectionOwner(dpy, CLIPBOARD) != win) {
        XCloseDisplay(dpy);
        _exit(1);
    }

    for (;;) {
        XNextEvent(dpy, &ev);

        if (ev.type == SelectionClear) break;
        if (ev.type != SelectionRequest) continue;

        XSelectionRequestEvent *req = &ev.xselectionrequest;

        /* Ignore forged SelectionRequests: real ones come from the server. */
        if (req->send_event) continue;

        XSelectionEvent reply = {0};
        reply.type      = SelectionNotify;
        reply.display   = req->display;
        reply.requestor = req->requestor;
        reply.selection = req->selection;
        reply.target    = req->target;
        reply.time      = req->time;

        /* ICCCM: refuse stale requests that predate our ownership. */
        if (req->time != CurrentTime && req->time < owner_time) {
            reply.property = None;
        } else {
            reply.property = handle_request(dpy, req);
        }

        XSendEvent(dpy, req->requestor, False, NoEventMask, (XEvent *)&reply);
        XFlush(dpy);
    }

    XCloseDisplay(dpy);
    return 0;
}
