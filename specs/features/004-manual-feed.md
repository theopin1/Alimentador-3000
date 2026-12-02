# 004: Alimentação manual pelo app

| Campo | Valor |
|---|---|
| Status | **implemented** na branch `refactor` (aguardando merge na `main` e o teste na placa) |
| Área (prefixo dos IDs) | FEED |
| Subprojeto | API, Firmware e Front |
| Código envolvido | `Alimentador/app/Http/Controllers/Api/V1/FeedingEventController.php::feed`, `Alimentador/app/Services/FeedingService.php::triggerManualFeed`, migration `create_feeding_events_table`; `firmware/main/main.c::feeder_task`; front `hooks/useManualFeed.ts`, `services/feeding.service.ts`, `services/types.ts`, `pages/history/components/historyUtils.ts`, `DeviceCard.tsx`, `DeviceDetailPage.tsx` |
| Specs relacionadas | 007 (disparo no firmware), 003 (agendamentos na API) |

## 1. Contexto e problema

O botão **"Liberar agora"** do app deveria fazer o alimentador soltar ração na hora. Hoje ele **não faz nada no aparelho**: a API só grava um registro dizendo que deu certo, e o app mostra *"A comida do alimentador X foi liberada."* O dono acredita que o animal comeu, e ele não comeu.

## 2. Comportamento atual

**API (`POST /api/v1/devices/{device}/feed`)**
- Exige login (Sanctum) e que o usuário seja o dono do dispositivo (`DevicePolicy::feed`).
- Aceita `portion_grams` opcional (10–500); o padrão é 50.
- `FeedingService::triggerManualFeed` cria um `FeedingEvent` com `trigger_type = manual`, **`status = success`** e **`executed_at = agora`**, e responde **201** com *"Comando de alimentação enviado."*.
- **[BUG?]** Não existe nenhuma forma de o dispositivo saber desse comando: as rotas de ingest são só `POST /ingest/telemetry` e `GET /ingest/schedules`.
- **[BUG?]** Não há proteção contra cliques repetidos: cada clique cria outro evento "bem-sucedido".

**Banco (`feeding_events`)**
- `status` é um enum `success | failed | timeout`, com padrão `success`. **Não existe `pending`.**
- `executed_at` é obrigatório, então não dá para representar "ainda não executado".

**Firmware**
- Não busca comandos. O servo só é acionado pelos agendamentos (spec 007).
- As alimentações agendadas também não são registradas na API (P9 da spec 007).

**Front**
- `DeviceCard` e `DeviceDetailPage` pedem confirmação, chamam a API e, com 201, mostram *"A comida … foi liberada."*.
- **[BUG?]** Os tipos e o histórico esperam `status` `pending | success | failure` e `trigger_type` `manual | scheduled | remote`. A API usa `failed` (não `failure`) e `timeout`, que o front mostra como texto cru.
- Lint: `useManualFeed.ts:37` perde o erro original ao relançar (`preserve-caught-error`). É um dos 5 erros de lint do front.

## 3. Requisitos (EARS)

**Pedido pelo app**
- **REQ-FEED-01:** Quando o dono pedir uma alimentação manual, a API deve registrar um comando **pendente** (`status = pending`, sem `executed_at`) e responder **202 Accepted**.
- **REQ-FEED-02:** Se já houver um comando manual pendente para o dispositivo, a API deve recusar o novo pedido com **409** e devolver o comando existente.
- **REQ-FEED-03:** A API deve permitir alimentação manual só ao dono do dispositivo.

**Entrega ao dispositivo**
- **REQ-FEED-04:** Quando o dispositivo consultar seus comandos, a API deve devolver o comando manual pendente mais antigo que ainda não expirou.
- **REQ-FEED-05:** Se um comando ficar pendente por mais que o prazo de validade (TTL), a API deve marcá-lo como `timeout` e não entregá-lo mais.
- **REQ-FEED-06:** Quando o dispositivo informar o resultado de um comando seu que está pendente, a API deve gravar `success` ou `failed` e `executed_at = agora`.
- **REQ-FEED-07:** Se o dispositivo informar resultado de um comando que não é dele, a API deve responder 404; se o comando não estiver mais pendente, 409.

**Firmware**
- **REQ-FEED-08:** Enquanto estiver conectado, o firmware deve consultar os comandos pendentes a cada 5 s e executar um comando de alimentação assim que recebê-lo.
- **REQ-FEED-09:** O firmware nunca deve executar o mesmo comando duas vezes, mesmo que a confirmação para a API falhe e o comando volte na consulta seguinte; nesse caso, deve só reenviar a confirmação.
- **REQ-FEED-10:** O firmware deve executar comandos manuais mesmo sem o relógio sincronizado (eles não dependem de horário).

