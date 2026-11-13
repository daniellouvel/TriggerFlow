#ifndef TF_HTTP_GUARD_H
#define TF_HTTP_GUARD_H

#include <stdbool.h>
#include <stddef.h>

/*
 * Filtre des commandes acceptées depuis la page web de la carte (2026-11-13).
 *
 * La page web passe par le même dispatcher que l'USB, mais seules quelques
 * commandes sont autorisées : pilotage (START, PAUSE, RESUME, STOP), réglage
 * d'un délai (SET_TRIM), lecture (GET_STATUS, DOWNLOAD_PROGRAM). Sont refusées
 * par construction : UPLOAD_PROGRAM, UPDATE_*, SET_WIFI, SET_OUTPUT, PLUG_CONFIG,
 * FLASH_TEST, PROBE_INPUT, WATCH_* et les autres. GET_LOG est exclue : elle vide
 * le journal, que l'éditeur lit aussi.
 *
 * Le corps doit commencer par `{"cmd":"NOM"` suivi de `,` ou `}`. Tout autre
 * format est refusé, ce qui évite qu'une commande cachée dans un champ passe.
 */
bool tf_http_command_allowed(const char *body, size_t len);

#endif /* TF_HTTP_GUARD_H */
