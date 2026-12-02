/* Testes do módulo schedule (spec 007: specs/features/007-firmware-schedule-trigger.md). */
#include <stdio.h>
#include <string.h>

#include "schedule.h"
#include "unity.h"

/* ---------- helpers ---------- */

enum { MON = 1, TUE, WED, THU, FRI, SAT, SUN };

/* Monta um horário local. api_day: 1 = segunda ... 7 = domingo. */
static struct tm at(int api_day, int hour, int min, int sec)
{
    struct tm t = {0};
    t.tm_year = 2026 - 1900;
    t.tm_yday = 100 + api_day;           /* dias diferentes => tm_yday diferentes */
    t.tm_wday = (api_day == 7) ? 0 : api_day;
    t.tm_hour = hour;
    t.tm_min  = min;
    t.tm_sec  = sec;
    return t;
}

static struct tm at_seconds(int api_day, int seconds_of_day)
{
    return at(api_day, seconds_of_day / 3600, (seconds_of_day / 60) % 60, seconds_of_day % 60);
}

static schedule_t sched(int32_t id, int hour, int minute, uint8_t days_mask)
{
    schedule_t s = { .id = id, .hour = (uint8_t)hour, .minute = (uint8_t)minute, .days_mask = days_mask };
    return s;
}

#define ALL_DAYS 0x7F
#define ONLY(day) ((uint8_t)(1u << ((day) - 1)))

/* Gera uma resposta no formato atual da API (model completo), com n agendamentos ativos. */
static size_t api_payload(char *buf, size_t cap, int n)
{
    size_t len = (size_t)snprintf(buf, cap, "{\"schedules\":[");
    for (int i = 0; i < n; i++) {
        len += (size_t)snprintf(buf + len, cap - len,
            "%s{\"id\":%d,\"device_id\":1,\"scheduled_time\":\"%02d:00:00\",\"portion_grams\":50,"
            "\"days_of_week\":[1,2,3,4,5,6,7],\"is_active\":true,"
            "\"created_at\":\"2026-11-30T18:34:33.000000Z\",\"updated_at\":\"2026-11-30T18:34:33.000000Z\"}",
            i ? "," : "", i + 1, i % 24);
    }
    len += (size_t)snprintf(buf + len, cap - len, "]}");
    return len;
}

/* Avalia a decisão a cada `step` segundos entre from e to (inclusive) e conta os disparos. */
static int count_fires(const schedule_list_t *list, int api_day, int from_s, int to_s, int step,
                       feeder_state_t *state)
{
    int fires = 0;
    for (int s = from_s; s <= to_s; s += step) {
        struct tm now = at_seconds(api_day, s);
        if (feeder_should_fire(list, &now, true, state, NULL)) {
            fires++;
        }
    }
    return fires;
}

void setUp(void) {}
void tearDown(void) {}

/* ---------- AC-FWS-02: disparo informa o agendamento ---------- */

/* AC-FWS-02 */
static void test_AC_FWS_02_reports_fired_schedule_id(void)
{
    schedule_list_t list = { .items = { sched(1, 8, 0, ALL_DAYS) }, .count = 1 };
    feeder_state_t st = {0};
    struct tm now = at(MON, 8, 0, 0);
    int32_t id = -1;
    TEST_ASSERT_TRUE(feeder_should_fire(&list, &now, true, &st, &id));
    TEST_ASSERT_EQUAL_INT32(1, id);
}

/* ---------- AC-FWS-01: relógio ---------- */

/* AC-FWS-01 */
static void test_AC_FWS_01_no_fire_when_clock_not_synced(void)
{
    schedule_list_t list = { .items = { sched(1, 8, 0, ALL_DAYS) }, .count = 1 };
    feeder_state_t st = {0};
    struct tm now = at(MON, 8, 0, 0);
    TEST_ASSERT_FALSE(feeder_should_fire(&list, &now, false, &st, NULL));
}

