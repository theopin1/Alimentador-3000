/* Testes do módulo feed_report (spec 009: specs/features/009-feeding-history.md). */
#include <string.h>

#include "feed_report.h"
#include "unity.h"

void setUp(void) {}
void tearDown(void) {}

/* 2026-12-01T11:00:05Z */
#define T0 ((time_t)1796122805)

static feed_report_t report(int32_t schedule_id, time_t at)
{
    feed_report_t r = { .schedule_id = schedule_id, .portion_grams = 40, .executed_at = at };
    return r;
}

/* AC-HIST-09 */
static void test_AC_HIST_09_builds_json_in_utc(void)
{
    feed_report_t r = report(5, T0);
    char buf[FEED_REPORT_JSON_MAX];
    size_t len = feed_report_json(&r, buf, sizeof buf);
    TEST_ASSERT_EQUAL_STRING(
        "{\"schedule_id\":5,\"portion_grams\":40,\"executed_at\":\"2026-12-01T11:00:05Z\",\"status\":\"success\"}",
        buf);
    TEST_ASSERT_EQUAL_size_t(strlen(buf), len);
}

/* AC-HIST-09: buffer pequeno demais não gera JSON cortado. */
static void test_AC_HIST_09_refuses_small_buffer(void)
{
    feed_report_t r = report(5, T0);
    char buf[20];
    TEST_ASSERT_EQUAL_size_t(0, feed_report_json(&r, buf, sizeof buf));
}

/* AC-HIST-10 */
static void test_AC_HIST_10_failed_send_keeps_same_report(void)
{
    feed_report_queue_t q = {0};
    feed_report_t in = report(5, T0), first, retry;
    feed_report_push(&q, &in);

    TEST_ASSERT_TRUE(feed_report_peek(&q, &first));   /* envio falhou: não faz pop */
    TEST_ASSERT_TRUE(feed_report_peek(&q, &retry));   /* nova tentativa */
    TEST_ASSERT_EQUAL_MEMORY(&first, &retry, sizeof first);
    TEST_ASSERT_EQUAL_INT32(5, retry.schedule_id);

    feed_report_pop(&q);                               /* API respondeu 201 */
    TEST_ASSERT_FALSE(feed_report_peek(&q, &retry));
}

/* AC-HIST-10: os registros saem na ordem em que entraram. */
static void test_AC_HIST_10_fifo_order(void)
{
    feed_report_queue_t q = {0};
    for (int32_t id = 1; id <= 3; id++) {
        feed_report_t r = report(id, T0 + id);
        feed_report_push(&q, &r);
    }
    feed_report_t out;
    for (int32_t id = 1; id <= 3; id++) {
        TEST_ASSERT_TRUE(feed_report_peek(&q, &out));
        TEST_ASSERT_EQUAL_INT32(id, out.schedule_id);
        feed_report_pop(&q);
    }
    TEST_ASSERT_FALSE(feed_report_peek(&q, &out));
}

/* AC-HIST-11 */
static void test_AC_HIST_11_full_queue_drops_oldest(void)
{
    feed_report_queue_t q = {0};
    for (int32_t id = 1; id <= FEED_REPORT_QUEUE_MAX + 1; id++) {
        feed_report_t r = report(id, T0 + id);
        feed_report_push(&q, &r);
    }
    TEST_ASSERT_EQUAL_UINT8(FEED_REPORT_QUEUE_MAX, q.count);

    feed_report_t out;
    for (int32_t id = 2; id <= FEED_REPORT_QUEUE_MAX + 1; id++) {   /* o 1 saiu */
        TEST_ASSERT_TRUE(feed_report_peek(&q, &out));
        TEST_ASSERT_EQUAL_INT32(id, out.schedule_id);
        feed_report_pop(&q);
    }
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_AC_HIST_09_builds_json_in_utc);
    RUN_TEST(test_AC_HIST_09_refuses_small_buffer);
    RUN_TEST(test_AC_HIST_10_failed_send_keeps_same_report);
    RUN_TEST(test_AC_HIST_10_fifo_order);
    RUN_TEST(test_AC_HIST_11_full_queue_drops_oldest);
    return UNITY_END();
}
