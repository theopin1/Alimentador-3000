/*
 * Registros de refeições agendadas a enviar para a API (spec 009).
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

#define FEED_REPORT_QUEUE_MAX 8    /* Q1: só RAM, os 8 mais recentes */
#define FEED_REPORT_JSON_MAX  128  /* tamanho do buffer para feed_report_json */

typedef struct {
    int32_t  schedule_id;
    uint16_t portion_grams;
    time_t   executed_at;          /* UTC */
} feed_report_t;

/* Fila circular: head aponta para o registro mais antigo. */
typedef struct {
    feed_report_t items[FEED_REPORT_QUEUE_MAX];
    uint8_t head;
    uint8_t count;
} feed_report_queue_t;

/* Enfileira; se a fila estiver cheia, descarta o mais antigo (REQ-HIST-03). */
void feed_report_push(feed_report_queue_t *q, const feed_report_t *r);

/* Copia o mais antigo para *out sem removê-lo. false se a fila estiver vazia. */
bool feed_report_peek(const feed_report_queue_t *q, feed_report_t *out);

/* Remove o mais antigo (depois de a API confirmar o recebimento). */
void feed_report_pop(feed_report_queue_t *q);

/* Monta o corpo de POST /ingest/events. Retorna o tamanho escrito, ou 0 se não couber. */
size_t feed_report_json(const feed_report_t *r, char *buf, size_t cap);

#ifdef __cplusplus
}
#endif
