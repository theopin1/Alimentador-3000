#include "schedule.h"

#include <stdio.h>
#include <string.h>

#include "cJSON.h"

/* tm_wday: 0 = domingo ... 6 = sábado.  API: 1 = segunda ... 7 = domingo. */
static int api_day_from_tm(const struct tm *t)
{
    return (t->tm_wday == 0) ? 7 : t->tm_wday;
}

bool schedule_parse_json(const char *json, size_t len, schedule_list_t *out)
{
    cJSON *root = cJSON_ParseWithLength(json, len);
    if (!root) {
        return false;
    }

    cJSON *arr = cJSON_GetObjectItem(root, "schedules");
    if (!cJSON_IsArray(arr)) {
        cJSON_Delete(root);
        return false;
    }

    schedule_list_t list = {0};
    cJSON *item;
    cJSON_ArrayForEach(item, arr) {
        if (list.count >= SCHEDULE_MAX) {
            break;
        }
        if (!cJSON_IsTrue(cJSON_GetObjectItem(item, "is_active"))) {
            continue;
        }
        cJSON *time_str = cJSON_GetObjectItem(item, "scheduled_time");
        if (!cJSON_IsString(time_str)) {
            continue;
        }

        schedule_t *s = &list.items[list.count];
        int hour = 0, minute = 0;
        sscanf(time_str->valuestring, "%d:%d", &hour, &minute);
        s->hour = (uint8_t)hour;
        s->minute = (uint8_t)minute;

        cJSON *id = cJSON_GetObjectItem(item, "id");
        s->id = cJSON_IsNumber(id) ? (int32_t)id->valueint : 0;

        s->days_mask = 0;
        cJSON *day;
        cJSON_ArrayForEach(day, cJSON_GetObjectItem(item, "days_of_week")) {
            if (day->valueint >= 1 && day->valueint <= 7) {
                s->days_mask |= (uint8_t)(1u << (day->valueint - 1));
            }
        }
        list.count++;
    }

    cJSON_Delete(root);
    *out = list;
    return true;
}

bool feeder_should_fire(const schedule_list_t *list, const struct tm *now_local,
                        bool clock_valid, feeder_state_t *state, int32_t *fired_id)
{
    /* REQ-FWS-01: nunca decide com relógio não sincronizado. */
    if (!clock_valid || now_local->tm_year + 1900 < SCHEDULE_MIN_VALID_YEAR) {
        return false;
    }

    int api_day = api_day_from_tm(now_local);
    int now_s = now_local->tm_hour * 3600 + now_local->tm_min * 60 + now_local->tm_sec;

    const schedule_t *match = NULL;
    for (size_t i = 0; i < list->count && !match; i++) {
        const schedule_t *s = &list->items[i];
        if (!(s->days_mask & (1u << (api_day - 1)))) {
            continue;
        }
        /* REQ-FWS-02/05: janela [horário, horário + JANELA), nunca antes da hora. */
        int elapsed = now_s - (s->hour * 3600 + s->minute * 60);
        if (elapsed >= 0 && elapsed < SCHEDULE_FIRE_WINDOW_S) {
            match = s;
        }
    }

    if (!match) {
        state->feeding_done = false;
        return false;
    }
    if (state->feeding_done) {
        return false;
    }
    state->feeding_done = true;
    if (fired_id) {
        *fired_id = match->id;
    }
    return true;
}
