#include "esp_http_server.h"
#include "lwip/sockets.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "config.h"
#include <string.h>
#include <stdio.h>
#include <stdbool.h>

#define PORTAL_IP  "192.168.4.1"
#define DNS_PORT   53

static httpd_handle_t server         = NULL;
static TaskHandle_t   dns_task_handle = NULL;

static const char portal_html[] =
    "<!DOCTYPE html><html><head>"
    "<meta charset='utf-8'>"
    "<meta name='viewport' content='width=device-width,initial-scale=1'>"
    "<title>WiFi Practice Range</title>"
    "<style>"
    "body{font-family:monospace;background:#111;color:#0f0;"
         "max-width:480px;margin:40px auto;padding:20px}"
    "h1{color:#ff6600}"
    ".warn{color:#ff0}"
    "a{color:#0af}"
    "</style></head><body>"
    "<h1>// WiFi Practice Range</h1>"
    "<p>You connected to a <strong>controlled hacking target</strong>.</p>"
    "<p class='warn'>This device exists for security education.</p>"
    "<ul>"
    "<li>Your WPA2 4-way handshake was captured on connect</li>"
    "<li>This portal demonstrates credential interception</li>"
    "<li>No data is logged or stored</li>"
    "</ul>"
    "<p>Build your own: <a href='https://thinkleet.net'>thinkleet.net</a></p>"
    "</body></html>";

static esp_err_t redirect_handler(httpd_req_t *req) {
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", "http://" PORTAL_IP "/");
    httpd_resp_send(req, NULL, 0);
    return ESP_OK;
}

static esp_err_t portal_handler(httpd_req_t *req) {
    httpd_resp_set_type(req, "text/html");
    httpd_resp_send(req, portal_html, strlen(portal_html));
    return ESP_OK;
}

// --- /settings: edit Practice AP SSID + passwords ---------------------------

