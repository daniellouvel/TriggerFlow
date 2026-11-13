#include "http_server.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "esp_http_server.h"
#include "esp_log.h"
#include "tf_http_guard.h"

static const char *TAG = "tf_http";

/* Page embarquée par EMBED_TXTFILES (CMakeLists.txt). Le symbole `_end` pointe
 * après le NUL final, donc la longueur utile est end - start - 1. */
extern const uint8_t index_html_start[] asm("_binary_index_html_start");
extern const uint8_t index_html_end[] asm("_binary_index_html_end");

#define HTTP_BODY_MAX 512
#define HTTP_RESP_MAX 10240 /* DOWNLOAD_PROGRAM peut aller jusqu'à ~8 Ko */

/* Un seul serveur : toutes les requêtes passent par la même tâche httpd, donc
 * ces tampons ne sont jamais utilisés en même temps. */
static char s_body[HTTP_BODY_MAX + 1];
static char s_resp[HTTP_RESP_MAX];

static tf_device_t *s_dev;
static usb_transport_hooks_t s_hooks;

static esp_err_t send_json_error(httpd_req_t *req, const char *status, const char *msg) {
    char buf[96];
    snprintf(buf, sizeof(buf), "{\"ok\":false,\"error\":\"%s\"}", msg);
    httpd_resp_set_status(req, status);
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_send(req, buf, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t get_index(httpd_req_t *req) {
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-cache");
    return httpd_resp_send(req, (const char *)index_html_start, (ssize_t)(index_html_end - index_html_start - 1));
}

static esp_err_t post_api(httpd_req_t *req) {
    if (req->content_len <= 0 || req->content_len > HTTP_BODY_MAX) {
        return send_json_error(req, "400 Bad Request", "bad length");
    }
    int got = 0;
    while (got < req->content_len) {
        int n = httpd_req_recv(req, s_body + got, req->content_len - got);
        if (n <= 0) {
            return send_json_error(req, "400 Bad Request", "read failed");
        }
        got += n;
    }
    s_body[got] = '\0';

    if (!tf_http_command_allowed(s_body, (size_t)got)) {
        return send_json_error(req, "403 Forbidden", "command not allowed");
    }

    if (s_hooks.lock != NULL) s_hooks.lock(s_hooks.ctx);
    size_t n = tf_dispatch_command(s_dev, s_body, (size_t)got, s_resp, sizeof(s_resp));
    if (s_hooks.unlock != NULL) s_hooks.unlock(s_hooks.ctx);

    /* Même rôle que dans usb_transport.c : re-armer l'alarme après une commande
     * qui peut changer ce que le scheduler attend (START, RESUME...). */
    if (s_hooks.after_dispatch != NULL) s_hooks.after_dispatch(s_hooks.ctx);

    httpd_resp_set_type(req, "application/json");
    return httpd_resp_send(req, s_resp, (ssize_t)n);
}

void http_server_start(tf_device_t *dev, const usb_transport_hooks_t *hooks) {
    s_dev = dev;
    if (hooks != NULL) {
        s_hooks = *hooks;
    } else {
        memset(&s_hooks, 0, sizeof(s_hooks));
    }

    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.stack_size = 8192;
    cfg.max_uri_handlers = 4;

    httpd_handle_t server = NULL;
    if (httpd_start(&server, &cfg) != ESP_OK) {
        ESP_LOGE(TAG, "httpd_start failed: page web indisponible");
        return;
    }

    static const httpd_uri_t uri_index = {.uri = "/", .method = HTTP_GET, .handler = get_index};
    static const httpd_uri_t uri_api = {.uri = "/api", .method = HTTP_POST, .handler = post_api};
    httpd_register_uri_handler(server, &uri_index);
    httpd_register_uri_handler(server, &uri_api);
    ESP_LOGI(TAG, "page web sur http://192.168.4.1/");
}
