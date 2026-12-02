/*
 * Filtros e decodificação dos sensores (spec 008).
 * Não depende de ESP-IDF, FreeRTOS nem hardware: roda também no computador.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SENSORS_ULTRASONIC_SAMPLES   5   /* Q1: medições por leitura do nível */
#define SENSORS_ULTRASONIC_MIN_VALID 3   /* abaixo disso, a leitura é falha */
#define SENSORS_DHT11_BIT_ONE_US     50  /* pulso alto >= 50 µs é bit 1 (0: ~27 µs, 1: ~70 µs) */

/* Mediana das medições >= 0. false se houver menos de SENSORS_ULTRASONIC_MIN_VALID válidas. */
bool sensors_distance_median(const float samples[], size_t n, float *out_cm);

/* Monta os 5 bytes do DHT11 a partir das durações dos 40 pulsos altos, em µs. */
void sensors_dht11_bytes_from_pulses(const uint16_t high_us[40], uint8_t out[5]);

/* Valida checksum, quadro zerado e faixas do DHT11 (0–50 °C, 20–90%).
 * Em caso de sucesso, preenche temperatura (com o decimal) e umidade. */
bool sensors_dht11_decode(const uint8_t data[5], float *temperature_c, float *humidity_pct);

#ifdef __cplusplus
}
#endif
