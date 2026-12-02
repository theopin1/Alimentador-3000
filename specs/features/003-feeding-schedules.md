# 003: Agendamentos de alimentação (API)

| Campo | Valor |
|---|---|
| Status | **implemented** na branch `refactor`, sem commit (aguardando autorização e merge na `main`) |
| Área (prefixo dos IDs) | SCH |
| Subprojeto | API e Front |
| Código envolvido | `Alimentador/app/Http/Controllers/Api/V1/FeedingScheduleController.php`, `Http/Requests/StoreFeedingScheduleRequest.php`, `Services/FeedingService.php` (`listSchedules`, `createSchedule`, `updateSchedule`), `Models/FeedingSchedule.php`, `Policies/FeedingSchedulePolicy.php`; front `pages/device-detail/components/ScheduleFormModal.tsx` |
| Specs relacionadas | 007 (disparo no firmware; Q4 pediu para a API impedir horários duplicados), 005 (desparear apaga os agendamentos) |

## 1. Contexto e problema

O dono cadastra no app os horários em que o alimentador solta ração. A spec 007 corrigiu como o firmware **executa** esses horários; esta trata de como a API **aceita e guarda** os agendamentos. Hoje dá para criar agendamentos que o alimentador nunca vai executar, ou que somem da tela sem aviso.

## 2. Comportamento atual

**Criar (`POST /api/v1/devices/{id}/schedules`)**
- Valida: `scheduled_time` em `H:i`, `portion_grams` de 10 a 500, `days_of_week` opcional (de 1 a 7 itens, cada um de 1 a 7) e `is_active` opcional.
- Sem `days_of_week`, usa todos os dias.
- **[BUG?]** Não há limite de quantidade. `listSchedules` e o firmware só usam os **20 primeiros**, então do 21º em diante o agendamento é aceito, mas **some da tela e nunca dispara**.
- **[BUG?]** Aceita dois agendamentos no **mesmo horário** (a Q4 da spec 007 decidiu que isso aciona o servo uma vez só; a API deveria impedir).
- **[BUG?]** Aceita dias repetidos e fora de ordem (`[3, 1, 1]`), e grava exatamente assim.

**Editar (`PUT /api/v1/schedules/{id}`)**
- Usa a mesma validação. Grava só os campos enviados (`$schedule->update($validated)`).
- **[BUG?]** O app, quando o dono desmarca todos os dias (que ele mostra como "Todos os dias"), **não envia** `days_of_week`; a API mantém os dias antigos. O dono acha que escolheu "todos os dias", mas o agendamento continua só nos dias de antes.
- **[BUG?]** Mandar `days_of_week: null` grava nulo; o firmware descarta agendamentos sem dias (spec 007, AC-FWS-13), então **ele nunca dispara**.

**Ler (`GET /api/v1/devices/{id}/schedules`)**
- **[BUG?]** `scheduled_time` vem como `"08:00"` no SQLite e `"08:00:00"` no PostgreSQL (produção). O front e o firmware toleram os dois, mas o contrato muda de banco para banco.

**Autorização**
- Só o dono do dispositivo lista, cria, edita e apaga (`manageSchedules`, `FeedingSchedulePolicy`).

**Front**
- `ScheduleFormModal` aceita qualquer porção maior que 0; a API recusa abaixo de 10 e acima de 500, e o dono só descobre depois de enviar.

## 3. Requisitos (EARS)

- **REQ-SCH-01:** Se o dispositivo já tiver 20 agendamentos, a API deve recusar um novo com 422 e uma mensagem clara.
- **REQ-SCH-02:** Se já houver outro agendamento do mesmo dispositivo no mesmo horário (HH:MM), a API deve recusar a criação ou a edição com 422.
- **REQ-SCH-03:** A API deve gravar `days_of_week` sem repetições e em ordem crescente.
- **REQ-SCH-04:** Quando `days_of_week` vier ausente, nulo ou vazio, na criação ou na edição, a API deve gravar todos os dias.
- **REQ-SCH-05:** A API deve devolver `scheduled_time` sempre no formato `HH:MM`, em qualquer banco.
- **REQ-SCH-06:** O app deve validar a porção entre 10 e 500 g antes de enviar.
- **REQ-SCH-07:** A API e o app devem aceitar só horários com minutos múltiplos de 5 (decisão de produto, 30/11/2026; regra vinda do commit `fef6495` da `main`).

## 4. Critérios de aceitação

