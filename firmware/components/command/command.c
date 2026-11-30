#include "command.h"

#include <string.h>

#include "cJSON.h"

bool command_parse_json(const char *json, size_t len, feed_command_t *out)
{
    cJSON *root = cJSON_ParseWithLength(json, len);
    if (!root) {
        return false;
    }

    bool ok = false;
    const cJSON *first = cJSON_GetArrayItem(cJSON_GetObjectItem(root, "commands"), 0);
    const cJSON *id = cJSON_GetObjectItem(first, "id");
    const cJSON *type = cJSON_GetObjectItem(first, "type");
    const cJSON *portion = cJSON_GetObjectItem(first, "portion_grams");

    if (cJSON_IsNumber(id) && id->valueint > 0 &&
        cJSON_IsString(type) && strcmp(type->valuestring, "feed") == 0) {
        out->id = (int32_t)id->valueint;
        out->portion_grams = (cJSON_IsNumber(portion) && portion->valueint > 0)
                                 ? (uint16_t)portion->valueint : 0;
        ok = true;
    }

    cJSON_Delete(root);
    return ok;
}

bool command_already_done(const command_history_t *h, int32_t id)
{
    for (size_t i = 0; i < COMMAND_HISTORY_MAX; i++) {
        if (h->done_ids[i] == id) {
            return true;
        }
    }
    return false;
}

/* Buffer circular: o id mais antigo dá lugar ao novo. */
void command_mark_done(command_history_t *h, int32_t id)
{
    h->done_ids[h->next] = id;
    h->next = (uint8_t)((h->next + 1) % COMMAND_HISTORY_MAX);
}
