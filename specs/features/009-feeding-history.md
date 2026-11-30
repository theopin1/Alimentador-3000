# 009: Histórico de alimentações (refeições agendadas)

| Campo | Valor |
|---|---|
| Status | **implemented** na branch `refactor` (aguardando merge na `main` e o teste na placa) |
| Área (prefixo dos IDs) | HIST |
| Subprojeto | API, Firmware e Front |
| Código envolvido | `Alimentador/app/Services/FeedingService.php::getEventHistory`, `FeedingEventController::index`, `routes/api.php`; `firmware/main/main.c::feeder_task`, `firmware/components/schedule`; front `hooks/useDeviceDetail.ts`, `services/feeding.service.ts`, `pages/history/components/historyUtils.ts` |
| Specs relacionadas | 007 (P9: disparos agendados não registrados), 004 (Q5: esta spec) |

## 1. Contexto e problema

O histórico do app deveria mostrar **todas** as refeições do animal. Hoje ele só mostra os pedidos manuais (spec 004). Quando o alimentador solta ração pelo agendamento, a API não fica sabendo: o histórico fica vazio para quem só usa agendamentos, e o card **"Última alimentação"** pode mostrar uma refeição de dias atrás, ou nenhuma.

## 2. Comportamento atual

**Firmware**
- Quando um agendamento dispara (`should_feed_now` → `dispense`), nada é enviado à API (P9 da spec 007).
- `schedule_t` não guarda a porção (`portion_grams`), que a API manda desde a spec 007.

**API**
- Não existe rota para o dispositivo registrar uma alimentação. As rotas de ingest são telemetria, agendamentos e comandos manuais.
- `GET /api/v1/devices/{id}/events` ordena por `executed_at DESC`. **[BUG?]** Os comandos pendentes da spec 004 têm `executed_at` nulo, e a posição dos nulos depende do banco: no **PostgreSQL** (produção) eles vêm **primeiro**; no SQLite (testes), por último. A ordem do histórico muda conforme o banco.
- A rota não tem filtro por status.

**Front**
- `useDeviceDetail` pega o **primeiro** evento do histórico (`per_page=1`) como "Última alimentação". **[BUG?]** Em produção, isso pode ser um comando pendente, que falhou ou que expirou, mostrando o horário de uma refeição que não aconteceu.
- `historyUtils.formatTriggerType('scheduled')` já mostra "Agendada", mas não mostra de qual agendamento.

## 3. Requisitos (EARS)

**Registro pelo dispositivo**
- **REQ-HIST-01:** Quando um agendamento disparar, o firmware deve registrar na API uma alimentação com o agendamento, a porção e o horário em que o servo abriu.
- **REQ-HIST-02:** Se o envio falhar, o firmware deve guardar o registro e tentar de novo depois, sempre com os mesmos dados.
- **REQ-HIST-03:** Se a fila de registros não enviados estiver cheia, o firmware deve descartar o mais antigo.
- **REQ-HIST-04:** Quando a API receber um registro igual a um já gravado (mesmo dispositivo, agendamento e horário), deve responder com sucesso sem duplicar.
- **REQ-HIST-05:** Se o agendamento informado não pertencer ao dispositivo (apagado ou de outro dispositivo), a API deve gravar a alimentação sem agendamento, em vez de recusar.

**Leitura do histórico**
- **REQ-HIST-06:** A API deve ordenar o histórico pela data efetiva de cada evento (`executed_at`, ou `created_at` quando ainda não executado), do mais novo para o mais antigo, igual em qualquer banco.
- **REQ-HIST-07:** Onde o app pedir um filtro de status, a API deve devolver só os eventos com aquele status.
- **REQ-HIST-08:** O app deve mostrar como "Última alimentação" a refeição concluída mais recente.
- **REQ-HIST-09:** O app deve mostrar no histórico o horário do agendamento de cada refeição agendada.

## 4. Critérios de aceitação

**Registro (API, `POST /api/v1/ingest/events`)**
- **AC-HIST-01** (REQ-HIST-01)
  - **Given** o dispositivo A com o agendamento 5 (08:00, 40 g)
  - **When** A envia `{"schedule_id":5,"portion_grams":40,"executed_at":"2026-12-01T11:00:05Z","status":"success"}`
  - **Then** recebe **201** e o evento fica com `trigger_type = scheduled`, `schedule_id = 5`, `portion_grams = 40`, `status = success` e `executed_at = 2026-12-01 11:00:05 UTC`
