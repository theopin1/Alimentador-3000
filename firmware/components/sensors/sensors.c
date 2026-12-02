#include "sensors.h"

#include <string.h>

bool sensors_distance_median(const float samples[], size_t n, float *out_cm)
{
    /* REQ-SEN-01/02: só medições válidas (>= 0) entram na mediana. */
    float valid[SENSORS_ULTRASONIC_SAMPLES * 2];
    size_t count = 0;
    for (size_t i = 0; i < n && count < sizeof valid / sizeof valid[0]; i++) {
        if (samples[i] >= 0.0f) {
            valid[count++] = samples[i];
        }
    }
    if (count < SENSORS_ULTRASONIC_MIN_VALID) {
        return false;
    }

    /* Ordenação por inserção: no máximo 10 valores. */
    for (size_t i = 1; i < count; i++) {
        float v = valid[i];
        size_t j = i;
        while (j > 0 && valid[j - 1] > v) {
            valid[j] = valid[j - 1];
            j--;
        }
        valid[j] = v;
    }

    *out_cm = (count % 2) ? valid[count / 2]
                          : (valid[count / 2 - 1] + valid[count / 2]) / 2.0f;
    return true;
}

void sensors_dht11_bytes_from_pulses(const uint16_t high_us[40], uint8_t out[5])
{
    /* REQ-SEN-04: o bit é decidido pela duração do pulso alto, não por uma amostra fixa. */
    memset(out, 0, 5);
    for (int i = 0; i < 40; i++) {
        if (high_us[i] >= SENSORS_DHT11_BIT_ONE_US) {
            out[i / 8] |= (uint8_t)(0x80 >> (i % 8));
        }
    }
}

bool sensors_dht11_decode(const uint8_t data[5], float *temperature_c, float *humidity_pct)
{
    /* REQ-SEN-05: checksum, quadro zerado (linha presa em nível baixo) e faixas do sensor. */
    if (data[4] != (uint8_t)(data[0] + data[1] + data[2] + data[3])) {
        return false;
    }
    if ((data[0] | data[1] | data[2] | data[3] | data[4]) == 0) {
        return false;
    }

    float humidity = (float)data[0];
    float temperature = (float)data[2] + (float)(data[3] & 0x0F) / 10.0f;   /* REQ-SEN-06 */

    if (humidity < 20.0f || humidity > 90.0f || temperature < 0.0f || temperature > 50.0f) {
        return false;
    }

    *temperature_c = temperature;
    *humidity_pct = humidity;
    return true;
}
