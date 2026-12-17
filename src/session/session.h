/* session: turns protocol messages into changes and queries on the store.

   It is the only module that knows what the methods mean, and checks every
   message against the public type descriptions. Each message is applied
   completely or not at all. */
#ifndef HUD_SESSION_H
#define HUD_SESSION_H

#include "base.h"

typedef struct hud_session hud_session;
struct hud_store;
struct hud_style;

/* The store and style must outlive the session, which loads hud's own style
   sheet into the style. */
hud_session *session_new(struct hud_store *store, struct hud_style *style);
void session_free(hud_session *session);

/* Handles one line from the host. Returns the complete reply line, or an empty
   string if there is none. Valid until the next call. */
hud_str session_receive(hud_session *session, hud_str line);

/* A window.snapshot request waiting for its picture. */
typedef struct {
    hud_handle window;
    int width, height; /* in pixels, from 1 to 8192 */
    float scale;       /* from 0.5 to 4 */
} session_snapshot;

/* True if the last session_receive returned no reply because a snapshot
   request is waiting for its picture, which it describes in *snapshot. The
   request is dropped by the next session_receive or session_snapshot_reply. */
bool session_snapshot_pending(const hud_session *session, session_snapshot *snapshot);

/* Answers the waiting snapshot request with the window drawn as a PNG.
   Returns the complete reply line, valid until the next call, or an empty
   string if no request is waiting. */
hud_str session_snapshot_reply(hud_session *session, const uint8_t *png, size_t len);

/* An asset.load or asset.unload request for an image, waiting for app to do
   it. Style sheets are loaded and unloaded by the session itself. */
typedef struct {
    bool load;    /* or else unload */
    hud_str name; /* not starting with "hud." */
    hud_str path; /* of a load: absolute, in UTF-8, without NUL */
} session_asset;

/* True if the last session_receive returned no reply because an asset
   request, with or without an id, is waiting to be done, which it describes
   in *asset. The request, and its strings, are dropped by the next
   session_receive or session_asset_reply. */
bool session_asset_pending(const hud_session *session, session_asset *asset);

/* Answers the waiting asset request: done if error is NULL, with the size
   of the image loaded, and otherwise failed, the error being about the path
   of a load or the name of an unload. Returns the complete reply line,
   valid until the next call, or an empty string for a request without an
   id, whose error is logged, or if none is waiting. */
hud_str session_asset_reply(hud_session *session, const char *error, float width, float height);

/* Events for the host. Each returns the complete line, valid until the next
   call, or an empty string if there is none. */

/* A click on the node, if it asked for click events. */
hud_str session_click(hud_session *session, hud_handle node);

/* The node's size changed, in logical units, if it asked for resized events.
   dragging is true while the user holds a section's handle. */
hud_str session_resized(hud_session *session, hud_handle node, float width, float height, bool dragging);

/* The user opened or closed the section, if it asked for open_changed
   events. */
hud_str session_open_changed(hud_session *session, hud_handle node, bool open);

/* The source, a node with drag, was dropped on the target, which accepts
   its kind: copied, or else moved. The source may be in another window,
   which the event then names as well. With between, the target is a row or
   column with drop_between, and the drop lands before the child before, or
   at the end for HUD_NO_HANDLE; a child without an ID is named by the next
   one that has one. Nothing if either node is gone. */
hud_str session_drop(hud_session *session, hud_handle target, hud_handle source, bool between, hud_handle before,
                     bool copy);

/* Files from another program, at these absolute paths in UTF-8, were dropped
   on the target, which accepts HUD_KIND_FILES, as session_drop says. They are
   always copied. Nothing if the target is gone or there are no paths. */
hud_str session_drop_files(hud_session *session, hud_handle target, bool between, hud_handle before,
                           const hud_str *paths, size_t count);

/* The user asked to close the window. hud leaves it open: the host decides. */
hud_str session_close_requested(hud_session *session, hud_handle window);

/* The system's theme, dark or else light, which app reports at the start
   and whenever it may have changed. The theme "system", the default,
   follows it, and means light until it is first reported. A theme_changed
   event if the theme in use changed, once the host has initialized. */
hud_str session_system_theme(hud_session *session, bool dark);

/* Whether the theme in use follows the system's. */
bool session_follows_system(const hud_session *session);

#endif