**Front**
- **REQ-FEED-11:** Quando a API aceitar o pedido, o app deve dizer que o comando foi **enviado** (não que a comida foi liberada).
- **REQ-FEED-12:** O app deve mostrar no histórico os status `pending`, `success`, `failed` e `timeout` com rótulos em português.

## 4. Critérios de aceitação

TTL proposto: 2 minutos (ver Q1).

**Pedido pelo app (API)**
- **AC-FEED-01** (REQ-FEED-01)
  - **Given** o dono autenticado e seu dispositivo sem comandos pendentes
  - **When** ele faz `POST /api/v1/devices/{id}/feed` com `{"portion_grams": 30}`
  - **Then** recebe **202** com `event.status = "pending"`, `event.trigger_type = "manual"`, `event.portion_grams = 30` e `event.executed_at = null`
- **AC-FEED-02** (REQ-FEED-01)
  - **Given** o mesmo cenário, sem `portion_grams`
  - **When** ele pede a alimentação
  - **Then** o comando é criado com 50 g
- **AC-FEED-03** (REQ-FEED-02)
  - **Given** um comando manual pendente e não expirado
  - **When** o dono pede outra alimentação
  - **Then** recebe **409**, com a mensagem *"Já existe uma alimentação aguardando o alimentador."* e o comando existente, e nenhum evento novo é criado
- **AC-FEED-04** (REQ-FEED-02, REQ-FEED-05)
  - **Given** um comando manual pendente criado há mais de 2 minutos
  - **When** o dono pede outra alimentação
  - **Then** o comando antigo vira `timeout` e o novo é criado com **202**
- **AC-FEED-05** (REQ-FEED-03)
  - **Given** um usuário que não é o dono do dispositivo
  - **When** ele pede a alimentação
  - **Then** recebe **403** e nenhum evento é criado
- **AC-FEED-06** (REQ-FEED-01)
  - **Given** `portion_grams` igual a 5 ou 501
  - **When** o dono pede a alimentação
  - **Then** recebe **422**

**Entrega ao dispositivo (API)**
- **AC-FEED-07** (REQ-FEED-04)
  - **Given** um comando manual pendente para o dispositivo A
  - **When** A chama `GET /api/v1/ingest/commands` com seu token
  - **Then** recebe **200** com `{"commands":[{"id":…, "type":"feed", "portion_grams":30, "expires_at":"…"}]}`
- **AC-FEED-08** (REQ-FEED-04)
  - **Given** um comando pendente para o dispositivo B
  - **When** A consulta seus comandos
  - **Then** recebe `{"commands":[]}`
- **AC-FEED-09** (REQ-FEED-05)
  - **Given** um comando pendente criado há mais de 2 minutos
  - **When** o dispositivo consulta seus comandos
  - **Then** recebe `{"commands":[]}` e o comando passa a `timeout`
- **AC-FEED-10** (REQ-FEED-06)
  - **Given** um comando pendente do dispositivo A
  - **When** A faz `POST /api/v1/ingest/commands/{id}/result` com `{"status":"success"}`
  - **Then** recebe **200**, o evento fica `success` com `executed_at` preenchido, e não aparece mais na consulta de comandos
- **AC-FEED-11** (REQ-FEED-06)
  - **Given** o mesmo cenário, com `{"status":"failed"}`
  - **Then** o evento fica `failed`
- **AC-FEED-12** (REQ-FEED-07)
  - **Given** um comando do dispositivo B
  - **When** A informa o resultado dele
  - **Then** recebe **404** e o evento não muda
- **AC-FEED-13** (REQ-FEED-07)
  - **Given** um comando já `success` ou `timeout`
  - **When** o dispositivo informa o resultado de novo
  - **Then** recebe **409** e o evento não muda
- **AC-FEED-14** (REQ-FEED-06)
  - **Given** um comando pendente
  - **When** o dispositivo informa `{"status":"talvez"}`
  - **Then** recebe **422**
- **AC-FEED-15** (REQ-FEED-04, REQ-FEED-06)
  - **Given** nenhum token ou um token inválido
  - **When** alguém chama as rotas de ingest de comandos
  - **Then** recebe **401**

- **AC-FEED-23** (REQ-FEED-06; adicionado no merge com a `main`)
  - **Given** um alimentador gravado com o firmware da `main` (commit `fef6495`), que confirma em `POST /ingest/commands/{id}/ack`
  - **When** ele confirma um comando pendente com `{"status":"success"}`
  - **Then** recebe 200 e o comando fica `success`, como pela rota `/result`

