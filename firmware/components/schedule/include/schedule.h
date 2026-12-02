/*
 * Lógica pura de agendamentos do alimentador (spec 007).
 * Não depende de ESP-IDF, FreeRTOS nem hardware: roda também no computador.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SCHEDULE_MAX            20     /* igual ao limite da API por dispositivo */
/* Buffer da resposta HTTP, com o '\0'. 20 agendamentos no formato completo
 * da API ocupam ~4,1 KB; a folga cobre ids e datas maiores. */
#define SCHEDULE_RESPONSE_MAX   6144
#define SCHEDULE_DEFAULT_PORTION_GRAMS 50   /* igual ao padrão da API */
#define SCHEDULE_FIRE_WINDOW_S  120    /* Q1: dispara até 2 min depois do horário */
#define SCHEDULE_MIN_VALID_YEAR 2024   /* antes disso o relógio não foi sincronizado */

typedef struct {
    int32_t id;
    uint8_t hour;
    uint8_t minute;
    uint8_t days_mask;   /* bit 0 = segunda ... bit 6 = domingo */
    uint16_t portion_grams;
} schedule_t;

typedef struct {
    schedule_t items[SCHEDULE_MAX];
    size_t     count;
} schedule_list_t;

#define FEEDER_FIRED_MAX (2 * SCHEDULE_MAX)  /* folga para a lista mudar durante o dia */

/* Lembra o que já disparou no dia local atual. Estrutura simples (sem ponteiros),
 * para poder ser gravada e restaurada da NVS como um bloco de bytes. */
#define FEEDER_STATE_VERSION 1   /* mude se o formato de feeder_state_t mudar */

typedef struct {
    uint8_t version;
    int32_t day_key;                       /* ano * 1000 + dia do ano; 0 = nenhum */
    uint8_t fired_count;
    int32_t fired_ids[FEEDER_FIRED_MAX];
} feeder_state_t;

/* Lê a resposta de GET /api/v1/ingest/schedules.
 * Retorna true e substitui *out se o JSON for válido; mantém *out intacto se não for. */
bool schedule_parse_json(const char *json, size_t len, schedule_list_t *out);

/* Decide se algum agendamento deve disparar agora e atualiza o estado.
 * Em caso de disparo, *fired_id recebe o id do agendamento (pode ser NULL). */
bool feeder_should_fire(const schedule_list_t *list, const struct tm *now_local,
                        bool clock_valid, feeder_state_t *state, int32_t *fired_id);

/* Restaura o estado gravado na NVS (REQ-FWS-10). Se o bloco for de outro
 * tamanho, de outra versão ou estiver corrompido, zera *out e retorna false. */
bool feeder_state_restore(const void *blob, size_t len, feeder_state_t *out);

#ifdef __cplusplus
}
#endif
