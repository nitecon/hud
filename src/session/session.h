/* session: turns protocol messages into changes and queries on the store.

   It is the only module that knows what the methods mean, and checks every
   message against the public type descriptions. Each message is applied
   completely or not at all. */
#ifndef HUD_SESSION_H
#define HUD_SESSION_H

#include "base.h"

typedef struct hud_session hud_session;
struct hud_store;

/* The store must outlive the session. */
hud_session *session_new(struct hud_store *store);
void session_free(hud_session *session);

/* Handles one line from the host. Returns the complete reply line, or an empty
   string if there is none. Valid until the next call. */
hud_str session_receive(hud_session *session, hud_str line);

#endif