- **AC-HIST-02** (REQ-HIST-04)
  - **Given** o registro do AC-HIST-01 já gravado
  - **When** A envia exatamente o mesmo registro de novo
  - **Then** recebe **200** com o evento existente, e há um evento só
- **AC-HIST-03** (REQ-HIST-05)
  - **Given** o agendamento 9, que é do dispositivo B, e o id 999, que não existe
  - **When** A envia registros com `schedule_id` 9 e 999
  - **Then** recebe **201** nos dois, e os eventos ficam com `schedule_id = null`
- **AC-HIST-04** (REQ-HIST-01)
  - **Given** registros com `executed_at` ausente ou inválido, `executed_at` mais de 5 min no futuro ou mais de 7 dias no passado, `portion_grams` fora de 10–500, ou `status` diferente de `success`/`failed`
  - **When** o dispositivo envia cada um
  - **Then** recebe **422** e nada é gravado
- **AC-HIST-05** (REQ-HIST-01)
  - **Given** nenhum token ou um token inválido
  - **When** alguém envia um registro
  - **Then** recebe **401**

**Leitura (API, `GET /api/v1/devices/{id}/events`)**
- **AC-HIST-06** (REQ-HIST-06)
  - **Given** o evento A executado às 10:00, o comando manual B pendente criado às 10:05 e o evento C executado às 09:00
  - **When** o dono lista o histórico
  - **Then** a ordem é B, A, C
- **AC-HIST-07** (REQ-HIST-07)
  - **Given** eventos `success`, `pending`, `failed` e `timeout`
  - **When** o dono lista com `?status=success`
  - **Then** só vêm os `success`; com um status desconhecido (`?status=xyz`), recebe **422**
- **AC-HIST-08** (REQ-HIST-09)
  - **Given** um evento agendado do agendamento 5 (08:00)
  - **When** o dono lista o histórico
  - **Then** o evento traz `schedule: {"id":5,"scheduled_time":"08:00…"}`

**Firmware (módulo puro, testado no computador)**
- **AC-HIST-09** (REQ-HIST-01)
  - **Given** um disparo do agendamento 5, com 40 g, às 2026-12-01 11:00:05 UTC
  - **When** o registro é montado
  - **Then** o JSON é `{"schedule_id":5,"portion_grams":40,"executed_at":"2026-12-01T11:00:05Z","status":"success"}`
- **AC-HIST-10** (REQ-HIST-02)
  - **Given** um registro na fila cujo envio falhou
  - **When** o firmware tenta de novo
  - **Then** envia o mesmo JSON, com o mesmo `executed_at`, e só o remove da fila depois de um 200 ou 201
- **AC-HIST-11** (REQ-HIST-03)
  - **Given** a fila cheia (8 registros)
  - **When** entra um nono
  - **Then** o mais antigo sai e os 8 mais novos ficam, na ordem
- **AC-HIST-12** (REQ-HIST-01)
  - **Given** a resposta de agendamentos com `"portion_grams": 40`, ou sem o campo
  - **When** o firmware faz o parse
  - **Then** o agendamento guarda 40, ou 50 quando o campo falta (o padrão da API)

**Front**
- **AC-HIST-13** (REQ-HIST-08)
  - **Given** o dispositivo com um comando pendente mais novo que a última refeição concluída
  - **When** o dono abre os detalhes do dispositivo
  - **Then** "Última alimentação" mostra o horário da refeição **concluída** (o app pede `status=success`)
- **AC-HIST-14** (REQ-HIST-09)
  - **Given** um evento agendado com `schedule.scheduled_time = "08:00:00"`
  - **When** o histórico é exibido
  - **Then** a origem aparece como "Agendada · 08:00"; sem agendamento (apagado), só "Agendada"

## 5. Contrato

### Dispositivo → API (header `X-Device-Token`)

`POST /api/v1/ingest/events`

```json
{ "schedule_id": 5, "portion_grams": 40, "executed_at": "2026-12-01T11:00:05Z", "status": "success" }
```

| Status | Quando |
|---|---|
| 201 | Registro novo. Corpo: `{"event":{…}}` |
| 200 | Registro repetido (mesmo dispositivo, `schedule_id` e `executed_at`). Corpo: o evento existente |
| 401 | Token ausente ou inválido |
| 422 | Dados inválidos |

### App → API