/* AC-FWS-01 */
static void test_AC_FWS_01_no_fire_when_year_before_2024(void)
{
    schedule_list_t list = { .items = { sched(1, 8, 0, ALL_DAYS) }, .count = 1 };
    feeder_state_t st = {0};
    struct tm now = at(THU, 8, 0, 0);
    now.tm_year = 70;   /* 1970: relógio nunca sincronizado */
    TEST_ASSERT_FALSE(feeder_should_fire(&list, &now, true, &st, NULL));
}

/* ---------- AC-FWS-02 a 05: janela de disparo ---------- */

static bool fires_at(const schedule_list_t *list, struct tm now)
{
    feeder_state_t fresh = {0};
    return feeder_should_fire(list, &now, true, &fresh, NULL);
}

/* AC-FWS-02 */
static void test_AC_FWS_02_fires_from_scheduled_time_until_window_end(void)
{
    schedule_list_t list = { .items = { sched(1, 8, 0, ONLY(MON)) }, .count = 1 };
    TEST_ASSERT_TRUE(fires_at(&list, at(MON, 8, 0, 0)));
    TEST_ASSERT_TRUE(fires_at(&list, at(MON, 8, 1, 59)));
}

/* AC-FWS-03 */
static void test_AC_FWS_03_no_fire_after_window(void)
{
    schedule_list_t list = { .items = { sched(1, 8, 0, ONLY(MON)) }, .count = 1 };
    TEST_ASSERT_FALSE(fires_at(&list, at(MON, 8, 2, 0)));
}

/* AC-FWS-04 */
static void test_AC_FWS_04_no_fire_on_other_weekday(void)
{
    schedule_list_t list = { .items = { sched(1, 8, 0, ONLY(MON)) }, .count = 1 };
    TEST_ASSERT_FALSE(fires_at(&list, at(TUE, 8, 0, 30)));
}

/* AC-FWS-05 */
static void test_AC_FWS_05_never_fires_before_scheduled_time(void)
{
    schedule_list_t list = { .items = { sched(1, 8, 0, ALL_DAYS) }, .count = 1 };
    TEST_ASSERT_FALSE(fires_at(&list, at(MON, 7, 59, 59)));
    TEST_ASSERT_FALSE(fires_at(&list, at(MON, 7, 59, 30)));
}

/* ---------- AC-FWS-06 a 10: no máximo uma vez por dia ---------- */

/* AC-FWS-06 */
static void test_AC_FWS_06_same_schedule_does_not_fire_twice_in_window(void)
{
    schedule_list_t list = { .items = { sched(1, 8, 0, ALL_DAYS) }, .count = 1 };
    feeder_state_t st = {0};
    struct tm t0 = at(MON, 8, 0, 5), t1 = at(MON, 8, 0, 10), t2 = at(MON, 8, 0, 40), t3 = at(MON, 8, 1, 30);
    TEST_ASSERT_TRUE(feeder_should_fire(&list, &t0, true, &st, NULL));
    TEST_ASSERT_FALSE(feeder_should_fire(&list, &t1, true, &st, NULL));
    TEST_ASSERT_FALSE(feeder_should_fire(&list, &t2, true, &st, NULL));
    TEST_ASSERT_FALSE(feeder_should_fire(&list, &t3, true, &st, NULL));
}

/* AC-FWS-07 */
static void test_AC_FWS_07_fires_again_next_day(void)
{
    schedule_list_t list = { .items = { sched(1, 8, 0, ALL_DAYS) }, .count = 1 };
    feeder_state_t st = {0};
    struct tm yesterday = at(MON, 8, 0, 5), today = at(TUE, 8, 0, 5);
    TEST_ASSERT_TRUE(feeder_should_fire(&list, &yesterday, true, &st, NULL));
    TEST_ASSERT_TRUE(feeder_should_fire(&list, &today, true, &st, NULL));
}

