#include "feishu_alert.h"

#include <string.h>
#include "esp_log.h"
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "cJSON.h"

static const char *TAG = "feishu_alert";

esp_err_t feishu_alert_send(const char *text)
{
    if (text == NULL || text[0] == '\0') {
        return ESP_ERR_INVALID_ARG;
    }

    if (strcmp(FEISHU_WEBHOOK_KEY, "YOUR_WEBHOOK_KEY_HERE") == 0) {
        ESP_LOGW(TAG, "Webhook key not configured, skip alert: %s", text);
        return ESP_OK;
    }

    /* Build JSON: { "msg_type": "text", "content": { "text": "..." } } */
    cJSON *root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "msg_type", "text");
    cJSON *content = cJSON_AddObjectToObject(root, "content");
    cJSON_AddStringToObject(content, "text", text);
    char *json_str = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);

    if (json_str == NULL) {
        ESP_LOGE(TAG, "JSON print failed");
        return ESP_FAIL;
    }

    esp_http_client_config_t config = {
        .url = FEISHU_WEBHOOK_URL,
        .method = HTTP_METHOD_POST,
        .timeout_ms = 5000,
        .crt_bundle_attach = esp_crt_bundle_attach,
    };

    esp_http_client_handle_t client = esp_http_client_init(&config);
    esp_http_client_set_header(client, "Content-Type", "application/json");
    esp_http_client_set_post_field(client, json_str, (int)strlen(json_str));

    esp_err_t err = esp_http_client_perform(client);

    if (err == ESP_OK) {
        int status = esp_http_client_get_status_code(client);
        ESP_LOGI(TAG, "Alert sent (HTTP %d): %s", status, text);
    } else {
        ESP_LOGE(TAG, "Alert send failed: %s", esp_err_to_name(err));
    }

    esp_http_client_cleanup(client);
    free(json_str);
    return err;
}
