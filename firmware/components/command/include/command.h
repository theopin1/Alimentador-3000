/*
 * Comandos manuais vindos da API (spec 004).
 * Não depende de ESP-IDF, FreeRTOS nem hardware: roda também no computador.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define COMMAND_RESPONSE_MAX 512   /* buffer da resposta de GET /ingest/commands, com o '\0' */
#define COMMAND_HISTORY_MAX  8

typedef struct {
    int32_t  id;
    uint16_t portion_grams;
} feed_command_t;

/* Ids dos últimos comandos executados, para não repetir (REQ-FEED-09). */
typedef struct {
    int32_t done_ids[COMMAND_HISTORY_MAX];
    uint8_t next;
} command_history_t;

/* true se a resposta tiver um comando de alimentação válido; preenche *out. */
bool command_parse_json(const char *json, size_t len, feed_command_t *out);

bool command_already_done(const command_history_t *h, int32_t id);
void command_mark_done(command_history_t *h, int32_t id);

#ifdef __cplusplus
}
#endif