/* AC-FWS-08 */
static void test_AC_FWS_08_midnight_schedule(void)
{
    schedule_list_t list = { .items = { sched(1, 0, 0, ALL_DAYS) }, .count = 1 };
    feeder_state_t st = {0};
    struct tm before = at(SUN, 23, 59, 59), after = at(MON, 0, 0, 5);
    TEST_ASSERT_FALSE(feeder_should_fire(&list, &before, true, &st, NULL));
    TEST_ASSERT_TRUE(feeder_should_fire(&list, &after, true, &st, NULL));
}

/* AC-FWS-09 */
static void test_AC_FWS_09_adjacent_schedules_each_fire_once(void)
{
    schedule_list_t list = { .items = { sched(1, 8, 0, ALL_DAYS), sched(2, 8, 1, ALL_DAYS) }, .count = 2 };
    feeder_state_t st = {0};
    int32_t fired[4] = {0};
    int n = 0;
    for (int s = 7 * 3600 + 59 * 60 + 30; s <= 8 * 3600 + 3 * 60; s += 5) {
        struct tm now = at_seconds(MON, s);
        int32_t id = 0;
        if (feeder_should_fire(&list, &now, true, &st, &id) && n < 4) {
            fired[n++] = id;
        }
    }
    TEST_ASSERT_EQUAL_INT(2, n);
    TEST_ASSERT_EQUAL_INT32(1, fired[0]);
    TEST_ASSERT_EQUAL_INT32(2, fired[1]);
}

/* AC-FWS-10 */
static void test_AC_FWS_10_same_time_schedules_actuate_once(void)
{
    schedule_list_t list = { .items = { sched(1, 8, 0, ALL_DAYS), sched(2, 8, 0, ALL_DAYS) }, .count = 2 };
    feeder_state_t st = {0};
    TEST_ASSERT_EQUAL_INT(1, count_fires(&list, MON, 8 * 3600, 8 * 3600 + 3 * 60, 5, &st));
}

/* Dois agendamentos diferentes pendentes ao mesmo tempo (ex.: placa ocupada) não viram uma refeição só. */
static void test_AC_FWS_09_pending_different_times_fire_separately(void)
{
    schedule_list_t list = { .items = { sched(1, 8, 0, ALL_DAYS), sched(2, 8, 1, ALL_DAYS) }, .count = 2 };
    feeder_state_t st = {0};
    TEST_ASSERT_EQUAL_INT(2, count_fires(&list, MON, 8 * 3600 + 70, 8 * 3600 + 80, 5, &st));
}

/* ---------- AC-FWS-11 a 15: parse da resposta da API ---------- */

/* AC-FWS-11 */
static void test_AC_FWS_11_parses_20_schedules_in_current_api_format(void)
{
    static char payload[8192];
    size_t len = api_payload(payload, sizeof payload, 20);
    TEST_ASSERT_LESS_THAN_size_t(SCHEDULE_RESPONSE_MAX, len);   /* cabe no buffer HTTP */

    schedule_list_t list = {0};
    TEST_ASSERT_TRUE(schedule_parse_json(payload, len, &list));
    TEST_ASSERT_EQUAL_size_t(20, list.count);
    TEST_ASSERT_EQUAL_INT32(20, list.items[19].id);
}

/* AC-FWS-12 */
static void test_AC_FWS_12_ignores_inactive(void)
{
    const char *json = "{\"schedules\":["
        "{\"id\":1,\"scheduled_time\":\"08:00:00\",\"days_of_week\":[1],\"is_active\":true},"
        "{\"id\":2,\"scheduled_time\":\"12:30:00\",\"days_of_week\":[1],\"is_active\":false},"
        "{\"id\":3,\"scheduled_time\":\"18:15\",\"days_of_week\":[6,7],\"is_active\":true}]}";
    schedule_list_t list = {0};
    TEST_ASSERT_TRUE(schedule_parse_json(json, strlen(json), &list));
    TEST_ASSERT_EQUAL_size_t(2, list.count);
    TEST_ASSERT_EQUAL_INT32(1, list.items[0].id);
    TEST_ASSERT_EQUAL_INT32(3, list.items[1].id);
    TEST_ASSERT_EQUAL_UINT8(18, list.items[1].hour);
    TEST_ASSERT_EQUAL_UINT8(15, list.items[1].minute);
    TEST_ASSERT_EQUAL_HEX8(ONLY(SAT) | ONLY(SUN), list.items[1].days_mask);
}

