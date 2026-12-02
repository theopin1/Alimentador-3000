/* Testes do módulo telemetry (spec 002: specs/features/002-telemetry-and-alerts.md). */
#include <string.h>

#include "telemetry.h"
#include "unity.h"

void setUp(void) {}
void tearDown(void) {}

#define HEIGHT_CM 14.0f              /* Q1: altura real do reservatório */
#define T0 ((time_t)1796122805)      /* 2026-12-01T11:00:05Z */

/* AC-TEL-13 */
static void test_AC_TEL_13_percent_from_distance(void)
{
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 100.0f, telemetry_reservoir_percent(0.0f, HEIGHT_CM));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 80.0f, telemetry_reservoir_percent(2.8f, HEIGHT_CM));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, telemetry_reservoir_percent(14.0f, HEIGHT_CM));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, telemetry_reservoir_percent(20.0f, HEIGHT_CM));   /* limitado em 0 */
}

/* AC-TEL-14 */
static void test_AC_TEL_14_failed_climate_sensor_sends_null(void)
{
    telemetry_sample_t s = { .has_distance = true, .distance_cm = 2.8f, .has_climate = false, .has_time = true, .read_at = T0 };
    char buf[TELEMETRY_JSON_MAX];
    size_t len = telemetry_json(&s, HEIGHT_CM, buf, sizeof buf);
    TEST_ASSERT_EQUAL_STRING(
        "{\"reservoir_level_percent\":80.0,\"temperature\":null,\"humidity\":null,\"read_at\":\"2026-12-01T11:00:05Z\"}",
        buf);
    TEST_ASSERT_EQUAL_size_t(strlen(buf), len);
    TEST_ASSERT_NULL(strstr(buf, "battery_voltage"));
    TEST_ASSERT_NULL(strstr(buf, "bowl_level_cm"));
}

/* AC-TEL-15 */
static void test_AC_TEL_15_failed_distance_sensor_keeps_climate(void)
{
    telemetry_sample_t s = { .has_distance = false, .has_climate = true,
                             .temperature_c = 24.1f, .humidity_pct = 55.0f, .has_time = true, .read_at = T0 };
    char buf[TELEMETRY_JSON_MAX];
    TEST_ASSERT_GREATER_THAN_size_t(0, telemetry_json(&s, HEIGHT_CM, buf, sizeof buf));
    TEST_ASSERT_EQUAL_STRING(
        "{\"reservoir_level_percent\":null,\"temperature\":24.1,\"humidity\":55.0,\"read_at\":\"2026-12-01T11:00:05Z\"}",
        buf);
}

/* AC-TEL-14: buffer pequeno demais não gera JSON cortado. */
static void test_AC_TEL_14_refuses_small_buffer(void)
{
    telemetry_sample_t s = { .has_distance = true, .distance_cm = 2.8f, .has_time = true, .read_at = T0 };
    char buf[30];
    TEST_ASSERT_EQUAL_size_t(0, telemetry_json(&s, HEIGHT_CM, buf, sizeof buf));
}

/* REQ-TEL-04: sem relógio sincronizado, read_at vai null e a API usa a hora de recebimento. */
static void test_AC_TEL_14_unsynced_clock_sends_null_read_at(void)
{
    telemetry_sample_t s = { .has_distance = true, .distance_cm = 7.0f, .has_climate = false,
                             .has_time = false, .read_at = 5 };   /* 1970 */
    char buf[TELEMETRY_JSON_MAX];
    TEST_ASSERT_GREATER_THAN_size_t(0, telemetry_json(&s, HEIGHT_CM, buf, sizeof buf));
    TEST_ASSERT_EQUAL_STRING(
        "{\"reservoir_level_percent\":50.0,\"temperature\":null,\"humidity\":null,\"read_at\":null}",
        buf);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_AC_TEL_13_percent_from_distance);
    RUN_TEST(test_AC_TEL_14_failed_climate_sensor_sends_null);
    RUN_TEST(test_AC_TEL_14_refuses_small_buffer);
    RUN_TEST(test_AC_TEL_14_unsynced_clock_sends_null_read_at);
    RUN_TEST(test_AC_TEL_15_failed_distance_sensor_keeps_climate);
    return UNITY_END();
}
