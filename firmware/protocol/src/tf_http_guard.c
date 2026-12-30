#include "tf_http_guard.h"

#include <string.h>

static const char *const ALLOWED[] = {
    "GET_STATUS", "DOWNLOAD_PROGRAM", "START", "PAUSE", "RESUME", "STOP", "SET_TRIM",
    "GET_TRIMS", "PEEK_LOG", "SET_VALVE_LIMIT",
};

bool tf_http_command_allowed(const char *body, size_t len) {
    static const char prefix[] = "{\"cmd\":\"";
    size_t plen = sizeof(prefix) - 1;
    if (body == NULL || len <= plen || strncmp(body, prefix, plen) != 0) {
        return false;
    }
    const char *name = body + plen;
    size_t remaining = len - plen;
    for (size_t i = 0; i < sizeof(ALLOWED) / sizeof(ALLOWED[0]); i++) {
        size_t n = strlen(ALLOWED[i]);
        if (remaining > n && strncmp(name, ALLOWED[i], n) == 0 && name[n] == '"') {
            /* Après le nom : `,` (autres champs) ou `}` (fin), rien d'autre. */
            if (remaining > n + 1 && (name[n + 1] == ',' || name[n + 1] == '}')) {
                return true;
            }
        }
    }
    return false;
}
