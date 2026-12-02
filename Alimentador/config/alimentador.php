<?php

/*
| Configuração do domínio do Alimentador 3000 (spec 002).
| Todos os valores podem ser trocados por variável de ambiente.
*/

return [

    // Altura útil do reservatório (Q1 da spec 002). Usada só para converter
    // leituras antigas que chegam em cm; o firmware novo já envia porcentagem.
    'reservoir_height_cm' => (float) env('ALIMENTADOR_RESERVOIR_HEIGHT_CM', 14),

    // Spec 001: limites das rotas de ingest.
    'device_rate_limit_per_minute' => (int) env('ALIMENTADOR_DEVICE_RATE_LIMIT_PER_MINUTE', 120),
    'device_auth_failures_per_minute' => (int) env('ALIMENTADOR_DEVICE_AUTH_FAILURES_PER_MINUTE', 30),

    // Spec 006: autenticação do usuário.
    'user_token_days' => (int) env('ALIMENTADOR_USER_TOKEN_DAYS', 30),
    'login_attempts_per_minute' => (int) env('ALIMENTADOR_LOGIN_ATTEMPTS_PER_MINUTE', 5),

    // Spec 005: tentativas de pareamento por usuário.
    'pairing_attempts_per_minute' => (int) env('ALIMENTADOR_PAIRING_ATTEMPTS_PER_MINUTE', 10),

    // Spec 001: presença. Online se visto nos últimos 3 min; grava last_seen_at no máximo a cada 30 s.
    'device_online_window_seconds' => (int) env('ALIMENTADOR_DEVICE_ONLINE_WINDOW_SECONDS', 180),
    'device_last_seen_resolution_seconds' => 30,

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
