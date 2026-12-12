#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "driver/gpio.h"
#include "esp_event.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

#define RELAY_PIN GPIO_NUM_25
#define RELAY_KEY_HEADER "X-Relay-Key"

#ifdef CONFIG_BLIND_RELAY_ACTIVE_LOW
#define RELAY_ON_LEVEL 0
#else
#define RELAY_ON_LEVEL 1
#endif

static const char *const TAG = "blind_relay";
static const char access_key[] = CONFIG_BLIND_RELAY_ACCESS_KEY;
static bool relay_on;  // After boot, only the HTTP server task accesses this.

extern const char index_html_start[] asm("_binary_index_html_start");

static esp_err_t send_page(httpd_req_t *request)
{
    httpd_resp_set_type(request, "text/html; charset=utf-8");
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    return httpd_resp_sendstr(request, index_html_start);
}

static esp_err_t send_state(httpd_req_t *request)
{
    char json[64];
    snprintf(json, sizeof(json), "{\"on\":%s,\"gpio\":%d,\"level\":%d}",
             relay_on ? "true" : "false", RELAY_PIN, gpio_get_level(RELAY_PIN));
    httpd_resp_set_type(request, "application/json");
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    return httpd_resp_sendstr(request, json);
}

static esp_err_t reject_post(httpd_req_t *request, httpd_err_code_t code, const char *message)
{
    // Close the socket so an unread request body cannot affect the next request.
    httpd_resp_send_err(request, code, message);
    return ESP_FAIL;
}

static esp_err_t set_state(httpd_req_t *request)
{
    char supplied_key[sizeof(access_key)];
    if (httpd_req_get_hdr_value_str(request, RELAY_KEY_HEADER, supplied_key,
                                    sizeof(supplied_key)) != ESP_OK ||
        strcmp(supplied_key, access_key) != 0) {
        return reject_post(request, HTTPD_403_FORBIDDEN, "Invalid relay access key");
    }

    char value;
    if (request->content_len != 1) {
        return reject_post(request, HTTPD_400_BAD_REQUEST, "Send one byte: 0 or 1");
    }
    int received = httpd_req_recv(request, &value, sizeof(value));
    if (received == HTTPD_SOCK_ERR_TIMEOUT) {
        return reject_post(request, HTTPD_408_REQ_TIMEOUT, "Timed out reading relay state");
    }
    if (received != 1 || (value != '0' && value != '1')) {
        return reject_post(request, HTTPD_400_BAD_REQUEST, "Send one byte: 0 or 1");
    }

    bool next_on = value == '1';
    int level = next_on ? RELAY_ON_LEVEL : !RELAY_ON_LEVEL;
    if (gpio_set_level(RELAY_PIN, level) != ESP_OK) {
        return httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR, "GPIO write failed");
    }
    relay_on = next_on;
    if (gpio_get_level(RELAY_PIN) != level) {
        return httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR, "GPIO readback mismatch");
    }
    return send_state(request);
}

static void start_http_server(void)
{
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.lru_purge_enable = true;
    config.recv_wait_timeout = 2;
    config.send_wait_timeout = 2;

    httpd_handle_t server = NULL;
    ESP_ERROR_CHECK(httpd_start(&server, &config));
    const httpd_uri_t routes[] = {
        {.uri = "/", .method = HTTP_GET, .handler = send_page},
        {.uri = "/api/relay", .method = HTTP_GET, .handler = send_state},
        {.uri = "/api/relay", .method = HTTP_POST, .handler = set_state},
    };
    for (size_t i = 0; i < sizeof(routes) / sizeof(routes[0]); ++i) {
        ESP_ERROR_CHECK(httpd_register_uri_handler(server, &routes[i]));
    }
}

static void wifi_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == WIFI_EVENT && (id == WIFI_EVENT_STA_START || id == WIFI_EVENT_STA_DISCONNECTED)) {
        if (id == WIFI_EVENT_STA_DISCONNECTED) {
            const wifi_event_sta_disconnected_t *event = data;
            ESP_LOGI(TAG, "Wi-Fi disconnected (reason %u), reconnecting", event->reason);
        }
        ESP_ERROR_CHECK_WITHOUT_ABORT(esp_wifi_connect());
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *event = data;
        ESP_LOGI(TAG, "Relay control at http://" IPSTR "/", IP2STR(&event->ip_info.ip));
    }
}

void app_main(void)
{
    // Preload the inactive output latch before enabling the output driver.
    ESP_ERROR_CHECK(gpio_set_level(RELAY_PIN, !RELAY_ON_LEVEL));
    const gpio_config_t relay_config = {
        .pin_bit_mask = 1ULL << RELAY_PIN,
        .mode = GPIO_MODE_INPUT_OUTPUT,  // Enable input for GPIO level readback.
    };
    ESP_ERROR_CHECK(gpio_config(&relay_config));

    const char ssid[] = CONFIG_BLIND_RELAY_WIFI_SSID;
    const char password[] = CONFIG_BLIND_RELAY_WIFI_PASSWORD;
    wifi_config_t wifi = {0};
    if (sizeof(ssid) <= 1 || sizeof(ssid) - 1 > sizeof(wifi.sta.ssid) ||
        sizeof(password) < 9 || sizeof(password) > sizeof(wifi.sta.password)) {
        ESP_LOGE(TAG, "Set a Wi-Fi SSID and an 8-63 byte password in menuconfig");
        return;
    }
    if (sizeof(access_key) < 33 || sizeof(access_key) > 65 ||
        strspn(access_key, "0123456789abcdefABCDEF") != sizeof(access_key) - 1) {
        ESP_LOGE(TAG, "Set a 32-64 character hexadecimal relay access key in menuconfig");
        return;
    }
    memcpy(wifi.sta.ssid, ssid, sizeof(ssid) - 1);
    memcpy(wifi.sta.password, password, sizeof(password));
    wifi.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;

    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    ESP_ERROR_CHECK(esp_netif_create_default_wifi_sta() ? ESP_OK : ESP_FAIL);

    const wifi_init_config_t wifi_init = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&wifi_init));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_event, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, wifi_event, NULL));

    start_http_server();
    ESP_ERROR_CHECK(esp_wifi_start());
}
