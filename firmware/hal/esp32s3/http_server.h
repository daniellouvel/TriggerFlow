#ifndef TF_HTTP_SERVER_H
#define TF_HTTP_SERVER_H

#include "tf_commands.h"
#include "usb_transport.h"

/*
 * Page web de pilotage servie par la carte (2026-11-13), sur le réseau Wi-Fi
 * de la carte (SoftAP, http://192.168.4.1/).
 *
 *   GET  /      -> la page (hal/esp32s3/web/index.html)
 *   POST /api   -> une commande JSON, filtrée par tf_http_command_allowed()
 *
 * La page passe par le même dispatcher que l'USB, avec le même verrou des
 * commandes (usb_transport_hooks_t). Pas de WebSocket pour l'instant : la page interroge
 * GET_STATUS chaque seconde.
 *
 * Non testé sur carte à la date de cette version : compilé seulement.
 */
void http_server_start(tf_device_t *dev, const usb_transport_hooks_t *hooks);

#endif /* TF_HTTP_SERVER_H */
