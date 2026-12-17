#define _POSIX_C_SOURCE 200809L

#include "portal.h"

#include <dlfcn.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* libdbus's types, which are opaque, except an iterator, which is kept by
   the caller and is smaller than this. */
typedef struct DBusConnection DBusConnection;
typedef struct DBusMessage DBusMessage;
typedef struct DBusWatch DBusWatch;
typedef struct {
    void *opaque[16];
} DBusMessageIter;
typedef uint32_t dbus_bool_t;

enum { TYPE_INVALID = 0, TYPE_STRING = 's', TYPE_UINT32 = 'u', TYPE_VARIANT = 'v' };
enum { METHOD_RETURN = 2, METHOD_ERROR = 3 };
enum { ANSWER_MS = 250 }; /* how long portal_open waits for the setting */
enum { WATCH_READABLE = 1, WATCH_WRITABLE = 2, WATCH_ERROR = 4, WATCH_HANGUP = 8 };

/* The functions used, loaded from libdbus by name. */
#define FUNCTIONS(X)                                                                                         \
    X(DBusConnection *, dbus_connection_open_private, (const char *, void *))                                \
    X(void, dbus_connection_set_exit_on_disconnect, (DBusConnection *, dbus_bool_t))                         \
    X(dbus_bool_t, dbus_connection_set_watch_functions,                                                      \
      (DBusConnection *, dbus_bool_t (*)(DBusWatch *, void *), void (*)(DBusWatch *, void *),                \
       void (*)(DBusWatch *, void *), void *, void (*)(void *)))                                             \
    X(dbus_bool_t, dbus_connection_send, (DBusConnection *, DBusMessage *, uint32_t *))                      \
    X(DBusMessage *, dbus_connection_pop_message, (DBusConnection *))                                        \
    X(void, dbus_connection_close, (DBusConnection *))                                                       \
    X(void, dbus_connection_unref, (DBusConnection *))                                                       \
    X(int, dbus_watch_get_unix_fd, (DBusWatch *))                                                            \
    X(unsigned, dbus_watch_get_flags, (DBusWatch *))                                                         \
    X(dbus_bool_t, dbus_watch_get_enabled, (DBusWatch *))                                                    \
    X(dbus_bool_t, dbus_watch_handle, (DBusWatch *, unsigned))                                               \
    X(DBusMessage *, dbus_message_new_method_call, (const char *, const char *, const char *, const char *)) \
    X(dbus_bool_t, dbus_message_append_args, (DBusMessage *, int, ...))                                      \
    X(void, dbus_message_unref, (DBusMessage *))                                                             \
    X(int, dbus_message_get_type, (DBusMessage *))                                                           \
    X(uint32_t, dbus_message_get_reply_serial, (DBusMessage *))                                              \
    X(dbus_bool_t, dbus_message_is_signal, (DBusMessage *, const char *, const char *))                      \
    X(dbus_bool_t, dbus_message_iter_init, (DBusMessage *, DBusMessageIter *))                               \
    X(int, dbus_message_iter_get_arg_type, (DBusMessageIter *))                                              \
    X(void, dbus_message_iter_recurse, (DBusMessageIter *, DBusMessageIter *))                               \
    X(void, dbus_message_iter_get_basic, (DBusMessageIter *, void *))                                        \
    X(dbus_bool_t, dbus_message_iter_next, (DBusMessageIter *))

#define DECLARE(result, name, params) result(*name) params;
#define LOAD(result, name, params) &&(bus.name = (result(*) params)dlsym(library, #name))

#define SETTINGS "org.freedesktop.portal.Settings"
#define NAMESPACE "org.freedesktop.appearance"
#define KEY "color-scheme"

static struct {
    bool loaded;
    FUNCTIONS(DECLARE)
    DBusConnection *connection;
    /* What libdbus asks to be watched: a socket's reading and writing. */
    DBusWatch *watches[4];
    size_t watch_count;
    unsigned watch_changes; /* counts additions and removals */
    uint32_t read;          /* the serial of the call that reads the setting */
    bool answered;          /* that call has its reply, or an error */
    bool dark;
} bus;

static bool load(void)
{
    if (!bus.loaded) {
        void *library = dlopen("libdbus-1.so.3", RTLD_NOW | RTLD_LOCAL);
        bus.loaded = library FUNCTIONS(LOAD);
    }
    return bus.loaded;
}

static dbus_bool_t add_watch(DBusWatch *watch, void *data)
{
    (void)data;
    if (bus.watch_count == sizeof bus.watches / sizeof *bus.watches)
        return 0;
    bus.watches[bus.watch_count++] = watch;
    bus.watch_changes++;
    return 1;
}

static void remove_watch(DBusWatch *watch, void *data)
{
    (void)data;
    for (size_t i = 0; i < bus.watch_count; i++)
        if (bus.watches[i] == watch)
            bus.watches[i] = bus.watches[--bus.watch_count];
    bus.watch_changes++;
}

/* portal_poll asks each time whether a watch is enabled. */
static void toggle_watch(DBusWatch *watch, void *data)
{
    (void)watch;
    (void)data;
}

/* Sends a method call with up to two strings, and returns its serial, or 0. */
static uint32_t call(const char *destination, const char *path, const char *interface, const char *method,
                     const char *a, const char *b)
{
    DBusMessage *m = bus.dbus_message_new_method_call(destination, path, interface, method);
    uint32_t serial = 0;
    if (!m)
        return 0;
    bool ok = !a || (b ? bus.dbus_message_append_args(m, TYPE_STRING, &a, TYPE_STRING, &b, TYPE_INVALID)
                       : bus.dbus_message_append_args(m, TYPE_STRING, &a, TYPE_INVALID));
    if (ok)
        bus.dbus_connection_send(bus.connection, m, &serial);
    bus.dbus_message_unref(m);
    return serial;
}