**Firmware (módulo puro, testado no computador)**
- **AC-FEED-16** (REQ-FEED-08)
  - **Given** a resposta `{"commands":[{"id":7,"type":"feed","portion_grams":30,"expires_at":"…"}]}`
  - **When** o firmware faz o parse
  - **Then** obtém um comando de alimentação com id 7
- **AC-FEED-17** (REQ-FEED-08)
  - **Given** respostas `{"commands":[]}`, JSON inválido, `type` desconhecido ou `id` ausente
  - **When** o firmware faz o parse
  - **Then** não obtém nenhum comando para executar
- **AC-FEED-18** (REQ-FEED-09)
  - **Given** o comando 7 já executado, com a confirmação falhando por erro de rede
  - **When** a próxima consulta devolve o comando 7 de novo
  - **Then** o firmware **não** aciona o servo e só reenvia a confirmação
- **AC-FEED-19** (REQ-FEED-09)
  - **Given** o comando 7 executado e confirmado
  - **When** chega o comando 8
  - **Then** o firmware executa o 8

**Front**
- **AC-FEED-20** (REQ-FEED-11)
  - **Given** a API responde 202
  - **When** o dono confirma "Liberar agora"
  - **Then** o app mostra *"Comando enviado. O alimentador X vai liberar a comida em instantes."*
- **AC-FEED-21** (REQ-FEED-02, REQ-FEED-11)
  - **Given** a API responde 409
  - **When** o dono confirma "Liberar agora"
  - **Then** o app mostra a mensagem da API como aviso, sem tratar como erro genérico
- **AC-FEED-22** (REQ-FEED-12)
  - **Given** eventos com status `pending`, `success`, `failed` e `timeout`
  - **When** o histórico é exibido
  - **Then** os rótulos são "Pendente", "Concluída", "Falhou" e "Não respondeu"

## 5. Contrato

### App → API

`POST /api/v1/devices/{device}/feed` (Sanctum)

| Status | Quando | Corpo |
|---|---|---|
| 202 | Comando criado | `{"message":"Comando enviado ao alimentador.","event":{…,"status":"pending","executed_at":null}}` |
| 403 | Não é o dono | padrão do Laravel |
| 409 | Já há comando pendente | `{"message":"Já existe uma alimentação aguardando o alimentador.","event":{…}}` |
| 422 | `portion_grams` inválido | padrão do Laravel |

### Dispositivo → API (header `X-Device-Token`)

`GET /api/v1/ingest/commands` → 200

```json
{ "commands": [ { "id": 7, "type": "feed", "portion_grams": 30, "expires_at": "2026-12-01T12:02:00Z" } ] }
```

No máximo um comando por resposta, o mais antigo. Lista vazia se não houver.

`POST /api/v1/ingest/commands/{id}/result` com `{"status":"success"|"failed"}` → 200, 404, 409 ou 422.

### Banco

Migration nova em `feeding_events`:
- `status` vira `string(20)` com padrão `pending`, validado por um Enum PHP `FeedingEventStatus` (`pending`, `success`, `failed`, `timeout`). A troca de enum do banco por string evita mexer em CHECK constraint no PostgreSQL e funciona igual no SQLite dos testes.
- `executed_at` passa a aceitar nulo.
- Os registros antigos não mudam.

### Firmware

Novo módulo puro `firmware/components/command/`:

```c
typedef struct { int32_t id; uint16_t portion_grams; } feed_command_t;

/* true se a resposta tiver um comando de alimentação válido. */
bool command_parse_json(const char *json, size_t len, feed_command_t *out);

/* Lembra os últimos comandos executados para não repetir (REQ-FEED-09). */
typedef struct { int32_t done_ids[8]; uint8_t next; } command_history_t;
bool command_already_done(const command_history_t *h, int32_t id);
void command_mark_done(command_history_t *h, int32_t id);
```

## 6. Casos de borda e erros

- **Dispositivo desligado ou sem rede:** o comando expira em 2 minutos e vira `timeout`. O app mostra "Não respondeu" no histórico.
- **Confirmação perdida:** o firmware guarda os últimos 8 ids executados; se o mesmo id voltar, só reconfirma (AC-FEED-18). Se a placa reiniciar entre executar e confirmar, o comando pode ser executado de novo; o risco é aceito (ver Q4).
- **Comando e agendamento ao mesmo tempo:** os dois rodam na mesma `feeder_task`, um depois do outro, nunca em paralelo.
- **Porção:** a API guarda `portion_grams`, mas o firmware continua abrindo o servo por 3 s (Q2 da spec 007). O app não promete gramas exatas.
- **Vários dispositivos atrás do mesmo IP:** o limite de requisições da API é por IP para rotas sem usuário (120/min). Com consulta a cada 5 s, cada dispositivo usa ~12/min nessa rota, mais telemetria e agendamentos. Fica fora de escopo; anotar para a spec 001.

