#include "tf_commands.h"
#include "tf_event_log.h"
#include "hal_mock.h"
#include "test_util.h"
#include <stdio.h>
#include <string.h>

/* PEEK_LOG et GET_TRIMS (2026-11-14) : lecture sans vider le journal, et
 * décalage actuel des délais. */

static const char *PROGRAM =
    "{\"cmd\":\"UPLOAD_PROGRAM\",\"program\":{\"version\":1,\"nodes\":["
    "{\"id\":1,\"type\":\"START\",\"params\":{}},"
    "{\"id\":2,\"type\":\"DELAY\",\"params\":{\"duration\":100,\"unit\":\"ms\"}},"
    "{\"id\":3,\"type\":\"END\",\"params\":{}}],"
    "\"connections\":["
    "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
    "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}}]}}";

static void run(tf_device_t *dev, const char *cmd, char *resp, size_t cap) {
    tf_dispatch_command(dev, cmd, strlen(cmd), resp, cap);
}

void test_peek_log(TestResult *r) {
    printf("test_peek_log\n");

    /* Le journal lu par PEEK_LOG reste intact : un GET_LOG juste après le
     * voit encore en entier (c'est l'éditeur qui vide le journal). */
    tf_log_reset();
    tf_log_push(TF_LOG_NODE_EXEC, 10, 1, 0);
    tf_log_push(TF_LOG_NODE_EXEC, 20, 2, 0);
    tf_log_event_t out[8];
    TF_CHECK(r, tf_log_peek_recent(out, 8) == 2);
    TF_CHECK(r, out[0].tick == 10 && out[1].tick == 20);
    TF_CHECK(r, tf_log_peek_recent(out, 8) == 2); /* lu deux fois : rien n'a été retiré */
    TF_CHECK(r, tf_log_drain(out, 8) == 2);       /* le GET_LOG de l'éditeur voit tout */
    TF_CHECK(r, tf_log_drain(out, 8) == 0);
    /* Après le drain de l'éditeur, la page voit toujours les derniers événements. */
    TF_CHECK(r, tf_log_peek_recent(out, 8) == 2);
    TF_CHECK(r, out[1].tick == 20);
    /* Quand le journal est plein, PEEK_LOG renvoie les plus récents. */
    tf_log_reset();
    for (uint32_t i = 0; i < TF_LOG_CAPACITY + 3; i++) tf_log_push(TF_LOG_NODE_EXEC, i, 0, 0);
    TF_CHECK(r, tf_log_peek_recent(out, 2) == 2);
    TF_CHECK(r, out[0].tick == TF_LOG_CAPACITY + 1 && out[1].tick == TF_LOG_CAPACITY + 2);

    /* Commandes : PEEK_LOG en JSON, GET_TRIMS après réglage. */
    tf_device_t dev;
    tf_device_init(&dev);
    char resp[2048];
    mock_hal_reset();
    tf_log_reset();
    run(&dev, PROGRAM, resp, sizeof(resp));
    TF_CHECK(r, strstr(resp, "\"ok\":true") != NULL);

    run(&dev, "{\"cmd\":\"GET_TRIMS\"}", resp, sizeof(resp));
    TF_CHECK(r, strstr(resp, "\"trims\":[{\"node\":1,\"trim_us\":0}]") != NULL);

    run(&dev, "{\"cmd\":\"SET_TRIM\",\"node\":1,\"trim_us\":500}", resp, sizeof(resp));
    TF_CHECK(r, strstr(resp, "\"ok\":true") != NULL);
    run(&dev, "{\"cmd\":\"GET_TRIMS\"}", resp, sizeof(resp));
    TF_CHECK(r, strstr(resp, "\"trim_us\":500") != NULL);

    /* Sans programme : refus propre. */
    tf_device_t empty;
    tf_device_init(&empty);
    run(&empty, "{\"cmd\":\"GET_TRIMS\"}", resp, sizeof(resp));
    TF_CHECK(r, strstr(resp, "\"ok\":false") != NULL);

    /* PEEK_LOG ne vide pas : un événement lu deux fois reste dans le journal. */
    tf_log_push(TF_LOG_NODE_EXEC, 5, 1, 0);
    run(&dev, "{\"cmd\":\"PEEK_LOG\"}", resp, sizeof(resp));
    TF_CHECK(r, strstr(resp, "\"node_index\":1") != NULL);
    run(&dev, "{\"cmd\":\"PEEK_LOG\"}", resp, sizeof(resp));
    TF_CHECK(r, strstr(resp, "\"node_index\":1") != NULL);
}