void portal_open(void)
{
    bus.dark = false;
    const char *address = getenv("DBUS_SESSION_BUS_ADDRESS");
    if (!address || !*address || !load())
        return;
    bus.connection = bus.dbus_connection_open_private(address, NULL);
    if (!bus.connection)
        return;
    bus.dbus_connection_set_exit_on_disconnect(bus.connection, 0);
    if (!bus.dbus_connection_set_watch_functions(bus.connection, add_watch, remove_watch, toggle_watch, NULL, NULL)) {
        portal_close();
        return;
    }
    /* The bus takes these in order, and Hello must come first. */
    call("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "Hello", NULL, NULL);
    call("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "AddMatch",
         "type='signal',interface='" SETTINGS "',member='SettingChanged',arg0='" NAMESPACE "',arg1='" KEY "'", NULL);
    bus.read = call("org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop", SETTINGS, "Read", NAMESPACE,
                    KEY);

    /* The answer is waited for, briefly, so that the theme is right from the
       first message on. A later one is a change like any other. */
    struct timespec start, now;
    clock_gettime(CLOCK_MONOTONIC, &start);
    bus.answered = !bus.read;
    for (int left = ANSWER_MS; bus.connection && !bus.answered && left > 0;) {
        struct pollfd p = portal_poll();
        if (p.fd < 0 || poll(&p, 1, left) <= 0)
            break;
        portal_serve(p.revents);
        clock_gettime(CLOCK_MONOTONIC, &now);
        left = ANSWER_MS - (int)((now.tv_sec - start.tv_sec) * 1000 + (now.tv_nsec - start.tv_nsec) / 1000000);
    }
}

void portal_close(void)
{
    if (bus.connection) {
        bus.dbus_connection_close(bus.connection);
        bus.dbus_connection_unref(bus.connection);
    }
    bus.connection = NULL;
    bus.watch_count = 0;
}

struct pollfd portal_poll(void)
{
    struct pollfd p = {.fd = -1};
    for (size_t i = 0; i < bus.watch_count; i++) {
        DBusWatch *w = bus.watches[i];
        if (!bus.dbus_watch_get_enabled(w))
            continue;
        unsigned flags = bus.dbus_watch_get_flags(w);
        p.fd = bus.dbus_watch_get_unix_fd(w);
        p.events |= (short)((flags & WATCH_READABLE ? POLLIN : 0) | (flags & WATCH_WRITABLE ? POLLOUT : 0));
    }
    return p;
}

/* The value at the iterator, inside any variants: 1 is dark, and 0 and 2,
   no preference and light, are light. */
static bool is_dark(DBusMessageIter *it)
{
    if (bus.dbus_message_iter_get_arg_type(it) == TYPE_VARIANT) {
        DBusMessageIter inner;
        bus.dbus_message_iter_recurse(it, &inner);
        return is_dark(&inner);
    }
    uint32_t value = 0;
    if (bus.dbus_message_iter_get_arg_type(it) == TYPE_UINT32)
        bus.dbus_message_iter_get_basic(it, &value);
    return value == 1;
}

/* The next string argument, or "". */
static const char *next_string(DBusMessageIter *it)
{
    const char *text = "";
    if (bus.dbus_message_iter_get_arg_type(it) == TYPE_STRING)
        bus.dbus_message_iter_get_basic(it, &text);
    bus.dbus_message_iter_next(it);
    return text;
}

bool portal_serve(short revents)
{
    unsigned flags = (revents & POLLIN ? WATCH_READABLE : 0) | (revents & POLLOUT ? WATCH_WRITABLE : 0) |
                     (revents & POLLERR ? WATCH_ERROR : 0) | (revents & POLLHUP ? WATCH_HANGUP : 0);
    /* Handling a watch may remove it, and then the list is not used again. */
    unsigned changes = bus.watch_changes;
    for (size_t i = 0; i < bus.watch_count && bus.watch_changes == changes; i++) {
        DBusWatch *w = bus.watches[i];
        unsigned mine = flags & (bus.dbus_watch_get_flags(w) | WATCH_ERROR | WATCH_HANGUP);
        if (mine && bus.dbus_watch_get_enabled(w))
            bus.dbus_watch_handle(w, mine);
    }

    bool dark = bus.dark, gone = false;
    DBusMessage *m;
    while (bus.connection && (m = bus.dbus_connection_pop_message(bus.connection))) {
        DBusMessageIter it;
        bool args = bus.dbus_message_iter_init(m, &it);
        int type = bus.dbus_message_get_type(m);
        if ((type == METHOD_RETURN || type == METHOD_ERROR) && bus.read &&
            bus.dbus_message_get_reply_serial(m) == bus.read) {
            bus.answered = true;
            if (args && type == METHOD_RETURN)
                dark = is_dark(&it);
        } else if (bus.dbus_message_is_signal(m, SETTINGS, "SettingChanged")) {
            if (args && strcmp(next_string(&it), NAMESPACE) == 0 && strcmp(next_string(&it), KEY) == 0)
                dark = is_dark(&it);
        } else if (bus.dbus_message_is_signal(m, "org.freedesktop.DBus.Local", "Disconnected")) {
            gone = true;
        }
        bus.dbus_message_unref(m);
    }
    if (gone)
        portal_close();
    bool changed = dark != bus.dark;
    bus.dark = dark;
    return changed;
}

bool portal_dark(void)
{
    return bus.dark;
}
