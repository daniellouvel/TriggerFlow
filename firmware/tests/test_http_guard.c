#include "tf_http_guard.h"
#include "test_util.h"
#include <stdio.h>
#include <string.h>

/* Filtre des commandes de la page web (2026-11-13) : seules les commandes
 * de pilotage, de réglage de délai et de lecture passent. */
static bool allowed(const char *s) {
    return tf_http_command_allowed(s, strlen(s));
}

void test_http_guard(TestResult *r) {
    printf("test_http_guard\n");

    TF_CHECK(r, allowed("{\"cmd\":\"STOP\"}"));
    TF_CHECK(r, allowed("{\"cmd\":\"START\"}"));
    TF_CHECK(r, allowed("{\"cmd\":\"PAUSE\"}"));
    TF_CHECK(r, allowed("{\"cmd\":\"RESUME\"}"));
    TF_CHECK(r, allowed("{\"cmd\":\"GET_STATUS\"}"));
    TF_CHECK(r, allowed("{\"cmd\":\"DOWNLOAD_PROGRAM\"}"));
    TF_CHECK(r, allowed("{\"cmd\":\"SET_TRIM\",\"node\":2,\"trim_us\":500}"));
    TF_CHECK(r, allowed("{\"cmd\":\"GET_TRIMS\"}"));
    TF_CHECK(r, allowed("{\"cmd\":\"PEEK_LOG\"}"));
    TF_CHECK(r, allowed("{\"cmd\":\"SET_VALVE_LIMIT\",\"max\":4}"));

    /* Refusées : écriture, mise à jour, Wi-Fi, sorties, journal. */
    TF_CHECK(r, !allowed("{\"cmd\":\"UPLOAD_PROGRAM\",\"program\":{}}"));
    TF_CHECK(r, !allowed("{\"cmd\":\"UPDATE_BEGIN\",\"size\":10}"));
    TF_CHECK(r, !allowed("{\"cmd\":\"SET_WIFI\",\"ssid\":\"x\"}"));
    TF_CHECK(r, !allowed("{\"cmd\":\"SET_OUTPUT\",\"channel\":\"OUT 1\",\"state\":\"on\"}"));
    TF_CHECK(r, !allowed("{\"cmd\":\"PLUG_CONFIG\",\"address\":\"192.168.4.50\"}"));
    TF_CHECK(r, !allowed("{\"cmd\":\"GET_LOG\"}"));
    TF_CHECK(r, !allowed("{\"cmd\":\"FLASH_TEST\"}"));

    /* Format inattendu : refusé même si le nom est autorisé. */
    TF_CHECK(r, !allowed("{\"cmd\":\"STOPX\"}"));
    TF_CHECK(r, !allowed("{\"cmd\":\"STO\"}"));
    TF_CHECK(r, !allowed("{\"cmd\":\"STOP\""));
    TF_CHECK(r, !allowed("{ \"cmd\":\"STOP\"}"));
    TF_CHECK(r, !allowed("{\"x\":1,\"cmd\":\"STOP\"}"));
    TF_CHECK(r, !allowed(""));
    TF_CHECK(r, !allowed("STOP"));
    TF_CHECK(r, tf_http_command_allowed(NULL, 0) == false);
}
