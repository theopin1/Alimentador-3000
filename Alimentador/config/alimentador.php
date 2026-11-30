<?php

/*
| Configuração do domínio do Alimentador 3000 (spec 002).
| Todos os valores podem ser trocados por variável de ambiente.
*/

return [

    // Altura útil do reservatório (Q1 da spec 002). Usada só para converter
    // leituras antigas que chegam em cm; o firmware novo já envia porcentagem.
    'reservoir_height_cm' => (float) env('ALIMENTADOR_RESERVOIR_HEIGHT_CM', 14),

    // Limites dos alertas e a margem para resolvê-los (histerese).
    'alerts' => [
        'low_reservoir_percent' => (float) env('ALIMENTADOR_ALERT_LOW_RESERVOIR_PERCENT', 15),
        'low_reservoir_clear_percent' => (float) env('ALIMENTADOR_ALERT_LOW_RESERVOIR_CLEAR_PERCENT', 20),
        'high_temperature_c' => (float) env('ALIMENTADOR_ALERT_HIGH_TEMPERATURE_C', 35),
        'high_temperature_clear_c' => (float) env('ALIMENTADOR_ALERT_HIGH_TEMPERATURE_CLEAR_C', 33),
        'high_humidity_percent' => (float) env('ALIMENTADOR_ALERT_HIGH_HUMIDITY_PERCENT', 75),
        'high_humidity_clear_percent' => (float) env('ALIMENTADOR_ALERT_HIGH_HUMIDITY_CLEAR_PERCENT', 70),
    ],

];
