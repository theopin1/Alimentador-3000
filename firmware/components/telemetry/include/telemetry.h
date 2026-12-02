/*
 * Montagem da leitura de telemetria enviada à API (spec 002).
 * Não depende de ESP-IDF, FreeRTOS nem hardware: roda também no computador.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

#define TELEMETRY_JSON_MAX 160   /* tamanho do buffer para telemetry_json */

typedef struct {
    bool   has_distance;    /* false: HC-SR04 falhou */
    float  distance_cm;     /* do sensor até a ração */
    bool   has_climate;     /* false: DHT11 falhou */
    float  temperature_c;
    float  humidity_pct;
    bool   has_time;        /* false: relógio ainda não sincronizado */
    time_t read_at;         /* UTC */
} telemetry_sample_t;

/* Nível de ração em % (0 a 100) a partir da distância medida e da altura útil do reservatório. */
float telemetry_reservoir_percent(float distance_cm, float height_cm);

/* Monta o corpo de POST /ingest/telemetry. Sensores com falha viram null.
 * Retorna o tamanho escrito, ou 0 se não couber. */
size_t telemetry_json(const telemetry_sample_t *s, float height_cm, char *buf, size_t cap);

#ifdef __cplusplus
}
#endif
