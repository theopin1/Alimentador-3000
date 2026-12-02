# 001: Autenticação e presença do dispositivo

| Campo | Valor |
|---|---|
| Status | **implemented** na branch `refactor`, sem commit (aguardando autorização e merge na `main`) |
| Área (prefixo dos IDs) | DEV |
| Subprojeto | API e Front |
| Código envolvido | `Alimentador/app/Http/Middleware/AuthenticateDevice.php`, `app/Providers/AppServiceProvider.php`, `bootstrap/app.php`, `app/Models/Device.php`, `app/Services/TelemetryService.php`, `routes/api.php`, `routes/console.php`; front `pages/devices/components/DeviceCard.tsx`, `services/types.ts` |
| Specs relacionadas | 005 (pareamento), 002 (telemetria; `device_offline` ficou para cá) |

## 1. Contexto e problema

Todo dispositivo fala com a API pelas rotas `/api/v1/ingest/*`, identificado pelo header `X-Device-Token`. Hoje essa autenticação funciona, mas tem três problemas práticos:
- **vários alimentadores na mesma rede podem ser bloqueados**, porque o limite de requisições é por IP;
- **o app não sabe se o alimentador está ligado**;
- **trocar um token vazado exige escrever código no tinker**, como aconteceu na Fase 0.

## 2. Comportamento atual

**Middleware `AuthenticateDevice`**
- Sem header → 401 *"Token do dispositivo não fornecido."*; token inválido → 401 *"Dispositivo não autenticado."* (com log do IP).
- O token é comparado pelo hash SHA-256 (`Device::findByToken`).
- **[BUG?]** O dispositivo autenticado é colocado **dentro do input** da requisição (`$request->merge(['authenticated_device' => $device])`), misturado aos dados enviados pelo cliente.
- **[BUG?]** O valor do header não é aparado: um token com espaço no começo, como o que estava no `main/main.c` antigo, é recusado.

**Limite de requisições**
- Toda rota `/api` usa o limitador `api`: 120/min por usuário ou, **sem usuário, por IP**.
- **[BUG?]** Os dispositivos não têm usuário, então **todos os alimentadores atrás do mesmo IP** (a mesma casa, ou um NAT de operadora) **dividem 120/min**. Com as specs 004 e 009, cada um faz ~15 requisições/min (comandos a cada 5 s, telemetria a cada 60 s, agendamentos a cada 30 s): a partir do 9º alimentador, todos começam a levar 429.
- Existe um limitador `device` em `AppServiceProvider`, mas nenhuma rota o usa.

**Presença**
- `TelemetryService` muda `status` para `online` ao receber telemetria. **[BUG?]** Nada nunca volta para `offline`: um alimentador desligado há meses continua "online" no banco.
- O app não mostra se o alimentador está conectado.

**Rotação de token**
- `Device::generateApiToken()` existe, mas nada o chama. Não há comando nem rota para trocar o token.

## 3. Requisitos (EARS)

- **REQ-DEV-01:** A API deve aceitar o token com espaços em volta, aparando-os antes de comparar.
- **REQ-DEV-02:** A API deve disponibilizar o dispositivo autenticado para os controllers sem misturá-lo ao input do cliente.
- **REQ-DEV-03:** A API deve limitar as requisições das rotas de ingest **por dispositivo**, e não por IP.
- **REQ-DEV-03b:** Se o mesmo IP enviar tokens inválidos repetidamente, a API deve responder 429 depois de 30 falhas por minuto.
- **REQ-DEV-04:** Quando um dispositivo fizer uma requisição autenticada, a API deve registrar `last_seen_at`, gravando no banco no máximo uma vez a cada 30 s.
- **REQ-DEV-05:** A API deve informar ao dono se o dispositivo está online (visto nos últimos 3 minutos) ou offline.
- **REQ-DEV-06:** O app deve mostrar "Online" ou "Offline" em cada alimentador.
- **REQ-DEV-07:** Um administrador deve poder trocar o token de um dispositivo por um comando `php artisan device:rotate-token {serial}`, que mostra o token novo uma única vez e invalida o antigo.

## 4. Critérios de aceitação

- **AC-DEV-01** (REQ-DEV-01)
  - **Given** um dispositivo com token `abc…`
  - **When** ele envia o header `X-Device-Token: " abc… "` (com espaços)
  - **Then** é autenticado
- **AC-DEV-02** (caracterização)
  - **Given** nenhum header, ou um token inexistente
  - **When** o dispositivo chama uma rota de ingest
  - **Then** recebe 401 com *"Token do dispositivo não fornecido."* ou *"Dispositivo não autenticado."*
