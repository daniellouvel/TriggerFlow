#ifndef TF_FW_UPDATE_H
#define TF_FW_UPDATE_H

#include "tf_commands.h"

/* Mise à jour firmware par le port USB (2026-11-06) : branche le stockage OTA
 * réel (partitions ota_0 / ota_1) sur le dispatcher, et valide le démarrage
 * courant (rollback désactivé si la carte redémarre sur une image confirmée).
 * À appeler une fois dans app_main(), après tf_device_init(). */
void fw_update_init(tf_device_t *dev);

#endif /* TF_FW_UPDATE_H */
