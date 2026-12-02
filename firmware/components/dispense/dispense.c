#include "dispense.h"

uint32_t dispense_duration_ms(uint16_t grams, float level_percent,
                              uint32_t ms_per_gram, uint8_t comp_pct)
{
    if (grams == 0 || ms_per_gram == 0) {
        return 0;
    }

    /* Fluxo relativo: 1.0 pela metade; cheio sai mais rápido, vazio mais devagar. */
    float flow = 1.0f;
    if (level_percent >= 0.0f) {
        float level = level_percent > 100.0f ? 100.0f : level_percent;
        flow = 1.0f + ((float)comp_pct / 100.0f) * ((level - 50.0f) / 50.0f);
        if (flow < 0.1f) {
            flow = 0.1f;
        }
    }

    float ms = (float)grams * (float)ms_per_gram / flow;
    if (ms < (float)DISPENSE_MIN_MS) {
        return DISPENSE_MIN_MS;
    }
    if (ms > (float)DISPENSE_MAX_MS) {
        return DISPENSE_MAX_MS;
    }
    return (uint32_t)(ms + 0.5f);
}