static int hexval(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// Decode an application/x-www-form-urlencoded value ('+' -> space, %XX -> byte).
static void url_decode(char *dst, size_t dst_size, const char *src, size_t src_len) {
    size_t di = 0;
    for (size_t si = 0; si < src_len && di + 1 < dst_size; si++) {
        char c = src[si];
        if (c == '+') {
            dst[di++] = ' ';
        } else if (c == '%' && si + 2 < src_len) {
            int hi = hexval(src[si + 1]);
            int lo = hexval(src[si + 2]);
            if (hi >= 0 && lo >= 0) {
                dst[di++] = (char)((hi << 4) | lo);
                si += 2;
            } else {
                dst[di++] = c;
            }
        } else {
            dst[di++] = c;
        }
    }
    dst[di] = '\0';
}

// Find form field 'key' in a urlencoded body and URL-decode it into out.
static bool form_field(const char *body, const char *key,
                       char *out, size_t out_size) {
    size_t klen = strlen(key);
    const char *p = body;
    while (p && *p) {
        if (strncmp(p, key, klen) == 0 && p[klen] == '=') {
            const char *val = p + klen + 1;
            const char *end = strchr(val, '&');
            size_t vlen = end ? (size_t)(end - val) : strlen(val);
            url_decode(out, out_size, val, vlen);
            return true;
        }
        p = strchr(p, '&');
        if (p) p++;
    }
    return false;
}

// Escape a value for safe insertion into an HTML attribute.
static void html_escape(char *dst, size_t dst_size, const char *src) {
    size_t di = 0;
    for (size_t si = 0; src[si]; si++) {
        const char *rep = NULL;
        switch (src[si]) {
            case '&':  rep = "&amp;";  break;
            case '<':  rep = "&lt;";   break;
            case '>':  rep = "&gt;";   break;
            case '"':  rep = "&quot;"; break;
            case '\'': rep = "&#39;";  break;
        }
        if (rep) {
            size_t rl = strlen(rep);
            if (di + rl >= dst_size) break;
            memcpy(dst + di, rep, rl);
            di += rl;
        } else {
            if (di + 1 >= dst_size) break;
            dst[di++] = src[si];
        }
    }
    dst[di] = '\0';
}

static esp_err_t settings_get_handler(httpd_req_t *req) {
    static char e_ssid[CFG_SSID_MAX * 6];
    static char e_weak[CFG_PASS_MAX * 6];
    static char e_strong[CFG_PASS_MAX * 6];
    html_escape(e_ssid,   sizeof(e_ssid),   config_get_ssid());
    html_escape(e_weak,   sizeof(e_weak),   config_get_pass_weak());
    html_escape(e_strong, sizeof(e_strong), config_get_pass_strong());

    static char page[2400];
    snprintf(page, sizeof(page),
        "<!DOCTYPE html><html><head><meta charset='utf-8'>"
        "<meta name='viewport' content='width=device-width,initial-scale=1'>"
        "<title>Practice AP Settings</title><style>"
        "body{font-family:monospace;background:#111;color:#0f0;max-width:480px;margin:40px auto;padding:20px}"
        "h1{color:#ff6600}label{display:block;margin-top:14px}"
        "input{width:100%%;box-sizing:border-box;padding:8px;margin-top:4px;"
              "background:#000;color:#0f0;border:1px solid #0f0;font-family:monospace}"
        "button{margin-top:18px;padding:10px 18px;background:#0f0;color:#000;border:0;font-weight:bold}"
        ".hint{color:#888;font-size:12px}a{color:#0af}"
        "</style></head><body>"
        "<h1>// Practice AP Settings</h1>"
        "<form method='POST' action='/settings'>"
        "<label>SSID<input name='ssid' maxlength='31' value='%s'></label>"
        "<label>WPA2 weak password<input name='pw_weak' maxlength='63' value='%s'></label>"
        "<label>WPA2 strong / WPA3 password<input name='pw_strong' maxlength='63' value='%s'></label>"
        "<p class='hint'>Passwords must be 8-63 characters. SSID 1-31.</p>"
        "<button type='submit'>Save</button></form>"
        "<p><a href='/'>&larr; back to portal</a></p>"
        "</body></html>",
        e_ssid, e_weak, e_strong);

    httpd_resp_set_type(req, "text/html");
    httpd_resp_send(req, page, HTTPD_RESP_USE_STRLEN);
    return ESP_OK;
}

static esp_err_t settings_post_handler(httpd_req_t *req) {
    char body[512];
    size_t total = req->content_len;
    if (total == 0 || total >= sizeof(body)) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "bad form size");
        return ESP_OK;
    }
    size_t received = 0;
    while (received < total) {
        int r = httpd_req_recv(req, body + received, total - received);
        if (r <= 0) {
            httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "recv failed");
            return ESP_OK;
        }
        received += r;
    }
    body[received] = '\0';

    char ssid[CFG_SSID_MAX], weak[CFG_PASS_MAX], strong[CFG_PASS_MAX];
    bool ok = form_field(body, "ssid",      ssid,   sizeof(ssid))   &&
              form_field(body, "pw_weak",   weak,   sizeof(weak))   &&
              form_field(body, "pw_strong", strong, sizeof(strong));

    const char *err = NULL;
    if      (!ok)                                          err = "Missing fields.";
    else if (strlen(ssid)   < 1 || strlen(ssid)   > 31)   err = "SSID must be 1-31 characters.";
    else if (strlen(weak)   < 8 || strlen(weak)   > 63)   err = "Weak password must be 8-63 characters.";
    else if (strlen(strong) < 8 || strlen(strong) > 63)   err = "Strong password must be 8-63 characters.";

    httpd_resp_set_type(req, "text/html");
    if (err) {
        char page[512];
        snprintf(page, sizeof(page),
            "<!DOCTYPE html><html><head><meta charset='utf-8'><style>"
            "body{font-family:monospace;background:#111;color:#f33;max-width:480px;margin:40px auto;padding:20px}"
            "a{color:#0af}</style></head><body><h1>// Error</h1><p>%s</p>"
            "<p><a href='/settings'>&larr; back</a></p></body></html>", err);
        httpd_resp_send(req, page, HTTPD_RESP_USE_STRLEN);
        return ESP_OK;
    }

    config_set_ssid(ssid);
    config_set_pass_weak(weak);
    config_set_pass_strong(strong);
    config_save();

    httpd_resp_send(req,
        "<!DOCTYPE html><html><head><meta charset='utf-8'><style>"
        "body{font-family:monospace;background:#111;color:#0f0;max-width:480px;margin:40px auto;padding:20px}"
        "a{color:#0af}</style></head><body><h1>// Saved</h1>"
        "<p>Practice AP credentials updated and stored.</p>"
        "<p>Switch back to Practice AP mode (short press) to apply them.</p>"
        "<p><a href='/settings'>&larr; settings</a></p></body></html>",
        HTTPD_RESP_USE_STRLEN);
    return ESP_OK;
}