`GET /api/v1/devices/{id}/events?status=success&per_page=1`: o parâmetro `status` é opcional e aceita `pending`, `success`, `failed` ou `timeout`.

### Banco

Índice único novo em `feeding_events (device_id, schedule_id, executed_at)`, que garante o REQ-HIST-04 mesmo com dois envios simultâneos. Os eventos manuais (`schedule_id` nulo) não conflitam, porque nulos são distintos no índice único do PostgreSQL e do SQLite.

### Firmware

- `schedule_t` ganha `portion_grams`.
- Novo módulo puro `firmware/components/feed_report/`:

```c
typedef struct { int32_t schedule_id; uint16_t portion_grams; time_t executed_at; } feed_report_t;
typedef struct { feed_report_t items[FEED_REPORT_QUEUE_MAX]; uint8_t head, count; } feed_report_queue_t;

void   feed_report_push(feed_report_queue_t *q, const feed_report_t *r);   /* descarta o mais antigo se cheia */
bool   feed_report_peek(const feed_report_queue_t *q, feed_report_t *out);
void   feed_report_pop(feed_report_queue_t *q);
size_t feed_report_json(const feed_report_t *r, char *buf, size_t cap);     /* executed_at em UTC, ISO 8601 */
```

## 6. Casos de borda e erros

- **Sem rede por horas:** a fila guarda as 8 refeições mais recentes; com 2–4 refeições por dia, cobre de 2 a 4 dias. Mais que isso, as mais antigas se perdem do histórico (o animal comeu, só o registro se perde).
- **Reinício com a fila cheia:** a fila fica só na RAM (ver Q1), então os registros não enviados se perdem.
- **Relógio:** os agendamentos só disparam com o NTP sincronizado (spec 007), então `executed_at` é sempre confiável. O firmware envia em UTC (`Z`), evitando a confusão de fuso que existe hoje na telemetria (fica para a spec 008).
- **Agendamento apagado depois de disparar:** o registro chega com um `schedule_id` que não existe mais e é gravado sem agendamento (AC-HIST-03).
- **Falha do servo:** o firmware não tem sensor para saber se a ração caiu de fato, então sempre envia `success` (ver Q4). A API já aceita `failed` para quando houver um sensor.

## 7. Requisitos não funcionais

- **Firmware:** sem alocação dinâmica na fila e na montagem do JSON; o binário pode crescer no máximo ~2 KB (sobram 5% da partição).
- **Rede:** no máximo um envio de registro por ciclo de 5 s, para não atrasar a consulta de comandos.
- **API:** a ordenação por `COALESCE(executed_at, created_at)` precisa funcionar em PostgreSQL e SQLite.

## 8. Estratégia de testes

- **API:** testes de Feature para AC-HIST-01 a 08 (`DeviceEventIngestTest.php` e `FeedingHistoryTest.php`). A migration do índice único é testada com `up → down → up` no PostgreSQL 16 pelo Docker, como na spec 004.
- **Firmware:** testes no computador para AC-HIST-09 a 12 (`test_feed_report.c` e casos novos em `test_schedule.c`).
- **Front:** Vitest + MSW para AC-HIST-13 (`useDeviceDetail`) e AC-HIST-14 (`historyUtils`).
- **Placa (manual):** agendar para daqui a 2 min e ver a refeição "Agendada · HH:MM" no histórico; desligar o Wi‑Fi no horário, religar e ver o registro aparecer.

## 9. Fora de escopo

- Corrigir o fuso do `read_at` da telemetria (spec 008).
- Guardar a fila na flash (ver Q1).
- Paginação infinita ou filtros novos na tela de histórico, além do filtro de status na API.
- Os 4 erros de lint `set-state-in-effect` do front (um deles é na `HistoryPage`, mas não é deste fluxo).

## 10. Perguntas em aberto

