#include "schedule.h"

#include <stdio.h>
#include <string.h>

#include "cJSON.h"

/* tm_wday: 0 = domingo ... 6 = sábado.  API: 1 = segunda ... 7 = domingo. */
static int api_day_from_tm(const struct tm *t)
{
    return (t->tm_wday == 0) ? 7 : t->tm_wday;
}

/* Aceita "HH:MM" ou "HH:MM:SS", com hora 0-23 e minuto 0-59. */
static bool parse_time(const char *str, uint8_t *hour, uint8_t *minute)
{
    int h = -1, m = -1, sec = 0, consumed = 0;
    if (sscanf(str, "%2d:%2d%n", &h, &m, &consumed) != 2) {
        return false;
    }
    if (str[consumed] == ':') {
        int more = 0;
        if (sscanf(str + consumed, ":%2d%n", &sec, &more) != 1) {
            return false;
        }
        consumed += more;
    }
    if (str[consumed] != '\0' || h < 0 || h > 23 || m < 0 || m > 59 || sec < 0 || sec > 59) {
        return false;
    }
    *hour = (uint8_t)h;
    *minute = (uint8_t)m;
    return true;
}

/* Converte [1..7] em máscara de bits. Qualquer valor fora do intervalo invalida a lista. */
static bool parse_days(const cJSON *days, uint8_t *mask)
{
    if (!cJSON_IsArray(days)) {
        return false;
    }
    uint8_t result = 0;
    const cJSON *day;
    cJSON_ArrayForEach(day, days) {
        if (!cJSON_IsNumber(day) || day->valueint < 1 || day->valueint > 7) {
            return false;
        }
        result |= (uint8_t)(1u << (day->valueint - 1));
    }
    *mask = result;
    return result != 0;
}

/* REQ-FWS-08: um item inválido é descartado sem afetar os outros. */
static bool parse_item(const cJSON *item, schedule_t *out)
{
    const cJSON *id = cJSON_GetObjectItem(item, "id");
    const cJSON *time_str = cJSON_GetObjectItem(item, "scheduled_time");

    if (!cJSON_IsTrue(cJSON_GetObjectItem(item, "is_active"))) {
        return false;
    }
    if (!cJSON_IsNumber(id) || id->valueint <= 0 || !cJSON_IsString(time_str)) {
        return false;
    }

    schedule_t s = { .id = (int32_t)id->valueint };
    if (!parse_time(time_str->valuestring, &s.hour, &s.minute) ||
        !parse_days(cJSON_GetObjectItem(item, "days_of_week"), &s.days_mask)) {
        return false;
    }
    /* REQ-HIST-01: a porção vai no registro da refeição; padrão da API se faltar. */
    const cJSON *portion = cJSON_GetObjectItem(item, "portion_grams");
    s.portion_grams = (cJSON_IsNumber(portion) && portion->valueint > 0 && portion->valueint <= UINT16_MAX)
                          ? (uint16_t)portion->valueint
                          : SCHEDULE_DEFAULT_PORTION_GRAMS;

    *out = s;
    return true;
}

bool schedule_parse_json(const char *json, size_t len, schedule_list_t *out)
{
    cJSON *root = cJSON_ParseWithLength(json, len);
    if (!root) {
        return false;   /* REQ-FWS-06: mantém a lista anterior */
    }

    const cJSON *arr = cJSON_GetObjectItem(root, "schedules");
    if (!cJSON_IsArray(arr)) {
        cJSON_Delete(root);
        return false;
    }

    schedule_list_t list = {0};
    const cJSON *item;
    cJSON_ArrayForEach(item, arr) {
        if (list.count >= SCHEDULE_MAX) {
            break;
        }
        if (parse_item(item, &list.items[list.count])) {
            list.count++;
        }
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
    if (state->version != FEEDER_STATE_VERSION || state->day_key != day_key) {
        memset(state, 0, sizeof *state);
        state->version = FEEDER_STATE_VERSION;
        state->day_key = day_key;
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

bool feeder_state_restore(const void *blob, size_t len, feeder_state_t *out)
{
    memset(out, 0, sizeof *out);
    if (!blob || len != sizeof *out) {
        return false;
    }

    feeder_state_t candidate;
    memcpy(&candidate, blob, sizeof candidate);
    if (candidate.version != FEEDER_STATE_VERSION || candidate.fired_count > FEEDER_FIRED_MAX) {
        return false;
    }
    *out = candidate;
    return true;
}