- **AC-DEV-03** (REQ-DEV-02)
  - **Given** um dispositivo A autenticado
  - **When** ele envia telemetria com `"authenticated_device": 999` no corpo
  - **Then** a leitura é gravada para A, e o corpo não interfere na identificação
- **AC-DEV-04** (REQ-DEV-03)
  - **Given** o limite de ingest configurado em 5/min e dois dispositivos A e B no mesmo IP
  - **When** A faz 5 requisições e B faz 5
  - **Then** todas passam; e **When** A faz a 6ª, **Then** A recebe 429 e B continua sendo atendido
- **AC-DEV-04b** (REQ-DEV-03b)
  - **Given** o limite de falhas configurado em 3/min
  - **When** o mesmo IP envia 4 tokens inválidos diferentes
  - **Then** as 3 primeiras recebem 401 e a 4ª recebe 429
- **AC-DEV-05** (REQ-DEV-04)
  - **Given** um dispositivo nunca visto
  - **When** ele consulta comandos às 10:00:00 e de novo às 10:00:10
  - **Then** `last_seen_at` é 10:00:00 (o segundo acesso não grava); e **When** consulta às 10:00:40, **Then** `last_seen_at` passa a 10:00:40
- **AC-DEV-06** (REQ-DEV-05)
  - **Given** dispositivos vistos há 2 min, há 4 min e nunca
  - **When** o dono lista seus dispositivos
  - **Then** `is_online` é `true`, `false` e `false`, e cada um traz `last_seen_at`
- **AC-DEV-07** (REQ-DEV-05)
  - **Given** um dispositivo que enviou telemetria
  - **When** ele fica 4 min sem fazer requisições
  - **Then** `is_online` passa a `false` (a coluna `status` não é mais usada para isso)
- **AC-DEV-08** (REQ-DEV-06)
  - **Given** um alimentador com `is_online: true` e outro com `false`
  - **When** a lista de alimentadores é exibida
  - **Then** os cartões mostram "Online" e "Offline"
- **AC-DEV-09** (REQ-DEV-07)
  - **Given** o dispositivo de serial `FEEDER-ABC-12345` com o token T1
  - **When** o administrador roda `php artisan device:rotate-token FEEDER-ABC-12345`
  - **Then** o comando mostra um token T2 de 64 caracteres, T1 passa a receber 401 e T2 é aceito
- **AC-DEV-10** (REQ-DEV-07)
  - **Given** um serial inexistente
  - **When** o comando roda
  - **Then** termina com erro e código de saída 1, sem mudar nada

## 5. Contrato

- **Middleware:** o dispositivo vai para `$request->attributes` (`authenticated_device`), lido pelos controllers por um helper único. Mensagens de erro iguais às de hoje.
- **Banco:** coluna nova `devices.last_seen_at` (timestamp, aceita nulo).
- **JSON do dispositivo** (rotas do dono): ganha `last_seen_at` e `is_online` (calculado, online se visto há no máximo 3 min). A coluna `status` continua existindo, mas a telemetria deixa de escrever nela.
- **Limite**, em duas camadas:
  1. As rotas de ingest saem do limitador global `api` (por IP) e passam a usar o limitador `device`, **depois** da autenticação, contado pelo id do dispositivo: `config('alimentador.device_rate_limit_per_minute')`, padrão 120.
  2. Tokens inválidos contam por IP dentro do `AuthenticateDevice`: depois de 30 falhas/min do mesmo IP, a resposta passa a ser 429 (`config('alimentador.device_auth_failures_per_minute')`).

  Contar pelo hash do token enviado não serve: quem manda um token diferente a cada tentativa ganharia um limite novo a cada vez.
- **Comando:** `php artisan device:rotate-token {serial}` imprime o token novo e um lembrete de configurá-lo no `menuconfig` do firmware.

## 6. Casos de borda e erros

- **Token de um dispositivo tentando passar por outro:** impossível, porque a identificação vem só do header, nunca do corpo (AC-DEV-03).
- **Relógio do servidor:** `is_online` é calculado com a hora do servidor; o relógio do dispositivo não interfere.
- **Dispositivo em manutenção** (`status = maintenance`): continua aparecendo com o `is_online` real; a manutenção fica fora de escopo.
- **Força bruta de tokens:** o token tem 64 caracteres aleatórios, então adivinhar é inviável; mesmo assim, 30 falhas/min do mesmo IP levam a 429 (Q2).

## 7. Requisitos não funcionais

- **Escrita no banco:** no máximo uma atualização de `last_seen_at` a cada 30 s por dispositivo (cerca de 2/min, contra ~15 requisições/min).
- **Segurança:** o token em texto puro só aparece na saída do comando; o banco guarda o hash, como hoje.

## 8. Estratégia de testes

