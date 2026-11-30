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

static bool in_window(const schedule_t *s, int api_day, int now_s)
{
    if (!(s->days_mask & (1u << (api_day - 1)))) {
        return false;
    }
    /* REQ-FWS-02/05: janela [horário, horário + JANELA), nunca antes da hora. */
    int elapsed = now_s - (s->hour * 3600 + s->minute * 60);
    return elapsed >= 0 && elapsed < SCHEDULE_FIRE_WINDOW_S;
}

static bool already_fired(const feeder_state_t *state, int32_t id)
{
    for (uint8_t i = 0; i < state->fired_count; i++) {
        if (state->fired_ids[i] == id) {
            return true;
        }
    }
    return false;
}

static void mark_fired(feeder_state_t *state, int32_t id)
{
    if (state->fired_count < FEEDER_FIRED_MAX) {
        state->fired_ids[state->fired_count++] = id;
    }
}

bool feeder_should_fire(const schedule_list_t *list, const struct tm *now_local,
                        bool clock_valid, feeder_state_t *state, int32_t *fired_id)
{
    /* REQ-FWS-01: nunca decide com relógio não sincronizado. */
    if (!clock_valid || now_local->tm_year + 1900 < SCHEDULE_MIN_VALID_YEAR) {
        return false;
    }

    /* REQ-FWS-03: o controle de "já disparou" vale só para o dia local atual. */
    int32_t day_key = (int32_t)(now_local->tm_year + 1900) * 1000 + now_local->tm_yday;
    if (state->day_key != day_key) {
        state->day_key = day_key;
        state->fired_count = 0;
    }

    int api_day = api_day_from_tm(now_local);
    int now_s = now_local->tm_hour * 3600 + now_local->tm_min * 60 + now_local->tm_sec;

    /* REQ-FWS-04: o primeiro agendamento pendente dispara; os outros ficam
     * para a próxima checagem, a não ser que tenham o mesmo horário (Q4). */
    const schedule_t *match = NULL;
    for (size_t i = 0; i < list->count; i++) {
        const schedule_t *s = &list->items[i];
        if (!in_window(s, api_day, now_s) || already_fired(state, s->id)) {
            continue;
        }
        if (!match) {
            match = s;
        }
        if (s->hour == match->hour && s->minute == match->minute) {
            mark_fired(state, s->id);
        }
    }

    if (!match) {
        return false;
    }
    if (fired_id) {
        *fired_id = match->id;
    }
    return true;
}