/* AC-FWS-13 */
static void test_AC_FWS_13_skips_malformed_entries_keeps_valid(void)
{
    const char *json = "{\"schedules\":["
        "{\"id\":1,\"scheduled_time\":\"abc\",\"days_of_week\":[1],\"is_active\":true},"
        "{\"id\":2,\"scheduled_time\":\"25:00\",\"days_of_week\":[1],\"is_active\":true},"
        "{\"id\":3,\"scheduled_time\":\"08:60\",\"days_of_week\":[1],\"is_active\":true},"
        "{\"id\":4,\"scheduled_time\":\"08:00\",\"days_of_week\":[0,8],\"is_active\":true},"
        "{\"id\":5,\"scheduled_time\":\"08:00\",\"days_of_week\":[],\"is_active\":true},"
        "{\"id\":6,\"scheduled_time\":\"08:00\",\"is_active\":true},"
        "{\"scheduled_time\":\"08:00\",\"days_of_week\":[1],\"is_active\":true},"
        "{\"id\":7,\"scheduled_time\":\"07:45:00\",\"days_of_week\":[1,2],\"is_active\":true}]}";
    schedule_list_t list = {0};
    TEST_ASSERT_TRUE(schedule_parse_json(json, strlen(json), &list));
    TEST_ASSERT_EQUAL_size_t(1, list.count);
    TEST_ASSERT_EQUAL_INT32(7, list.items[0].id);
}

/* AC-FWS-14 */
static void test_AC_FWS_14_keeps_previous_list_on_bad_response(void)
{
    schedule_list_t list = { .items = { sched(1, 8, 0, ALL_DAYS), sched(2, 9, 0, ALL_DAYS) }, .count = 2 };
    const char *bad[] = { "{\"schedules\":[{\"id\":1", "{\"data\":[]}", "" };
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        TEST_ASSERT_FALSE(schedule_parse_json(bad[i], strlen(bad[i]), &list));
        TEST_ASSERT_EQUAL_size_t(2, list.count);
        TEST_ASSERT_EQUAL_INT32(2, list.items[1].id);
    }
}

/* AC-FWS-15 */
static void test_AC_FWS_15_empty_list_clears(void)
{
    schedule_list_t list = { .items = { sched(1, 8, 0, ALL_DAYS), sched(2, 9, 0, ALL_DAYS) }, .count = 2 };
    const char *json = "{\"schedules\":[]}";
    TEST_ASSERT_TRUE(schedule_parse_json(json, strlen(json), &list));
    TEST_ASSERT_EQUAL_size_t(0, list.count);
}

/* ---------- AC-FWS-16: reinício ---------- */

/* AC-FWS-16 */
static void test_AC_FWS_16_restored_state_prevents_second_feed(void)
{
    schedule_list_t list = { .items = { sched(1, 8, 0, ALL_DAYS) }, .count = 1 };
    feeder_state_t before = {0};
    struct tm t0 = at(MON, 8, 0, 5), t1 = at(MON, 8, 0, 40);
    TEST_ASSERT_TRUE(feeder_should_fire(&list, &t0, true, &before, NULL));

    unsigned char nvs[sizeof before];          /* simula gravar na flash e reiniciar */
    memcpy(nvs, &before, sizeof nvs);

    feeder_state_t after;
    TEST_ASSERT_TRUE(feeder_state_restore(nvs, sizeof nvs, &after));
    TEST_ASSERT_FALSE(feeder_should_fire(&list, &t1, true, &after, NULL));
}

