/* Converte gramas de ração em tempo de motor ligado.
 *
 * Calibração (teste real): ~10 g em 3 s com o reservatório pela metade,
 * um pouco mais com ele cheio e um pouco menos quase vazio. Por isso o
 * tempo base (ms por grama) é corrigido pelo nível do reservatório. */
#pragma once

#include <stdint.h>

#define DISPENSE_MIN_MS 300u      /* abaixo disso o motor mal gira */
#define DISPENSE_MAX_MS 180000u   /* trava de segurança: 3 min */

/* grams:         quantidade pedida (0 vira 0 ms)
 * level_percent: nível do reservatório (0–100), ou negativo se desconhecido
 * ms_per_gram:   tempo por grama com o reservatório pela metade
 * comp_pct:      quanto o fluxo muda entre a metade e cheio/vazio (ex.: 15 = ±15 %) */
uint32_t dispense_duration_ms(uint16_t grams, float level_percent,
                              uint32_t ms_per_gram, uint8_t comp_pct);