## 7. Requisitos não funcionais

- **Latência:** do clique ao servo, no máximo ~5 s com o dispositivo online (intervalo da consulta).
- **Segurança:** o dispositivo só vê e confirma os próprios comandos; ids de outros dispositivos dão 404, sem revelar que existem.
- **Carga:** a consulta de comandos é uma query indexada por `device_id` e `status`; a resposta tem menos de 150 bytes.
- **Firmware:** sem alocação dinâmica fora do cJSON; o binário pode crescer no máximo ~3 KB (a partição tem 6% livre).

## 8. Estratégia de testes

- **API:** testes de Feature para AC-FEED-01 a 15 (`tests/Feature/Api/V1/ManualFeedTest.php` e `DeviceCommandIngestTest.php`), com `Carbon::setTestNow` para o TTL. Antes de mudar, um teste de caracterização prova que hoje o `feed` responde 201 com `success`.
- **Firmware:** testes no computador para AC-FEED-16 a 19, no mesmo projeto de `firmware/test/host/`.
- **Front:** Vitest + React Testing Library + MSW, configurados nesta spec, para AC-FEED-20 a 22 (`useManualFeed`, `historyUtils`, toast do `DeviceCard`). É o primeiro teste do front.
- **Placa (manual):** clicar "Liberar agora" e ver o servo abrir em até ~5 s e o histórico mudar para "Concluída"; desligar a placa, clicar e ver "Não respondeu" depois de 2 minutos.

## 9. Fora de escopo

- Registrar na API as alimentações **agendadas** (P9 da spec 007). Usa a mesma infraestrutura, mas fica para uma spec própria (ver Q5).
- Controlar a porção em gramas no servo.
- Notificação em tempo real no app (WebSocket/push). O app atualiza o histórico ao recarregar.
- Corrigir os outros 4 erros de lint do front (`set-state-in-effect`), que não são deste fluxo.

## 10. Perguntas em aberto

| # | Pergunta | Recomendação | Decisão |
|---|---|---|---|
| Q1 | Por quanto tempo um comando pendente vale (TTL)? | **2 minutos.** Dá tempo de sobra para a consulta de 5 s e evita liberar ração muito depois do clique, quando o dono já pode ter alimentado o animal à mão. | aprovada a recomendação |
| Q2 | Como o dispositivo recebe o comando? | **Rota própria `GET /ingest/commands`, consultada a cada 5 s pela `feeder_task`.** Pegar carona na resposta da telemetria economiza requisições, mas a telemetria roda em outra tarefa e exigiria uma fila entre tarefas. A rota própria é mais simples e testável. | aprovada a recomendação |
| Q3 | Clique repetido com um comando pendente: recusar (409) ou devolver o mesmo (202)? | **409 com o comando existente.** O app mostra "já existe uma alimentação aguardando", o que é honesto, e não cria eventos duplicados. | aprovada a recomendação |
| Q4 | Gravar na NVS os ids executados, para não repetir após reinício? | **Não agora.** O risco (reiniciar exatamente entre executar e confirmar) é muito baixo e o TTL de 2 min o limita. Guardar só na RAM. | aprovada a recomendação |
| Q5 | Registrar também as alimentações agendadas no histórico nesta spec? | **Não, spec separada (009).** Mantém este PR focado; a 009 reaproveita a rota de resultado. | aprovada a recomendação |
| Q6 | Limitar a frequência de alimentações manuais (ex.: no máximo 1 a cada X minutos) para evitar excesso de ração? | **Não nesta spec.** O 409 já impede cliques seguidos enquanto o comando está pendente. Um limite diário de porções é decisão de produto para outra spec. | aprovada a recomendação |
| Q7 | Trocar o enum do banco por string + Enum PHP? | **Sim** (detalhe na seção 5). Também alinha o front com a API: `failed` e `timeout` em vez de `failure`. | aprovada a recomendação |

## 11. Rastreabilidade

