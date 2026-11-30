/* Testes do módulo sensors (spec 008: specs/features/008-firmware-sensors.md). */
#include "sensors.h"
#include "unity.h"

void setUp(void) {}
void tearDown(void) {}

/* ---------- nível (HC-SR04) ---------- */

/* AC-SEN-01 */
static void test_AC_SEN_01_median_discards_false_echo(void)
{
    const float samples[] = { 7.0f, 7.1f, 6.9f, 40.0f, 7.0f };
    float cm = -1;
    TEST_ASSERT_TRUE(sensors_distance_median(samples, 5, &cm));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 7.0f, cm);
}

/* AC-SEN-02 */
static void test_AC_SEN_02_median_of_valid_samples(void)
{
    const float samples[] = { 8.0f, -1.0f, 7.0f, -1.0f, 9.0f };
    float cm = -1;
    TEST_ASSERT_TRUE(sensors_distance_median(samples, 5, &cm));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 8.0f, cm);
}

/* AC-SEN-03 */
static void test_AC_SEN_03_too_few_valid_samples_fail(void)
{
    const float samples[] = { 8.0f, -1.0f, -1.0f, -1.0f, 9.0f };
    float cm = 123.0f;
    TEST_ASSERT_FALSE(sensors_distance_median(samples, 5, &cm));
}

/* ---------- DHT11 ---------- */

/* Converte 5 bytes em pulsos: bit 1 = 70 µs, bit 0 = 26 µs. */
static void pulses_for(const uint8_t bytes[5], uint16_t pulses[40])
{
    for (int i = 0; i < 40; i++) {
        pulses[i] = (bytes[i / 8] & (0x80 >> (i % 8))) ? 70 : 26;
    }
}

/* AC-SEN-04 */
static void test_AC_SEN_04_bits_from_pulse_widths(void)
{
    const uint8_t sent[5] = { 55, 0, 24, 3, 82 };
    uint16_t pulses[40];
    pulses_for(sent, pulses);
    pulses[9] = 48;   /* bit 0 esticado pelo ruído continua 0 */
    pulses[2] = 52;   /* bit 1 encurtado continua 1 (55 = 0b00110111: bit 2 é 1) */

    uint8_t got[5];
    sensors_dht11_bytes_from_pulses(pulses, got);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(sent, got, 5);
}

/* AC-SEN-05 */
static void test_AC_SEN_05_decodes_valid_frame_with_decimal(void)
{
    const uint8_t frame[5] = { 55, 0, 24, 3, 82 };
    float t = 0, h = 0;
    TEST_ASSERT_TRUE(sensors_dht11_decode(frame, &t, &h));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 24.3f, t);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 55.0f, h);
}

/* AC-SEN-06 */
static void test_AC_SEN_06_rejects_bad_checksum(void)
{
    const uint8_t frame[5] = { 55, 0, 24, 3, 81 };
    float t = 0, h = 0;
    TEST_ASSERT_FALSE(sensors_dht11_decode(frame, &t, &h));
}

/* AC-SEN-07 */
static void test_AC_SEN_07_rejects_all_zero_frame(void)
{
    const uint8_t frame[5] = { 0, 0, 0, 0, 0 };
    float t = 1, h = 1;
    TEST_ASSERT_FALSE(sensors_dht11_decode(frame, &t, &h));
}

/* AC-SEN-08 */
static void test_AC_SEN_08_rejects_out_of_range(void)
{
    const uint8_t hot[5]  = { 50, 0, 60, 0, 110 };
    const uint8_t dry[5]  = { 5, 0, 24, 0, 29 };
    const uint8_t damp[5] = { 95, 0, 24, 0, 119 };
    float t, h;
    TEST_ASSERT_FALSE(sensors_dht11_decode(hot, &t, &h));
    TEST_ASSERT_FALSE(sensors_dht11_decode(dry, &t, &h));
    TEST_ASSERT_FALSE(sensors_dht11_decode(damp, &t, &h));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_AC_SEN_01_median_discards_false_echo);
    RUN_TEST(test_AC_SEN_02_median_of_valid_samples);
    RUN_TEST(test_AC_SEN_03_too_few_valid_samples_fail);
    RUN_TEST(test_AC_SEN_04_bits_from_pulse_widths);
    RUN_TEST(test_AC_SEN_05_decodes_valid_frame_with_decimal);
    RUN_TEST(test_AC_SEN_06_rejects_bad_checksum);
    RUN_TEST(test_AC_SEN_07_rejects_all_zero_frame);
    RUN_TEST(test_AC_SEN_08_rejects_out_of_range);
    return UNITY_END();
}