/* AC-FWS-16: bloco inválido não pode bloquear nem causar disparo errado. */
static void test_AC_FWS_16_invalid_blob_gives_fresh_state(void)
{
    schedule_list_t list = { .items = { sched(1, 8, 0, ALL_DAYS) }, .count = 1 };
    feeder_state_t fired = {0};
    struct tm t0 = at(MON, 8, 0, 5);
    TEST_ASSERT_TRUE(feeder_should_fire(&list, &t0, true, &fired, NULL));

    feeder_state_t out;
    /* tamanho diferente (versão antiga do firmware) */
    TEST_ASSERT_FALSE(feeder_state_restore(&fired, sizeof fired - 4, &out));
    TEST_ASSERT_EQUAL_UINT8(0, out.fired_count);

    /* contagem impossível (corrompido) */
    feeder_state_t corrupt = fired;
    corrupt.fired_count = 255;
    TEST_ASSERT_FALSE(feeder_state_restore(&corrupt, sizeof corrupt, &out));
    TEST_ASSERT_EQUAL_UINT8(0, out.fired_count);

    /* versão diferente */
    feeder_state_t other = fired;
    other.version = (uint8_t)(FEEDER_STATE_VERSION + 1);
    TEST_ASSERT_FALSE(feeder_state_restore(&other, sizeof other, &out));
    TEST_ASSERT_EQUAL_UINT8(0, out.fired_count);
}

/* ---------- AC-HIST-12 (spec 009): porção do agendamento ---------- */

/* AC-HIST-12 */
static void test_AC_HIST_12_parses_portion_with_default(void)
{
    const char *json = "{\"schedules\":["
        "{\"id\":1,\"scheduled_time\":\"08:00\",\"portion_grams\":40,\"days_of_week\":[1],\"is_active\":true},"
        "{\"id\":2,\"scheduled_time\":\"12:00\",\"days_of_week\":[1],\"is_active\":true}]}";
    schedule_list_t list = {0};
    TEST_ASSERT_TRUE(schedule_parse_json(json, strlen(json), &list));
    TEST_ASSERT_EQUAL_size_t(2, list.count);
    TEST_ASSERT_EQUAL_UINT16(40, list.items[0].portion_grams);
    TEST_ASSERT_EQUAL_UINT16(SCHEDULE_DEFAULT_PORTION_GRAMS, list.items[1].portion_grams);
    TEST_ASSERT_EQUAL_UINT16(50, SCHEDULE_DEFAULT_PORTION_GRAMS);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_AC_FWS_01_no_fire_when_clock_not_synced);
    RUN_TEST(test_AC_FWS_01_no_fire_when_year_before_2024);
    RUN_TEST(test_AC_FWS_02_reports_fired_schedule_id);
    RUN_TEST(test_AC_FWS_02_fires_from_scheduled_time_until_window_end);
    RUN_TEST(test_AC_FWS_03_no_fire_after_window);
    RUN_TEST(test_AC_FWS_04_no_fire_on_other_weekday);
    RUN_TEST(test_AC_FWS_05_never_fires_before_scheduled_time);
    RUN_TEST(test_AC_FWS_06_same_schedule_does_not_fire_twice_in_window);
    RUN_TEST(test_AC_FWS_07_fires_again_next_day);
    RUN_TEST(test_AC_FWS_08_midnight_schedule);
    RUN_TEST(test_AC_FWS_09_adjacent_schedules_each_fire_once);
    RUN_TEST(test_AC_FWS_09_pending_different_times_fire_separately);
    RUN_TEST(test_AC_FWS_10_same_time_schedules_actuate_once);
    RUN_TEST(test_AC_FWS_11_parses_20_schedules_in_current_api_format);
    RUN_TEST(test_AC_FWS_12_ignores_inactive);
    RUN_TEST(test_AC_FWS_13_skips_malformed_entries_keeps_valid);
    RUN_TEST(test_AC_FWS_14_keeps_previous_list_on_bad_response);
    RUN_TEST(test_AC_FWS_15_empty_list_clears);
    RUN_TEST(test_AC_FWS_16_restored_state_prevents_second_feed);
    RUN_TEST(test_AC_FWS_16_invalid_blob_gives_fresh_state);
    RUN_TEST(test_AC_HIST_12_parses_portion_with_default);
    return UNITY_END();
}
