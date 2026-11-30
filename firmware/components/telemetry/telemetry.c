#include "telemetry.h"

#include <stdio.h>

float telemetry_reservoir_percent(float distance_cm, float height_cm)
{
    if (height_cm <= 0.0f) {
        return 0.0f;
    }
    float percent = (height_cm - distance_cm) / height_cm * 100.0f;
    if (percent < 0.0f) {
        return 0.0f;      /* distância maior que a altura: reservatório vazio */
    }
    if (percent > 100.0f) {
        return 100.0f;
    }
    return percent;
}

/* Escreve um número com 1 casa ou "null" em out (que tem pelo menos 16 bytes). */
static void number_or_null(char *out, size_t cap, bool present, float value)
{
    if (present) {
        snprintf(out, cap, "%.1f", (double)value);
    } else {
        snprintf(out, cap, "null");
    }
}

size_t telemetry_json(const telemetry_sample_t *s, float height_cm, char *buf, size_t cap)
{
    if (cap == 0) {
        return 0;
    }

    /* "2026-12-01T11:00:05Z" entre aspas, ou null sem relógio sincronizado (REQ-TEL-04). */
    char when[sizeof "\"2026-12-01T11:00:05Z\""] = "null";
    if (s->has_time) {
        struct tm utc;
        if (!gmtime_r(&s->read_at, &utc) ||
            strftime(when, sizeof when, "\"%Y-%m-%dT%H:%M:%SZ\"", &utc) == 0) {
            return 0;
        }
    }

    char level[16], temperature[16], humidity[16];
    number_or_null(level, sizeof level, s->has_distance,
                   s->has_distance ? telemetry_reservoir_percent(s->distance_cm, height_cm) : 0.0f);
    number_or_null(temperature, sizeof temperature, s->has_climate, s->temperature_c);
    number_or_null(humidity, sizeof humidity, s->has_climate, s->humidity_pct);

    int n = snprintf(buf, cap,
                     "{\"reservoir_level_percent\":%s,\"temperature\":%s,\"humidity\":%s,\"read_at\":%s}",
                     level, temperature, humidity, when);
    if (n < 0 || (size_t)n >= cap) {     /* não cabe: nada de JSON cortado */
        buf[0] = '\0';
        return 0;
    }
    return (size_t)n;
}
