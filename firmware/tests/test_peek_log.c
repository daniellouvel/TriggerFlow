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

    /* GET_OUTPUTS (2026-11-15) : niveau réel d'une sortie du programme, lecture seule. */
    static const char *VALVE_PROGRAM =
        "{\"cmd\":\"UPLOAD_PROGRAM\",\"program\":{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"VALVE\",\"params\":{\"channel\":\"Vanne 1\",\"state\":\"off\"}},"
        "{\"id\":3,\"type\":\"END\",\"params\":{}}],"
        "\"connections\":["
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}}]}}";
    tf_device_t vdev;
    tf_device_init(&vdev);
    mock_hal_reset();
    run(&vdev, VALVE_PROGRAM, resp, sizeof(resp));
    run(&vdev, "{\"cmd\":\"GET_OUTPUTS\"}", resp, sizeof(resp));
    TF_CHECK(r, strstr(resp, "\"Vanne 1\":false") != NULL);
    run(&vdev, "{\"cmd\":\"SET_OUTPUT\",\"channel\":\"Vanne 1\",\"state\":\"on\"}", resp, sizeof(resp));
    run(&vdev, "{\"cmd\":\"GET_OUTPUTS\"}", resp, sizeof(resp));
    TF_CHECK(r, strstr(resp, "\"Vanne 1\":true") != NULL);
    /* Lecture seule : GET_OUTPUTS ne change pas la sortie. */
    run(&vdev, "{\"cmd\":\"GET_OUTPUTS\"}", resp, sizeof(resp));
    TF_CHECK(r, strstr(resp, "\"Vanne 1\":true") != NULL);

    /* SET_PLUG (2026-11-15) : commande manuelle d'une prise du programme, hors séquence. */
    static const char *PLUG_PROGRAM =
        "{\"cmd\":\"UPLOAD_PROGRAM\",\"program\":{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"END\",\"params\":{}}],"
        "\"connections\":[{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}}],"
        "\"plugs\":[{\"name\":\"Prise 1\",\"address\":\"192.168.4.50\"}]}}";
    tf_device_t pdev;
    tf_device_init(&pdev);
    mock_hal_reset();
    run(&pdev, PLUG_PROGRAM, resp, sizeof(resp));
    run(&pdev, "{\"cmd\":\"SET_PLUG\",\"address\":\"192.168.4.50\",\"action\":\"on\"}", resp, sizeof(resp));
    TF_CHECK(r, strstr(resp, "\"ok\":true") != NULL);
    int n = mock_hal_plug_count();
    TF_CHECK(r, n > 0 && mock_hal_plug(n - 1)->on == true);
    run(&pdev, "{\"cmd\":\"SET_PLUG\",\"address\":\"10.0.0.9\",\"action\":\"on\"}", resp, sizeof(resp));
    TF_CHECK(r, strstr(resp, "\"ok\":false") != NULL);
    run(&pdev, "{\"cmd\":\"SET_PLUG\",\"address\":\"192.168.4.50\",\"action\":\"toggle\"}", resp, sizeof(resp));
    TF_CHECK(r, strstr(resp, "\"ok\":false") != NULL);
}
