#include "tool_registry.h"
#include "mimi_config.h"
#include "tools/tool_web_search.h"
#include "tools/tool_get_time.h"
#include "tools/tool_files.h"
#include "tools/tool_cron.h"
#include "tools/tool_gpio.h"
#include "tools/tool_servo.h"
#include "elevator/elevator_ctrl.h"
#include "espnow_recv.h"
#include "fan/fan_ctrl.h"

#include <string.h>
#include "esp_log.h"
#include "cJSON.h"

static const char *TAG = "tools";

#define MAX_TOOLS 20

static mimi_tool_t s_tools[MAX_TOOLS];
static int s_tool_count = 0;
static char *s_tools_json = NULL;  /* cached JSON array string */

static esp_err_t tool_fan_control_execute(const char *input_json, char *output, size_t output_size)
{
    cJSON *root = cJSON_Parse(input_json);
    if (!root) {
        snprintf(output, output_size, "Error: invalid JSON input");
        return ESP_ERR_INVALID_ARG;
    }

    cJSON *action = cJSON_GetObjectItem(root, "action");
    if (!cJSON_IsString(action)) {
        cJSON_Delete(root);
        snprintf(output, output_size, "Error: missing 'action' parameter");
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t ret;
    if (strcmp(action->valuestring, "on") == 0) {
        ret = fan_turn_on(output, output_size);
    } else if (strcmp(action->valuestring, "off") == 0) {
        ret = fan_turn_off(output, output_size);
    } else {
        snprintf(output, output_size, "Error: action must be 'on' or 'off'");
        ret = ESP_ERR_INVALID_ARG;
    }

    cJSON_Delete(root);
    return (ret == ESP_ERR_INVALID_STATE) ? ESP_OK : ret;
}

static esp_err_t tool_elevator_control_execute(const char *input_json, char *output, size_t output_size)
{
    /* Danger state check — bypass LLM, reply fixed message */
    if (espnow_is_danger()) {
        snprintf(output, output_size, "目前电梯存在危险物品。");
        return ESP_OK;
    }

    cJSON *root = cJSON_Parse(input_json);
    if (!root) {
        snprintf(output, output_size, "Error: invalid JSON input");
        return ESP_ERR_INVALID_ARG;
    }

    cJSON *dir = cJSON_GetObjectItem(root, "direction");
    if (!cJSON_IsString(dir)) {
        cJSON_Delete(root);
        snprintf(output, output_size, "Error: missing 'direction' parameter");
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t ret;
    if (strcmp(dir->valuestring, "up") == 0) {
        ret = elevator_go_up(output, output_size);
    } else if (strcmp(dir->valuestring, "down") == 0) {
        ret = elevator_go_down(output, output_size);
    } else {
        snprintf(output, output_size, "Error: direction must be 'up' or 'down'");
        ret = ESP_ERR_INVALID_ARG;
    }

    cJSON_Delete(root);
    /* ESP_ERR_INVALID_STATE means "already at that floor" — message already set, return OK to LLM */
    return (ret == ESP_ERR_INVALID_STATE) ? ESP_OK : ret;
}

static void register_tool(const mimi_tool_t *tool)
{
    if (s_tool_count >= MAX_TOOLS) {
        ESP_LOGE(TAG, "Tool registry full");
        return;
    }
    s_tools[s_tool_count++] = *tool;
    ESP_LOGI(TAG, "Registered tool: %s", tool->name);
}

static void build_tools_json(void)
{
    cJSON *arr = cJSON_CreateArray();

    for (int i = 0; i < s_tool_count; i++) {
        cJSON *tool = cJSON_CreateObject();
        cJSON_AddStringToObject(tool, "name", s_tools[i].name);
        cJSON_AddStringToObject(tool, "description", s_tools[i].description);

        cJSON *schema = cJSON_Parse(s_tools[i].input_schema_json);
        if (schema) {
            cJSON_AddItemToObject(tool, "input_schema", schema);
        }

        cJSON_AddItemToArray(arr, tool);
    }

    free(s_tools_json);
    s_tools_json = cJSON_PrintUnformatted(arr);
    cJSON_Delete(arr);

    ESP_LOGI(TAG, "Tools JSON built (%d tools)", s_tool_count);
}

esp_err_t tool_registry_init(void)
{
    s_tool_count = 0;

    /* Register web_search */
    tool_web_search_init();

    mimi_tool_t ws = {
        .name = "web_search",
        .description = "Search the web for current information via Tavily (preferred) or Brave when configured.",
        .input_schema_json =
            "{\"type\":\"object\","
            "\"properties\":{\"query\":{\"type\":\"string\",\"description\":\"The search query\"}},"
            "\"required\":[\"query\"]}",
        .execute = tool_web_search_execute,
    };
    register_tool(&ws);

    /* Register get_current_time */
    mimi_tool_t gt = {
        .name = "get_current_time",
        .description = "Get the current date and time. Also sets the system clock. Call this when you need to know what time or date it is.",
        .input_schema_json =
            "{\"type\":\"object\","
            "\"properties\":{},"
            "\"required\":[]}",
        .execute = tool_get_time_execute,
    };
    register_tool(&gt);

    /* Register read_file */
    mimi_tool_t rf = {
        .name = "read_file",
        .description = "Read a file from SPIFFS storage. Path must start with " MIMI_SPIFFS_BASE "/.",
        .input_schema_json =
            "{\"type\":\"object\","
            "\"properties\":{\"path\":{\"type\":\"string\",\"description\":\"Absolute path starting with " MIMI_SPIFFS_BASE "/\"}},"
            "\"required\":[\"path\"]}",
        .execute = tool_read_file_execute,
    };
    register_tool(&rf);

    /* Register write_file */
    mimi_tool_t wf = {
        .name = "write_file",
        .description = "Write or overwrite a file on SPIFFS storage. Path must start with " MIMI_SPIFFS_BASE "/.",
        .input_schema_json =
            "{\"type\":\"object\","
            "\"properties\":{\"path\":{\"type\":\"string\",\"description\":\"Absolute path starting with " MIMI_SPIFFS_BASE "/\"},"
            "\"content\":{\"type\":\"string\",\"description\":\"File content to write\"}},"
            "\"required\":[\"path\",\"content\"]}",
        .execute = tool_write_file_execute,
    };
    register_tool(&wf);

    /* Register edit_file */
    mimi_tool_t ef = {
        .name = "edit_file",
        .description = "Find and replace text in a file on SPIFFS. Replaces first occurrence of old_string with new_string.",
        .input_schema_json =
            "{\"type\":\"object\","
            "\"properties\":{\"path\":{\"type\":\"string\",\"description\":\"Absolute path starting with " MIMI_SPIFFS_BASE "/\"},"
            "\"old_string\":{\"type\":\"string\",\"description\":\"Text to find\"},"
            "\"new_string\":{\"type\":\"string\",\"description\":\"Replacement text\"}},"
            "\"required\":[\"path\",\"old_string\",\"new_string\"]}",
        .execute = tool_edit_file_execute,
    };
    register_tool(&ef);

    /* Register list_dir */
    mimi_tool_t ld = {
        .name = "list_dir",
        .description = "List files on SPIFFS storage, optionally filtered by path prefix.",
        .input_schema_json =
            "{\"type\":\"object\","
            "\"properties\":{\"prefix\":{\"type\":\"string\",\"description\":\"Optional path prefix filter, e.g. " MIMI_SPIFFS_BASE "/memory/\"}},"
            "\"required\":[]}",
        .execute = tool_list_dir_execute,
    };
    register_tool(&ld);

    /* Register cron_add */
    mimi_tool_t ca = {
        .name = "cron_add",
        .description = "Schedule a recurring or one-shot task. The message will trigger an agent turn when the job fires.",
        .input_schema_json =
            "{\"type\":\"object\","
            "\"properties\":{"
            "\"name\":{\"type\":\"string\",\"description\":\"Short name for the job\"},"
            "\"schedule_type\":{\"type\":\"string\",\"description\":\"'every' for recurring interval or 'at' for one-shot at a unix timestamp\"},"
            "\"interval_s\":{\"type\":\"integer\",\"description\":\"Interval in seconds (required for 'every')\"},"
            "\"at_epoch\":{\"type\":\"integer\",\"description\":\"Unix timestamp to fire at (required for 'at')\"},"
            "\"message\":{\"type\":\"string\",\"description\":\"Message to inject when the job fires, triggering an agent turn\"},"
            "\"channel\":{\"type\":\"string\",\"description\":\"Optional reply channel (e.g. 'telegram'). If omitted, current turn channel is used when available\"},"
            "\"chat_id\":{\"type\":\"string\",\"description\":\"Optional reply chat_id. Required when channel='telegram'. If omitted during a Telegram turn, current chat_id is used\"}"
            "},"
            "\"required\":[\"name\",\"schedule_type\",\"message\"]}",
        .execute = tool_cron_add_execute,
    };
    register_tool(&ca);

    /* Register cron_list */
    mimi_tool_t cl = {
        .name = "cron_list",
        .description = "List all scheduled cron jobs with their status, schedule, and IDs.",
        .input_schema_json =
            "{\"type\":\"object\","
            "\"properties\":{},"
            "\"required\":[]}",
        .execute = tool_cron_list_execute,
    };
    register_tool(&cl);

    /* Register cron_remove */
    mimi_tool_t cr = {
        .name = "cron_remove",
        .description = "Remove a scheduled cron job by its ID.",
        .input_schema_json =
            "{\"type\":\"object\","
            "\"properties\":{\"job_id\":{\"type\":\"string\",\"description\":\"The 8-character job ID to remove\"}},"
            "\"required\":[\"job_id\"]}",
        .execute = tool_cron_remove_execute,
    };
    register_tool(&cr);

    /* Register GPIO tools */
    tool_gpio_init();

    mimi_tool_t gw = {
        .name = "gpio_write",
        .description = "设置GPIO引脚电平。调用此工具来控制LED、继电器等设备。",
        .input_schema_json =
            "{\"type\":\"object\","
            "\"properties\":{\"pin\":{\"type\":\"integer\",\"description\":\"GPIO引脚号\",\"minimum\":1,\"maximum\":48},"
            "\"state\":{\"type\":\"integer\",\"description\":\"电平状态: 1=高电平, 0=低电平\",\"minimum\":0,\"maximum\":1}},"
            "\"required\":[\"pin\",\"state\"]}",
        .execute = tool_gpio_write_execute,
    };
    register_tool(&gw);

    mimi_tool_t gr = {
        .name = "gpio_read",
        .description = "读取GPIO引脚状态。调用此工具来检测开关、传感器状态。",
        .input_schema_json =
            "{\"type\":\"object\","
            "\"properties\":{\"pin\":{\"type\":\"integer\",\"description\":\"GPIO引脚号\",\"minimum\":1,\"maximum\":48}},"
            "\"required\":[\"pin\"]}",
        .execute = tool_gpio_read_execute,
    };
    register_tool(&gr);

    mimi_tool_t ga = {
        .name = "gpio_read_all",
        .description = "一次性读取所有允许的GPIO引脚状态。返回每个引脚的高/低电平状态。Read all allowed GPIO pins.",
        .input_schema_json =
            "{\"type\":\"object\","
            "\"properties\":{},"
            "\"required\":[]}",
        .execute = tool_gpio_read_all_execute,
    };
    register_tool(&ga);

    /* Register servo tool */
    tool_servo_init();

    mimi_tool_t sc = {
        .name = "servo_control",
        .description = "控制舵机旋转到指定角度。舵机1使用GPIO38，舵机2使用GPIO46。调用此工具来控制舵机转动。",
        .input_schema_json =
            "{\"type\":\"object\","
            "\"properties\":{"
            "\"channel\":{\"type\":\"integer\",\"description\":\"舵机通道编号\",\"minimum\":1,\"maximum\":2},"
            "\"angle\":{\"type\":\"integer\",\"description\":\"目标角度(0-180度)\",\"minimum\":0,\"maximum\":180}"
            "},"
            "\"required\":[\"channel\",\"angle\"]}",
        .execute = tool_servo_control_execute,
    };
    register_tool(&sc);

    /* Register fan_control */
    fan_ctrl_init();

    mimi_tool_t fc = {
        .name = "fan_control",
        .description = "控制电梯通风风扇开关。当用户反映电梯闷、有异味、需要通风时action='on'；当用户感觉冷或不需要通风时action='off'。",
        .input_schema_json =
            "{\"type\":\"object\","
            "\"properties\":{"
            "\"action\":{\"type\":\"string\",\"description\":\"操作: 'on'=开风扇, 'off'=关风扇\",\"enum\":[\"on\",\"off\"]}"
            "},"
            "\"required\":[\"action\"]}",
        .execute = tool_fan_control_execute,
    };
    register_tool(&fc);

    /* Register elevator_control */
    elevator_ctrl_init();

    mimi_tool_t ec = {
        .name = "elevator_control",
        .description = "控制电梯在楼上或楼下等待。收到'让电梯在楼上等待'等语义时direction='up'，收到'让电梯在楼下等待'等语义时direction='down'。",
        .input_schema_json =
            "{\"type\":\"object\","
            "\"properties\":{"
            "\"direction\":{\"type\":\"string\",\"description\":\"目标楼层方向: 'up'=楼上等待, 'down'=楼下等待\",\"enum\":[\"up\",\"down\"]}"
            "},"
            "\"required\":[\"direction\"]}",
        .execute = tool_elevator_control_execute,
    };
    register_tool(&ec);

    build_tools_json();

    ESP_LOGI(TAG, "Tool registry initialized");
    return ESP_OK;
}

const char *tool_registry_get_tools_json(void)
{
    return s_tools_json;
}

esp_err_t tool_registry_execute(const char *name, const char *input_json,
                                char *output, size_t output_size)
{
    for (int i = 0; i < s_tool_count; i++) {
        if (strcmp(s_tools[i].name, name) == 0) {
            ESP_LOGI(TAG, "Executing tool: %s", name);
            return s_tools[i].execute(input_json, output, output_size);
        }
    }

    ESP_LOGW(TAG, "Unknown tool: %s", name);
    snprintf(output, output_size, "Error: unknown tool '%s'", name);
    return ESP_ERR_NOT_FOUND;
}