- **API:** testes de Feature para AC-DEV-01 a 07 (`DeviceAuthTest.php`, `DevicePresenceTest.php`), rodados no SQLite e no PostgreSQL 16; testes de comando para AC-DEV-09 e 10 (`RotateDeviceTokenCommandTest.php`).
- **Front:** Vitest para AC-DEV-08 (`DeviceCard.test.tsx`).

## 9. Fora de escopo

- **Alerta `device_offline`:** precisa de uma tarefa agendada rodando a cada minuto (`schedule:run` no cron do servidor). Ver Q1.
- Trocar o token pelo próprio app.
- Manutenção do dispositivo.

## 10. Perguntas em aberto

| # | Pergunta | Recomendação | Decisão |
|---|---|---|---|
| Q1 | Gerar alerta `device_offline` quando o alimentador some? | **Não nesta spec.** Precisa do agendador do Laravel rodando no servidor (cron), o que muda a implantação. O `is_online` calculado já resolve a parte visível no app; o alerta fica para uma spec junto com a configuração do agendador. | aprovada a recomendação |
| Q2 | Quanto limitar tentativas com token inválido? | **30 falhas/min por IP**, contadas no próprio middleware. Com tokens de 64 caracteres aleatórios, adivinhar é inviável; o limite só evita sobrecarga e ruído no log. | aprovada a recomendação |
| Q3 | Limite por dispositivo nas rotas de ingest? | **120/min**, configurável. É 8 vezes o uso normal (~15/min) e ainda barra um firmware com defeito em loop. | aprovada a recomendação |
| Q4 | Quanto tempo sem sinal para considerar offline? | **3 minutos.** O dispositivo consulta comandos a cada 5 s; 3 min sem nada é queda real, não oscilação. | aprovada a recomendação |
| Q5 | Trocar o token por comando artisan? | **Sim.** Resolve a situação da Fase 0 sem depender do tinker; o comando roda onde a API roda, inclusive pelo Docker. | aprovada a recomendação |

## 11. Rastreabilidade

| AC | Teste(s) |
|---|---|
| AC-DEV-01 | `Alimentador/tests/Feature/Api/V1/DeviceAuthTest.php::test_token_with_surrounding_spaces_is_accepted` |
| AC-DEV-02 | `Alimentador/tests/Feature/Api/V1/DeviceAuthTest.php::test_missing_or_unknown_token_is_unauthorized` |
| AC-DEV-03 | `Alimentador/tests/Feature/Api/V1/DeviceAuthTest.php::test_request_body_cannot_choose_the_device` |
| AC-DEV-04 | `Alimentador/tests/Feature/Api/V1/DeviceAuthTest.php::test_rate_limit_is_per_device_not_per_ip`<br>`Alimentador/tests/Feature/Api/V1/DeviceAuthTest.php::test_ingest_is_not_subject_to_the_global_per_ip_limit` |
| AC-DEV-04b | `Alimentador/tests/Feature/Api/V1/DeviceAuthTest.php::test_repeated_invalid_tokens_from_same_ip_are_throttled` |
| AC-DEV-05 | `Alimentador/tests/Feature/Api/V1/DevicePresenceTest.php::test_last_seen_is_recorded_at_most_every_30_seconds` |
| AC-DEV-06 | `Alimentador/tests/Feature/Api/V1/DevicePresenceTest.php::test_owner_sees_online_status_of_each_device` |
| AC-DEV-07 | `Alimentador/tests/Feature/Api/V1/DevicePresenceTest.php::test_device_goes_offline_after_three_minutes_of_silence` |
| AC-DEV-08 | `Alimentador-Automatico-front/src/pages/devices/components/DeviceCard.test.tsx` › "AC-DEV-08: is_online %s aparece como "%s"" |
| AC-DEV-09 | `Alimentador/tests/Feature/Console/RotateDeviceTokenCommandTest.php::test_rotates_token_and_invalidates_the_old_one` |
| AC-DEV-10 | `Alimentador/tests/Feature/Console/RotateDeviceTokenCommandTest.php::test_unknown_serial_fails_without_changes` |

Os testes da API rodam no SQLite e no PostgreSQL 16. O teste `test_ingest_is_not_subject_to_the_global_per_ip_limit` foi conferido removendo o `withoutMiddleware` das rotas: ele falha com 429, então protege de fato contra o limite global por IP.

**Diferença em relação ao rascunho:** o limite por dispositivo é contado dentro do `AuthenticateDevice`, e não pelo `throttle` do Laravel. O Laravel reordena os middlewares por prioridade e o `ThrottleRequests` roda antes da autenticação, quando ainda não se sabe qual é o dispositivo. O limitador `device` que existia sem uso foi removido.
