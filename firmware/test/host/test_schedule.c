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

/* ---------- caracterização do comportamento atual (antes das correções) ---------- */

static void test_char_fires_on_scheduled_minute(void)
{
    schedule_list_t list = { .items = { sched(1, 8, 0, ALL_DAYS) }, .count = 1 };
    feeder_state_t st = {0};
    struct tm now = at(MON, 8, 0, 0);
    int32_t id = -1;
    TEST_ASSERT_TRUE(feeder_should_fire(&list, &now, true, &st, &id));
    TEST_ASSERT_EQUAL_INT32(1, id);
}

static void test_char_parse_loads_only_active(void)
{
    const char *json = "{\"schedules\":["
        "{\"id\":1,\"scheduled_time\":\"08:00:00\",\"days_of_week\":[1],\"is_active\":true},"
        "{\"id\":2,\"scheduled_time\":\"12:30:00\",\"days_of_week\":[1],\"is_active\":false}]}";
    schedule_list_t list = {0};
    TEST_ASSERT_TRUE(schedule_parse_json(json, strlen(json), &list));
    TEST_ASSERT_EQUAL_size_t(1, list.count);
    TEST_ASSERT_EQUAL_UINT8(8, list.items[0].hour);
}

/* P1: com 5 agendamentos a resposta não cabe no buffer, é cortada e o parse falha. */
static void test_char_P1_five_schedules_overflow_buffer(void)
{
    static char payload[8192];
    size_t len = api_payload(payload, sizeof payload, 5);
    TEST_ASSERT_GREATER_THAN_size_t(SCHEDULE_RESPONSE_MAX - 1, len);

    schedule_list_t list = {0};
    TEST_ASSERT_FALSE(schedule_parse_json(payload, SCHEDULE_RESPONSE_MAX - 1, &list));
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

/* P3: 08:00 e 08:01 se anulam; só um disparo. */
static void test_char_P3_adjacent_schedules_fire_once(void)
{
    schedule_list_t list = { .items = { sched(1, 8, 0, ALL_DAYS), sched(2, 8, 1, ALL_DAYS) }, .count = 2 };
    feeder_state_t st = {0};
    TEST_ASSERT_EQUAL_INT(1, count_fires(&list, MON, 7 * 3600 + 59 * 60 + 30, 8 * 3600 + 3 * 60, 5, &st));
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

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_char_fires_on_scheduled_minute);
    RUN_TEST(test_char_parse_loads_only_active);
    RUN_TEST(test_char_P1_five_schedules_overflow_buffer);
    RUN_TEST(test_AC_FWS_01_no_fire_when_clock_not_synced);
    RUN_TEST(test_AC_FWS_01_no_fire_when_year_before_2024);
    RUN_TEST(test_char_P3_adjacent_schedules_fire_once);
    RUN_TEST(test_AC_FWS_02_fires_from_scheduled_time_until_window_end);
    RUN_TEST(test_AC_FWS_03_no_fire_after_window);
    RUN_TEST(test_AC_FWS_04_no_fire_on_other_weekday);
    RUN_TEST(test_AC_FWS_05_never_fires_before_scheduled_time);
    return UNITY_END();
}
