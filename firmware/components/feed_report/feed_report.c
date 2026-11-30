#include "feed_report.h"

#include <stdio.h>

void feed_report_push(feed_report_queue_t *q, const feed_report_t *r)
{
    if (q->count == FEED_REPORT_QUEUE_MAX) {          /* REQ-HIST-03: sai o mais antigo */
        q->head = (uint8_t)((q->head + 1) % FEED_REPORT_QUEUE_MAX);
        q->count--;
    }
    q->items[(q->head + q->count) % FEED_REPORT_QUEUE_MAX] = *r;
    q->count++;
}

bool feed_report_peek(const feed_report_queue_t *q, feed_report_t *out)
{
    if (q->count == 0) {
        return false;
    }
    *out = q->items[q->head];
    return true;
}

void feed_report_pop(feed_report_queue_t *q)
{
    if (q->count == 0) {
        return;
    }
    q->head = (uint8_t)((q->head + 1) % FEED_REPORT_QUEUE_MAX);
    q->count--;
}

size_t feed_report_json(const feed_report_t *r, char *buf, size_t cap)
{
    struct tm utc;
    char when[sizeof "2026-12-01T11:00:05Z"];
    if (cap == 0 || !gmtime_r(&r->executed_at, &utc) ||
        strftime(when, sizeof when, "%Y-%m-%dT%H:%M:%SZ", &utc) == 0) {
        return 0;
    }

    int n = snprintf(buf, cap,
                     "{\"schedule_id\":%ld,\"portion_grams\":%u,\"executed_at\":\"%s\",\"status\":\"success\"}",
                     (long)r->schedule_id, (unsigned)r->portion_grams, when);
    if (n < 0 || (size_t)n >= cap) {     /* não cabe: nada de JSON cortado */
        buf[0] = '\0';
        return 0;
    }
    return (size_t)n;
}