| AC | Teste(s) |
|---|---|
| AC-FEED-01 | `Alimentador/tests/Feature/Api/V1/ManualFeedTest.php::test_feed_creates_pending_command` |
| AC-FEED-02 | `Alimentador/tests/Feature/Api/V1/ManualFeedTest.php::test_feed_uses_default_portion` |
| AC-FEED-03 | `Alimentador/tests/Feature/Api/V1/ManualFeedTest.php::test_feed_is_refused_while_a_command_is_pending` |
| AC-FEED-04 | `Alimentador/tests/Feature/Api/V1/ManualFeedTest.php::test_expired_pending_command_becomes_timeout_and_new_one_is_created` |
| AC-FEED-05 | `Alimentador/tests/Feature/Api/V1/ManualFeedTest.php::test_only_owner_can_feed` |
| AC-FEED-06 | `Alimentador/tests/Feature/Api/V1/ManualFeedTest.php::test_portion_must_be_between_10_and_500` |
| AC-FEED-07 | `Alimentador/tests/Feature/Api/V1/DeviceCommandIngestTest.php::test_device_receives_its_pending_command` |
| AC-FEED-08 | `Alimentador/tests/Feature/Api/V1/DeviceCommandIngestTest.php::test_device_does_not_see_other_device_commands` |
| AC-FEED-09 | `Alimentador/tests/Feature/Api/V1/DeviceCommandIngestTest.php::test_expired_command_is_not_delivered_and_becomes_timeout` |
| AC-FEED-10 | `Alimentador/tests/Feature/Api/V1/DeviceCommandIngestTest.php::test_success_result_completes_the_command` |
| AC-FEED-11 | `Alimentador/tests/Feature/Api/V1/DeviceCommandIngestTest.php::test_failed_result_is_recorded` |
| AC-FEED-12 | `Alimentador/tests/Feature/Api/V1/DeviceCommandIngestTest.php::test_device_cannot_report_result_of_other_device_command` |
| AC-FEED-13 | `Alimentador/tests/Feature/Api/V1/DeviceCommandIngestTest.php::test_result_for_finished_command_is_conflict` |
| AC-FEED-14 | `Alimentador/tests/Feature/Api/V1/DeviceCommandIngestTest.php::test_result_status_must_be_success_or_failed` |
| AC-FEED-15 | `Alimentador/tests/Feature/Api/V1/DeviceCommandIngestTest.php::test_command_routes_require_device_token` |
| AC-FEED-16 | `firmware/test/host/test_command.c::test_AC_FEED_16_parses_feed_command` |
| AC-FEED-17 | `firmware/test/host/test_command.c::test_AC_FEED_17_nothing_to_execute_on_empty_or_invalid` |
| AC-FEED-18 | `firmware/test/host/test_command.c::test_AC_FEED_18_same_command_is_not_executed_twice`<br>`firmware/test/host/test_command.c::test_AC_FEED_18_history_keeps_last_ids` |
| AC-FEED-19 | `firmware/test/host/test_command.c::test_AC_FEED_19_next_command_is_executed` |
| AC-FEED-20 | `Alimentador-Automatico-front/src/hooks/useManualFeed.test.ts` › "AC-FEED-20: 202 vira resultado "sent" com o evento pendente"<br>`Alimentador-Automatico-front/src/pages/devices/components/DeviceCard.test.tsx` › "AC-FEED-20: avisa que o comando foi enviado, não que a comida foi liberada" |
| AC-FEED-21 | `Alimentador-Automatico-front/src/hooks/useManualFeed.test.ts` › "AC-FEED-21: 409 vira resultado "alreadyPending" com a mensagem da API"<br>`Alimentador-Automatico-front/src/pages/devices/components/DeviceCard.test.tsx` › "AC-FEED-21: com 409, mostra a mensagem da API como aviso" |
| AC-FEED-22 | `Alimentador-Automatico-front/src/pages/history/components/historyUtils.test.ts` › "AC-FEED-22: %s aparece como "%s"" |
| AC-FEED-23 | `Alimentador/tests/Feature/Api/V1/DeviceCommandIngestTest.php::test_ack_route_from_older_firmware_also_completes_the_command` |

Integração no firmware (`main.c`, sem teste automático, coberta pelo checklist):
- REQ-FEED-08: `check_manual_command` na `feeder_task`, a cada 5 s.
- REQ-FEED-09: `command_already_done` antes de `dispense`; só reconfirma.
- REQ-FEED-10: a `feeder_task` não espera mais o NTP.

### Checklist manual na placa (pendente)
- [ ] Clicar "Liberar agora" e ver o servo abrir em até ~5 s e o histórico mudar para "Concluída".
- [ ] Clicar de novo antes de o alimentador executar e ver o aviso "Já existe uma alimentação aguardando o alimentador."
- [ ] Desligar a placa, clicar e ver "Não respondeu" no histórico depois de 2 minutos.
- [ ] Rodar `php artisan migrate` no PostgreSQL de produção (testado em PostgreSQL 16 local).