**Criar**
- **AC-SCH-01** (caracterização, REQ-SCH-05)
  - **Given** o dono do dispositivo
  - **When** cria `{"scheduled_time":"08:00","portion_grams":40,"days_of_week":[1,3,5]}`
  - **Then** recebe 201, com `scheduled_time: "08:00"`, `days_of_week: [1,3,5]` e `is_active: true`
- **AC-SCH-02** (caracterização)
  - **Given** uma criação sem `days_of_week`
  - **Then** o agendamento fica com `[1,2,3,4,5,6,7]`
- **AC-SCH-03** (REQ-SCH-01)
  - **Given** o dispositivo com 20 agendamentos
  - **When** o dono cria o 21º
  - **Then** recebe 422 com *"Limite de 20 agendamentos por alimentador."* e nada é criado
- **AC-SCH-04** (REQ-SCH-02)
  - **Given** um agendamento às 08:00 (ativo ou inativo)
  - **When** o dono cria outro às 08:00
  - **Then** recebe 422 com *"Já existe um agendamento neste horário."*
- **AC-SCH-05** (REQ-SCH-03)
  - **Given** `days_of_week: [3, 1, 1]`
  - **When** o dono cria
  - **Then** o agendamento fica com `[1, 3]`

**Editar**
- **AC-SCH-06** (REQ-SCH-02)
  - **Given** agendamentos às 08:00 e às 12:00
  - **When** o dono edita o das 12:00 para 08:00
  - **Then** recebe 422; **and When** edita o das 08:00 mantendo 08:00 e mudando a porção, **Then** recebe 200
- **AC-SCH-07** (REQ-SCH-04)
  - **Given** um agendamento só às segundas
  - **When** o dono edita sem enviar `days_of_week`, ou com `null`, ou com `[]`
  - **Then** o agendamento passa a valer para todos os dias

**Ler**
- **AC-SCH-08** (REQ-SCH-05)
  - **Given** um agendamento às 08:00
  - **When** o dono lista, e o dispositivo consulta `GET /ingest/schedules`
  - **Then** os dois recebem `scheduled_time: "08:00"`, no SQLite e no PostgreSQL

**Autorização e validação**
- **AC-SCH-09** (caracterização)
  - **Given** um dispositivo de outro usuário
  - **When** alguém lista, cria, edita ou apaga agendamentos dele
  - **Then** recebe 403 e nada muda
- **AC-SCH-10** (caracterização)
  - **Given** `scheduled_time` igual a `"25:00"` ou `"8h"`, `portion_grams` igual a 5 ou 501, ou `days_of_week` com 0 ou 8
  - **When** o dono cria
  - **Then** recebe 422

**Front**
- **AC-SCH-11** (REQ-SCH-06)
  - **Given** o formulário de agendamento
  - **When** o dono informa 5 g ou 600 g e salva
  - **Then** o app mostra *"Informe uma porção entre 10 e 500 g."* e não chama a API

**Minutos de 5 em 5 (adicionado no merge com a `main`)**
- **AC-SCH-12** (REQ-SCH-07)
  - **Given** o dono do dispositivo
  - **When** cria um agendamento às 08:03, ou edita um para 08:07
  - **Then** recebe 422 com *"Escolha um horário com minutos de 5 em 5 (ex.: 08:30, 08:35, 08:40)."*; às 08:05, recebe 201
- **AC-SCH-13** (REQ-SCH-07)
  - **Given** o formulário de agendamento
  - **When** o dono escolhe 08:03 e salva
  - **Then** o app mostra a mesma mensagem e não chama a API; o campo de horário anda de 5 em 5 minutos (`step="300"`)

## 5. Contrato

- `POST /api/v1/devices/{id}/schedules` e `PUT /api/v1/schedules/{id}`: mesmos campos de hoje. Novas recusas 422 para o limite de 20 (`scheduled_time` com a mensagem do AC-SCH-03) e para o horário duplicado (`scheduled_time` com a mensagem do AC-SCH-04).
- `days_of_week` ausente, nulo ou vazio passa a significar "todos os dias", também na edição.
- Respostas: `scheduled_time` sempre `HH:MM`.

## 6. Casos de borda e erros

- **Dois pedidos simultâneos no mesmo horário:** a checagem e a gravação ficam numa transação com trava no dispositivo, para os dois não passarem ao mesmo tempo.
- **Agendamentos duplicados que já existem no banco:** continuam funcionando (o firmware aciona uma vez só); a regra só vale para criações e edições novas.
- **Mais de 20 que já existem:** continuam no banco; o dono pode apagar os excedentes, mas não criar novos.

## 7. Requisitos não funcionais

- As checagens de limite e de duplicidade usam o índice existente de `feeding_schedules (device_id, is_active)` e cabem numa consulta cada.