static void start_http_server(void) {
    httpd_config_t cfg  = HTTPD_DEFAULT_CONFIG();
    cfg.uri_match_fn    = httpd_uri_match_wildcard;
    cfg.stack_size      = 8192;  // handlers build pages on the stack
    httpd_start(&server, &cfg);

    // Specific routes must be registered before the catchall wildcard.
    httpd_uri_t settings_get  = { .uri = "/settings", .method = HTTP_GET,  .handler = settings_get_handler  };
    httpd_uri_t settings_post = { .uri = "/settings", .method = HTTP_POST, .handler = settings_post_handler };
    httpd_uri_t root          = { .uri = "/",  .method = HTTP_GET, .handler = portal_handler   };
    httpd_uri_t catchall      = { .uri = "/*", .method = HTTP_GET, .handler = redirect_handler };
    httpd_register_uri_handler(server, &settings_get);
    httpd_register_uri_handler(server, &settings_post);
    httpd_register_uri_handler(server, &root);
    httpd_register_uri_handler(server, &catchall);
}

static void dns_task(void *pvParameters) {
    int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);

    struct sockaddr_in addr = {
        .sin_family      = AF_INET,
        .sin_port        = htons(DNS_PORT),
        .sin_addr.s_addr = INADDR_ANY,
    };
    bind(sock, (struct sockaddr *)&addr, sizeof(addr));

    uint8_t buf[512];
    struct sockaddr_in client;
    socklen_t client_len = sizeof(client);

    while (1) {
        int len = recvfrom(sock, buf, sizeof(buf), 0,
                           (struct sockaddr *)&client, &client_len);
        if (len < 12) continue;

        uint8_t resp[512];
        memcpy(resp, buf, len);

        resp[2] = 0x81; resp[3] = 0x80;
        resp[6] = 0x00; resp[7] = 0x01;

        int pos = len;
        resp[pos++] = 0xc0; resp[pos++] = 0x0c;
        resp[pos++] = 0x00; resp[pos++] = 0x01;
        resp[pos++] = 0x00; resp[pos++] = 0x01;
        resp[pos++] = 0x00; resp[pos++] = 0x00;
        resp[pos++] = 0x00; resp[pos++] = 0x3c;
        resp[pos++] = 0x00; resp[pos++] = 0x04;
        resp[pos++] = 192;  resp[pos++] = 168;
        resp[pos++] = 4;    resp[pos++] = 1;

        sendto(sock, resp, pos, 0,
               (struct sockaddr *)&client, client_len);
    }
}

void captive_portal_start(void) {
    start_http_server();
    xTaskCreate(dns_task, "dns", 4096, NULL, 5, &dns_task_handle);
}

void captive_portal_stop(void) {
    if (server) {
        httpd_stop(server);
        server = NULL;
    }
    if (dns_task_handle) {
        vTaskDelete(dns_task_handle);
        dns_task_handle = NULL;
    }
}