| # | Pergunta | Recomendação | Decisão |
|---|---|---|---|
| Q1 | Guardar na flash (NVS) os registros ainda não enviados? | **Não, só RAM, com 8 posições.** Perder o registro num reinício sem rede é raro e não afeta a alimentação, só o histórico; gravar na flash a cada refeição aumenta o desgaste e o código. | aprovada a recomendação |
| Q2 | Agendamento que não é do dispositivo: gravar sem agendamento ou recusar? | **Gravar sem agendamento.** O animal comeu; perder o registro é pior que perder o vínculo com o agendamento. | aprovada a recomendação |
| Q3 | Que janela de `executed_at` a API aceita? | **De 7 dias atrás até 5 min no futuro.** Cobre a fila offline e pequenas diferenças de relógio, e recusa lixo. | aprovada a recomendação |
| Q4 | O firmware deve informar `failed` em algum caso? | **Não por enquanto:** sem sensor, sempre `success`. Um sensor de queda de ração fica para uma spec de hardware. | aprovada a recomendação |
| Q5 | "Última alimentação" deve considerar só as concluídas? | **Sim** (`status=success`). Um pedido pendente ou expirado não é uma refeição. | aprovada a recomendação |
| Q6 | Mostrar o horário do agendamento no histórico ("Agendada · 08:00")? | **Sim.** A API já manda o agendamento junto; é uma mudança pequena que ajuda a conferir se o alimentador obedece à agenda. | aprovada a recomendação |

## 11. Rastreabilidade

| AC | Teste(s) |
|---|---|
| AC-HIST-01 | `Alimentador/tests/Feature/Api/V1/DeviceEventIngestTest.php::test_device_records_scheduled_feeding` |
| AC-HIST-02 | `Alimentador/tests/Feature/Api/V1/DeviceEventIngestTest.php::test_repeated_report_is_not_duplicated` |
| AC-HIST-03 | `Alimentador/tests/Feature/Api/V1/DeviceEventIngestTest.php::test_unknown_or_foreign_schedule_is_recorded_without_schedule` |
| AC-HIST-04 | `Alimentador/tests/Feature/Api/V1/DeviceEventIngestTest.php::test_invalid_reports_are_rejected` |
| AC-HIST-05 | `Alimentador/tests/Feature/Api/V1/DeviceEventIngestTest.php::test_requires_device_token` |
| AC-HIST-06 | `Alimentador/tests/Feature/Api/V1/FeedingHistoryTest.php::test_history_is_ordered_by_effective_date_with_pending_in_place` |
| AC-HIST-07 | `Alimentador/tests/Feature/Api/V1/FeedingHistoryTest.php::test_history_can_be_filtered_by_status` |
| AC-HIST-08 | `Alimentador/tests/Feature/Api/V1/FeedingHistoryTest.php::test_scheduled_events_include_their_schedule` |
| AC-HIST-09 | `firmware/test/host/test_feed_report.c::test_AC_HIST_09_builds_json_in_utc`<br>`firmware/test/host/test_feed_report.c::test_AC_HIST_09_refuses_small_buffer` |
| AC-HIST-10 | `firmware/test/host/test_feed_report.c::test_AC_HIST_10_failed_send_keeps_same_report`<br>`firmware/test/host/test_feed_report.c::test_AC_HIST_10_fifo_order` |
| AC-HIST-11 | `firmware/test/host/test_feed_report.c::test_AC_HIST_11_full_queue_drops_oldest` |
| AC-HIST-12 | `firmware/test/host/test_schedule.c::test_AC_HIST_12_parses_portion_with_default` |
| AC-HIST-13 | `Alimentador-Automatico-front/src/hooks/useDeviceDetail.test.ts` › "AC-HIST-13: "Última alimentação" é a refeição concluída mais recente" |
| AC-HIST-14 | `Alimentador-Automatico-front/src/pages/history/components/historyUtils.test.ts` › "AC-HIST-14: agendada com agendamento mostra o horário"<br>`Alimentador-Automatico-front/src/pages/history/components/historyUtils.test.ts` › "AC-HIST-14: agendada sem agendamento (apagado) mostra só "Agendada"" |

Os testes da API rodam no SQLite (padrão) e também foram rodados no PostgreSQL 16, assim como as migrations (`up → down → up`).

Integração no firmware (`main.c`, sem teste automático, coberta pelo checklist):
- REQ-HIST-01: depois de `dispense()` por agendamento, `feed_report_push` com agendamento, porção e `time(NULL)`.
- REQ-HIST-02: `send_pending_feed_report` a cada 5 s; só faz `pop` com 200, 201 ou 422.

### Checklist manual na placa (pendente)
- [ ] Agendar para daqui a 2 min e ver no histórico a refeição "Agendada · HH:MM", com status "Concluída".
- [ ] Desligar o Wi‑Fi antes do horário, religar depois e ver o registro aparecer, uma vez só.
- [ ] Rodar `php artisan migrate` no PostgreSQL de produção.