## 8. Estratégia de testes

- **API:** testes de Feature para AC-SCH-01 a 10 (`FeedingScheduleTest.php`), rodados no SQLite e no PostgreSQL 16. Os ACs de caracterização (01, 02, 09, 10) são escritos primeiro e devem passar no código atual.
- **Front:** Vitest + Testing Library para AC-SCH-11 (`ScheduleFormModal.test.tsx`).

## 9. Fora de escopo

- Fuso horário por usuário (os horários continuam no fuso do dispositivo, spec 007, Q8).
- Porção controlando o tempo do servo (spec 007, Q2).
- Os erros de lint `set-state-in-effect` do `ScheduleFormModal` (ficam para a correção do lint do front).

## 10. Perguntas em aberto

| # | Pergunta | Recomendação | Decisão |
|---|---|---|---|
| Q1 | Horário duplicado conta agendamentos inativos? | **Sim.** Um inativo pode ser reativado depois e criar a duplicidade; bloquear sempre é mais simples de explicar. | aprovada a recomendação |
| Q2 | `days_of_week` vazio na edição: "todos os dias" ou "manter como estava"? | **Todos os dias.** É o que o app mostra para a lista vazia; manter os dias antigos contradiz a tela. | aprovada a recomendação |
| Q3 | Limite de 20 agendamentos? | **Manter 20**, igual ao firmware (spec 007). | aprovada a recomendação |
| Q5 | Exigir minutos múltiplos de 5? | — | **Sim**, decisão do usuário (30/11/2026) no merge com a `main`. |
| Q4 | Corrigir também a validação de porção no app? | **Sim**, alinhando com a API (10 a 500 g). | aprovada a recomendação |

## 11. Rastreabilidade

| AC | Teste(s) |
|---|---|
| AC-SCH-01 | `Alimentador/tests/Feature/Api/V1/FeedingScheduleTest.php::test_creates_schedule` |
| AC-SCH-02 | `Alimentador/tests/Feature/Api/V1/FeedingScheduleTest.php::test_missing_days_means_every_day_on_create` |
| AC-SCH-03 | `Alimentador/tests/Feature/Api/V1/FeedingScheduleTest.php::test_refuses_more_than_20_schedules` |
| AC-SCH-04 | `Alimentador/tests/Feature/Api/V1/FeedingScheduleTest.php::test_refuses_duplicate_time_even_if_inactive` |
| AC-SCH-05 | `Alimentador/tests/Feature/Api/V1/FeedingScheduleTest.php::test_days_are_deduplicated_and_sorted` |
| AC-SCH-06 | `Alimentador/tests/Feature/Api/V1/FeedingScheduleTest.php::test_edit_cannot_move_onto_another_schedules_time` |
| AC-SCH-07 | `Alimentador/tests/Feature/Api/V1/FeedingScheduleTest.php::test_empty_days_on_edit_means_every_day` |
| AC-SCH-08 | `Alimentador/tests/Feature/Api/V1/FeedingScheduleTest.php::test_time_is_always_hh_mm` |
| AC-SCH-09 | `Alimentador/tests/Feature/Api/V1/FeedingScheduleTest.php::test_only_owner_manages_schedules` |
| AC-SCH-10 | `Alimentador/tests/Feature/Api/V1/FeedingScheduleTest.php::test_invalid_input_is_rejected` |
| AC-SCH-11 | `Alimentador-Automatico-front/src/pages/device-detail/components/ScheduleFormModal.test.tsx` › "AC-SCH-11: %s g mostra o erro e não envia"<br>`Alimentador-Automatico-front/src/pages/device-detail/components/ScheduleFormModal.test.tsx` › "AC-SCH-11: 40 g é enviado" |
| AC-SCH-12 | `Alimentador/tests/Feature/Api/V1/FeedingScheduleTest.php::test_minutes_must_be_multiples_of_five` |
| AC-SCH-13 | `Alimentador-Automatico-front/src/pages/device-detail/components/ScheduleFormModal.test.tsx` › "AC-SCH-13: minutos fora de 5 em 5 mostram o erro e não enviam" |

Os testes da API rodam no SQLite e no PostgreSQL 16. Os ACs de caracterização (01, 02, 09 e 10) passaram no código antigo antes das mudanças.

**Detalhes de implementação:** `scheduled_time` é gravado como `HH:MM:00` (o formato do PostgreSQL) e lido como `HH:MM`, para a checagem de horário repetido funcionar igual nos dois bancos. A regra `days_of_week` perdeu o `min:1`, porque a lista vazia passou a significar "todos os dias" (Q2). Não houve migration.
