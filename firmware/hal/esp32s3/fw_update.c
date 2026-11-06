#include "fw_update.h"

#include "esp_ota_ops.h"
#include "esp_system.h"
#include "esp_timer.h"

/* Partition de la prochaine image : l'autre slot que celui qui tourne. */
static esp_ota_handle_t s_handle;
static const esp_partition_t *s_part;
static bool s_open;

static bool ota_begin(void *ctx, uint32_t total) {
    (void)ctx;
    s_part = esp_ota_get_next_update_partition(NULL);
    if (s_part == NULL || total > s_part->size) return false;
    if (esp_ota_begin(s_part, total, &s_handle) != ESP_OK) return false;
    s_open = true;
    return true;
}

/* L'offset est vérifié en amont (tf_update) : les écritures sont séquentielles. */
static bool ota_write(void *ctx, uint32_t offset, const uint8_t *data, size_t len) {
    (void)ctx;
    (void)offset;
    return s_open && esp_ota_write(s_handle, data, len) == ESP_OK;
}

static void restart_cb(void *arg) {
    (void)arg;
    esp_restart();
}

static bool ota_finish(void *ctx, bool ok) {
    (void)ctx;
    if (!s_open) return false;
    s_open = false;
    if (!ok) {
        esp_ota_abort(s_handle);
        return false;
    }
    /* esp_ota_end valide l'en-tête et la somme interne de l'image. */
    if (esp_ota_end(s_handle) != ESP_OK) return false;
    if (esp_ota_set_boot_partition(s_part) != ESP_OK) return false;
    /* Redémarrage différé : la réponse USB doit partir avant. */
    esp_timer_handle_t t;
    esp_timer_create_args_t args = { .callback = restart_cb, .name = "fw_restart" };
    if (esp_timer_create(&args, &t) == ESP_OK) {
        esp_timer_start_once(t, 1500000); /* 1,5 s */
    }
    return true;
}

void fw_update_init(tf_device_t *dev) {
    tf_update_io_t io = { ota_begin, ota_write, ota_finish, NULL };
    tf_device_set_update_io(dev, &io);
    /* Ce démarrage est confirmé : sans cet appel, une image neuve revient
     * à l'ancienne au redémarrage suivant (rollback). Appelé après
     * l'initialisation, pas avant. */
    esp_ota_mark_app_valid_cancel_rollback();
}
