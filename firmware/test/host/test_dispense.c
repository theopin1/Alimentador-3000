/* Testes do módulo dispense (gramas -> tempo de motor). */
#include "dispense.h"
#include "unity.h"

void setUp(void) {}
void tearDown(void) {}

/* Calibração: 10 g ≈ 3 s com o reservatório pela metade. */
static void test_10g_at_half_level_is_3s(void)
{
    TEST_ASSERT_EQUAL_UINT32(3000, dispense_duration_ms(10, 50.0f, 300, 15));
}

static void test_unknown_level_uses_base_rate(void)
{
    TEST_ASSERT_EQUAL_UINT32(6000, dispense_duration_ms(20, -1.0f, 300, 15));
}

static void test_full_reservoir_runs_shorter_empty_runs_longer(void)
{
    uint32_t full  = dispense_duration_ms(10, 100.0f, 300, 15);
    uint32_t half  = dispense_duration_ms(10, 50.0f, 300, 15);
    uint32_t empty = dispense_duration_ms(10, 0.0f, 300, 15);
    TEST_ASSERT_TRUE(full < half);
    TEST_ASSERT_TRUE(empty > half);
    TEST_ASSERT_EQUAL_UINT32(2609, full);   /* 3000 / 1.15 */
    TEST_ASSERT_EQUAL_UINT32(3529, empty);  /* 3000 / 0.85 */
}

static void test_no_compensation_ignores_level(void)
{
    TEST_ASSERT_EQUAL_UINT32(3000, dispense_duration_ms(10, 100.0f, 300, 0));
    TEST_ASSERT_EQUAL_UINT32(3000, dispense_duration_ms(10, 0.0f, 300, 0));
}

static void test_limits(void)
{
    TEST_ASSERT_EQUAL_UINT32(0, dispense_duration_ms(0, 50.0f, 300, 15));
    TEST_ASSERT_EQUAL_UINT32(DISPENSE_MIN_MS, dispense_duration_ms(1, 50.0f, 100, 15));
    TEST_ASSERT_EQUAL_UINT32(DISPENSE_MAX_MS, dispense_duration_ms(500, 0.0f, 2000, 15));
    /* nível acima de 100 % conta como 100 % */
    TEST_ASSERT_EQUAL_UINT32(dispense_duration_ms(10, 100.0f, 300, 15),
                             dispense_duration_ms(10, 130.0f, 300, 15));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_10g_at_half_level_is_3s);
    RUN_TEST(test_unknown_level_uses_base_rate);
    RUN_TEST(test_full_reservoir_runs_shorter_empty_runs_longer);
    RUN_TEST(test_no_compensation_ignores_level);
    RUN_TEST(test_limits);
    return UNITY_END();
}
