# 007: Disparo dos agendamentos no firmware

| Campo | Valor |
|---|---|
| Status | **implemented** na branch `refactor` (aguardando merge na `main` e o teste na placa) |
| Área (prefixo dos IDs) | FWS (Firmware Schedule) |
| Subprojeto | Firmware (com um ajuste pequeno na API, ver Q6) |
| Código envolvido | `firmware/main/main.c`: `sync_time`, `fetch_schedules`, `should_feed_now`, `feeder_task`; `Alimentador/app/Http/Controllers/Api/V1/FeedingScheduleController.php::deviceSchedules` |
| Specs relacionadas | 003 (agendamentos na API), 004 (alimentação manual) |

## 1. Contexto e problema

O alimentador busca na API os horários de alimentação e aciona o servo quando o relógio bate com um deles. Essa é a função mais crítica do produto: falhar significa o animal **ficar sem comer** ou **comer em dobro**.

Hoje toda a lógica está misturada com Wi‑Fi, HTTP, FreeRTOS e o servo dentro do `main.c`, sem nenhum teste. A leitura do código mostrou que a hipótese inicial (disparo duplo pela janela de ±30 s) **não se confirma**: a trava `feeding_done` impede isso. Mas apareceram outros problemas, alguns mais graves, listados abaixo.

## 2. Comportamento atual

Verificado em `firmware/main/main.c`.

**Busca dos agendamentos (`fetch_schedules`, linhas 366–433)**
- A cada ~30 s, faz `GET /api/v1/ingest/schedules` com o header `X-Device-Token`.
- Lê a resposta num buffer fixo de **1024 bytes** (linha 378).
- Se a requisição falha, mantém a lista anterior.
- Se o JSON é inválido, mantém a lista anterior e registra "JSON inválido".
- Se o JSON é válido, **substitui** a lista: ignora itens com `is_active` diferente de `true`, lê `scheduled_time` com `sscanf("%d:%d")` sem checar o retorno (linha 415) e copia até 7 valores de `days_of_week`, sem validar o intervalo.
- Guarda no máximo **10** agendamentos ativos (`MAX_SCHEDULES`, linha 72). A API permite **20** por dispositivo.

**Decisão de disparo (`should_feed_now`, linhas 435–465)**
- Converte o dia da semana para o padrão da API (1 = segunda … 7 = domingo).
- Retorna `true` se **algum** agendamento do dia estiver a até **±30 s** do horário atual (`TRIGGER_TOLERANCE_S`, linha 61). Ou seja, pode disparar até 30 s **antes** do horário marcado.
- Não diz **qual** agendamento bateu.

**Laço do alimentador (`feeder_task`, linhas 519–559)**
- Espera o Wi‑Fi e a flag `g_time_synced`.
- Checa `should_feed_now()` a cada 5 s. Na primeira vez que der `true`, abre o servo a 90° por 3 s (`SERVO_OPEN_MS`) e liga a trava `feeding_done`.
- A trava só é desligada quando `should_feed_now()` volta a dar `false`.

**Relógio (`sync_time`, linhas 242–255, e `telemetry_task`, linha 570)**
- Tenta sincronizar com `pool.ntp.org` por no máximo 20 × 500 ms = **10 s**.
- Depois disso, sincronizado ou não, ajusta o fuso fixo `BRT3` (UTC−3), loga "Tempo sincronizado." e liga `g_time_synced = true`.

**Problemas encontrados**

| # | Problema | Efeito para o animal |
|---|---|---|
| P1 | **[BUG?] Buffer de 1024 bytes.** A API devolve o model completo (com `id`, `device_id`, `portion_grams`, `created_at`, `updated_at`), ~205 bytes por agendamento, **incluindo os inativos**. Com 5 agendamentos a resposta já tem ~1035 bytes, é cortada e o JSON fica inválido. | A partir de ~5 agendamentos cadastrados (ativos ou não), o dispositivo **para de receber mudanças**. No primeiro boot, fica **sem nenhum agendamento** e não alimenta nunca. |
| P2 | **[BUG?] Relógio inválido é tratado como válido.** Se o NTP não responder em 10 s, o relógio fica em 1970 e mesmo assim `g_time_synced` vira `true`. | Alimenta em horários errados até o NTP sincronizar sozinho depois. |
| P3 | **[BUG?] Agendamentos próximos se anulam.** As janelas de 08:00 (07:59:30–08:00:30) e 08:01 (08:00:30–08:01:30) se encostam; `should_feed_now()` fica `true` o tempo todo e a trava não reseta. | O segundo agendamento **não dispara**. |
| P4 | **[BUG?] Dispara antes da hora.** A tolerância é simétrica (±30 s). | Alimenta até 30 s antes do marcado. Pouco grave, mas confunde o histórico. |
| P5 | **[BUG?] Reinício dentro da janela.** A trava fica só na RAM. Se a placa reiniciar (queda de energia, watchdog) até 30 s depois de alimentar, alimenta de novo. | Porção em dobro (raro). |
| P6 | Limite de 10 contra 20 da API. | Agendamentos além do 10º são ignorados sem aviso. |
| P7 | Entradas malformadas (`scheduled_time` fora do formato, dia fora de 1–7) não são rejeitadas. | Comportamento indefinido (valores de lixo na struct). |
| P8 | `portion_grams` é ignorado: o servo abre sempre 3 s. | A porção configurada no app não tem efeito. |
| P9 | Alimentações agendadas não são registradas na API. | O histórico do app não mostra as refeições automáticas. |

## 3. Requisitos (EARS)

- **REQ-FWS-01:** Enquanto o relógio do dispositivo não tiver sido sincronizado com sucesso, o firmware **não deve** disparar nenhum agendamento.
- **REQ-FWS-02:** Quando a hora local atual estiver dentro da janela `[horário agendado, horário agendado + JANELA)` de um agendamento ativo, em um dia da semana configurado nele, o firmware deve disparar esse agendamento.
- **REQ-FWS-03:** O firmware deve disparar cada agendamento **no máximo uma vez por dia**.
- **REQ-FWS-04:** O firmware deve tratar cada agendamento de forma independente, de modo que dois agendamentos com horários próximos disparem os dois.
- **REQ-FWS-05:** O firmware não deve disparar um agendamento antes do horário marcado.
- **REQ-FWS-06:** Se a busca dos agendamentos falhar ou a resposta for inválida, o firmware deve manter a última lista válida.
- **REQ-FWS-07:** O firmware deve aceitar uma resposta com até 20 agendamentos (o limite da API), ativos ou não.
- **REQ-FWS-08:** O firmware deve ignorar agendamentos inativos e, individualmente, agendamentos malformados, sem descartar os válidos da mesma resposta.
- **REQ-FWS-09:** O firmware deve interpretar `scheduled_time` e `days_of_week` no fuso horário local do dispositivo, configurável no Kconfig, com padrão `America/Sao_Paulo` (POSIX `<-03>3`).
- **REQ-FWS-10:** O firmware deve lembrar os disparos do dia após um reinício, guardando o estado na NVS.

## 4. Critérios de aceitação

`JANELA` = 120 s (proposta, ver Q1). Dias: 1 = segunda … 7 = domingo.

**Relógio**
- **AC-FWS-01** (REQ-FWS-01)
  - **Given** um agendamento ativo às 08:00, todos os dias
  - **And** o relógio não sincronizado (ano < 2024)
  - **When** a decisão é avaliada em qualquer instante
  - **Then** nenhum agendamento é disparado

**Disparo**
- **AC-FWS-02** (REQ-FWS-02)
  - **Given** um agendamento ativo às 08:00 para segunda
  - **When** a decisão é avaliada numa segunda às 08:00:00, e também às 08:01:59
  - **Then** o agendamento é disparado (cada instante testado com estado novo)
- **AC-FWS-03** (REQ-FWS-02)
  - **Given** um agendamento ativo às 08:00 para segunda
  - **When** a decisão é avaliada numa segunda às 08:02:00
  - **Then** nada é disparado (fora da janela)
- **AC-FWS-04** (REQ-FWS-02)
  - **Given** um agendamento ativo às 08:00 só para segunda
  - **When** a decisão é avaliada numa terça às 08:00:30
  - **Then** nada é disparado
- **AC-FWS-05** (REQ-FWS-05)
  - **Given** um agendamento ativo às 08:00
  - **When** a decisão é avaliada às 07:59:59
  - **Then** nada é disparado

**Uma vez por dia**
- **AC-FWS-06** (REQ-FWS-03)
  - **Given** um agendamento ativo às 08:00 que já disparou hoje às 08:00:05
  - **When** a decisão é avaliada de novo às 08:00:10, 08:00:40 e 08:01:30
  - **Then** nada é disparado
- **AC-FWS-07** (REQ-FWS-03)
  - **Given** um agendamento ativo às 08:00, todos os dias, que disparou ontem
  - **When** a decisão é avaliada hoje às 08:00:05
  - **Then** o agendamento é disparado
- **AC-FWS-08** (REQ-FWS-03, REQ-FWS-09)
  - **Given** um agendamento ativo às 00:00, todos os dias
  - **When** a decisão é avaliada às 23:59:59 e depois às 00:00:05
  - **Then** nada é disparado às 23:59:59 e o agendamento é disparado às 00:00:05

**Agendamentos próximos**
- **AC-FWS-09** (REQ-FWS-04)
  - **Given** dois agendamentos ativos, às 08:00 e às 08:01
  - **When** a decisão é avaliada a cada 5 s, das 07:59:30 às 08:03:00
  - **Then** cada agendamento é disparado exatamente uma vez: o das 08:00 e depois o das 08:01
- **AC-FWS-10** (REQ-FWS-04)
  - **Given** dois agendamentos ativos com o **mesmo** horário, 08:00
  - **When** a decisão é avaliada às 08:00:05
  - **Then** a decisão indica um único acionamento do servo (ver Q4)

**Parse da resposta da API**
- **AC-FWS-11** (REQ-FWS-07)
  - **Given** uma resposta da API com 20 agendamentos no formato atual (model completo, ~4,1 KB)
  - **When** o firmware faz o parse
  - **Then** todos os agendamentos ativos são carregados, sem truncar
- **AC-FWS-12** (REQ-FWS-08)
  - **Given** uma resposta com 3 agendamentos, um com `is_active: false`
  - **When** o firmware faz o parse
  - **Then** só os 2 ativos são carregados
- **AC-FWS-13** (REQ-FWS-08)
  - **Given** uma resposta com um agendamento válido e outros com `scheduled_time` igual a `"abc"`, `"25:00"` e `days_of_week` igual a `[0, 8]`
  - **When** o firmware faz o parse
  - **Then** só o válido é carregado
- **AC-FWS-14** (REQ-FWS-06)
  - **Given** uma lista carregada com 2 agendamentos
  - **When** chega uma resposta com JSON inválido, sem a chave `schedules` ou vazia por erro de rede
  - **Then** a lista continua com os mesmos 2 agendamentos
- **AC-FWS-15** (REQ-FWS-06)
  - **Given** uma lista carregada com 2 agendamentos
  - **When** chega uma resposta válida com `"schedules": []`
  - **Then** a lista fica vazia (o usuário apagou todos)

**Reinício**
- **AC-FWS-16** (REQ-FWS-10)
  - **Given** um agendamento às 08:00 que disparou às 08:00:05 e o estado foi salvo
  - **When** a placa reinicia e a decisão é avaliada às 08:00:40 com o estado restaurado
  - **Then** nada é disparado

**Payload da API para o dispositivo (Q6)**
- **AC-FWS-17** (REQ-FWS-07)
  - **Given** um dispositivo com 2 agendamentos ativos e 1 inativo
  - **When** ele chama `GET /api/v1/ingest/schedules` com o seu `X-Device-Token`
  - **Then** recebe HTTP 200 só com os 2 ativos, cada um só com `id`, `scheduled_time`, `portion_grams`, `days_of_week` e `is_active`
  - **And** a rota do usuário `GET /api/v1/devices/{id}/schedules` continua devolvendo os 3, no formato atual

## 5. Contrato

### API → firmware (`GET /api/v1/ingest/schedules`)

Hoje (documentado em `specs/api/openapi.yaml` quando a spec 003 for escrita):

```json
{ "schedules": [ { "id": 1, "device_id": 1, "scheduled_time": "08:00:00", "portion_grams": 50,
                   "days_of_week": [1,2,3,4,5,6,7], "is_active": true,
                   "created_at": "…", "updated_at": "…" } ] }
```

O firmware usa só `id`, `scheduled_time`, `days_of_week` e `is_active` (e `portion_grams` se Q2 = sim). A redução do payload está em Q6.

### Módulo puro `firmware/components/schedule/` (novo)

Sem dependência de ESP-IDF, FreeRTOS ou hardware, para rodar no computador:

```c
#define SCHEDULE_MAX 20

typedef struct {
    int32_t id;
    uint8_t hour, minute;
    uint8_t days_mask;      /* bit 0 = segunda … bit 6 = domingo */
} schedule_t;

typedef struct {
    schedule_t items[SCHEDULE_MAX];
    size_t     count;
} schedule_list_t;

typedef struct {            /* lembra o que já disparou hoje */
    int32_t  fired_ids[SCHEDULE_MAX];
    size_t   fired_count;
    int      day_key;       /* ano * 1000 + dia do ano, local */
} feeder_state_t;

/* Retorna true e preenche *out se o JSON for válido; mantém *out intacto se não for. */
bool schedule_parse_json(const char *json, size_t len, schedule_list_t *out);

/* Decide se algum agendamento deve disparar agora. Atualiza o estado. */
bool feeder_should_fire(const schedule_list_t *list, const struct tm *now_local,
                        bool clock_valid, feeder_state_t *state, int32_t *fired_id);
```

O `main.c` passa a só buscar o JSON, chamar essas funções e mover o servo.

## 6. Casos de borda e erros

- Virada do dia: o estado de "já disparou" é zerado quando muda o dia local (AC-FWS-08).
- Mudança de agendamento no meio do dia: se o usuário edita o horário de um agendamento que já disparou hoje, ele **não** dispara de novo hoje (o `id` é o mesmo). Ver Q5.
- Resposta maior que o buffer: o buffer passa a ter tamanho suficiente para 20 agendamentos no formato atual (~4,1 KB) com folga, ou a leitura passa a ser dinâmica.
- `days_of_week` ausente ou vazio: o agendamento é tratado como malformado e ignorado.
- Duas tarefas alimentando ao mesmo tempo (agendamento + manual, spec 004): fora do escopo; o servo continua sendo acionado só pela `feeder_task`.

## 7. Requisitos não funcionais

- **Memória:** o módulo não usa alocação dinâmica na decisão. O parse pode usar o cJSON (que aloca), liberando tudo antes de retornar.
- **Tamanho:** a partição do app tem só 6% livre. A mudança não pode aumentar o binário em mais de ~4 KB; se passar disso, a tabela de partições entra como pré-requisito.
- **Precisão:** checagem a cada 5 s (como hoje). Com `JANELA` de 120 s, perder um disparo exige mais de 2 minutos sem checar.

## 8. Estratégia de testes

- **Testes de unidade no computador:** projeto CMake em `firmware/test/host/`, compilado com gcc e usando o Unity e o cJSON que vêm no ESP-IDF, rodando no container `espressif/idf:v5.5.4` (mais rápido que o target `linux` do IDF e testa o mesmo código). Cobrem AC-FWS-01 a AC-FWS-16 sobre o módulo `schedule`.
- **Caracterização antes de mudar:** primeiro, a lógica atual é extraída **sem alterar comportamento** para funções puras (com o relógio e a lista como parâmetros) e ganha testes verdes que provam P1, P2, P3 e P4. Só depois cada AC passa por Red → Green → Refactor.
- **CI:** o workflow `firmware.yml` ganha um passo que roda esses testes.
- **Teste na placa (manual, checklist):** agendar dois horários com 1 minuto de diferença e confirmar os dois disparos no monitor.

## 9. Fora de escopo

- Registrar na API as alimentações feitas pelo agendamento (P9). Vai para uma spec própria, junto com a 004.
- Alimentação manual pelo app (spec 004).
- Calibração de gramas por tempo de servo, se Q2 = sim, fica para uma spec de hardware.
- Mudanças no front.

## 10. Perguntas em aberto

| # | Pergunta | Recomendação | Decisão |
|---|---|---|---|
| Q1 | Qual a janela de disparo depois do horário marcado? | **120 s**: tolera falhas curtas de rede e o tempo de busca, sem alimentar muito atrasado. | aprovada a recomendação |
| Q2 | A porção (`portion_grams`) deve controlar o tempo de abertura do servo? | **Não nesta spec.** Precisa de calibração física (gramas por segundo); mantém os 3 s e abre uma spec de hardware. | aprovada a recomendação |
| Q3 | Guardar na flash (NVS) os disparos do dia, para não repetir após reinício (P5)? | **Sim.** Custo baixo (poucos bytes por dia) e evita porção em dobro. | aprovada a recomendação |
| Q4 | Dois agendamentos no mesmo horário: abrir o servo uma vez ou duas? | **Uma vez.** É mais provavelmente um cadastro duplicado; a API deveria impedir (anotar na spec 003). | aprovada a recomendação |
| Q5 | Se o usuário editar um agendamento que já disparou hoje para um horário mais tarde, ele dispara de novo hoje? | **Não.** O controle é por `id` e por dia, o que é mais previsível e evita porção dupla. | aprovada a recomendação |
| Q6 | Reduzir o payload da API para o dispositivo (só ativos e só os campos usados)? | **Sim**, num ajuste pequeno no `deviceSchedules`, coberto por um teste de Feature. Mesmo assim o firmware aguenta o formato atual (AC-FWS-11), para funcionar com uma API antiga. | aprovada a recomendação |
| Q7 | Se o dispositivo estava desligado no horário, deve alimentar quando ligar (recuperação)? | **Não.** Sem saber se alguém já alimentou o animal, compensar pode causar porção dupla. | aprovada a recomendação |
| Q8 | Fuso horário: deixar fixo em UTC−3 ou configurável? | **Configurável no Kconfig**, com padrão `<-03>3` (Brasília, sem horário de verão). Fuso por usuário fica para outra spec. | aprovada a recomendação |

## 11. Rastreabilidade

| AC | Teste(s) |
|---|---|
| AC-FWS-01 | `firmware/test/host/test_schedule.c::test_AC_FWS_01_no_fire_when_clock_not_synced`<br>`firmware/test/host/test_schedule.c::test_AC_FWS_01_no_fire_when_year_before_2024` |
| AC-FWS-02 | `firmware/test/host/test_schedule.c::test_AC_FWS_02_reports_fired_schedule_id`<br>`firmware/test/host/test_schedule.c::test_AC_FWS_02_fires_from_scheduled_time_until_window_end` |
| AC-FWS-03 | `firmware/test/host/test_schedule.c::test_AC_FWS_03_no_fire_after_window` |
| AC-FWS-04 | `firmware/test/host/test_schedule.c::test_AC_FWS_04_no_fire_on_other_weekday` |
| AC-FWS-05 | `firmware/test/host/test_schedule.c::test_AC_FWS_05_never_fires_before_scheduled_time` |
| AC-FWS-06 | `firmware/test/host/test_schedule.c::test_AC_FWS_06_same_schedule_does_not_fire_twice_in_window` |
| AC-FWS-07 | `firmware/test/host/test_schedule.c::test_AC_FWS_07_fires_again_next_day` |
| AC-FWS-08 | `firmware/test/host/test_schedule.c::test_AC_FWS_08_midnight_schedule` |
| AC-FWS-09 | `firmware/test/host/test_schedule.c::test_AC_FWS_09_adjacent_schedules_each_fire_once`<br>`firmware/test/host/test_schedule.c::test_AC_FWS_09_pending_different_times_fire_separately` |
| AC-FWS-10 | `firmware/test/host/test_schedule.c::test_AC_FWS_10_same_time_schedules_actuate_once` |
| AC-FWS-11 | `firmware/test/host/test_schedule.c::test_AC_FWS_11_parses_20_schedules_in_current_api_format` |
| AC-FWS-12 | `firmware/test/host/test_schedule.c::test_AC_FWS_12_ignores_inactive` |
| AC-FWS-13 | `firmware/test/host/test_schedule.c::test_AC_FWS_13_skips_malformed_entries_keeps_valid` |
| AC-FWS-14 | `firmware/test/host/test_schedule.c::test_AC_FWS_14_keeps_previous_list_on_bad_response` |
| AC-FWS-15 | `firmware/test/host/test_schedule.c::test_AC_FWS_15_empty_list_clears` |
| AC-FWS-16 | `firmware/test/host/test_schedule.c::test_AC_FWS_16_restored_state_prevents_second_feed`<br>`firmware/test/host/test_schedule.c::test_AC_FWS_16_invalid_blob_gives_fresh_state` |
| AC-FWS-17 | `Alimentador/tests/Feature/Api/V1/DeviceScheduleIngestTest.php::test_device_receives_only_active_schedules_with_minimal_fields`<br>`Alimentador/tests/Feature/Api/V1/DeviceScheduleIngestTest.php::test_user_route_still_lists_all_schedules` |

Integração no `main.c` (sem teste automático, coberta pelo checklist manual na placa):
- REQ-FWS-01: `g_time_synced` só vira `true` no callback do SNTP (`on_time_synced`).
- REQ-FWS-06: `fetch_schedules` só faz o parse de respostas HTTP 200.
- REQ-FWS-09: fuso em `CONFIG_ALIMENTADOR_TZ`.
- REQ-FWS-10: `feeder_state_load` na inicialização e `feeder_state_save` a cada disparo.

### Checklist manual na placa (pendente)
- [ ] Agendar dois horários com 1 minuto de diferença e ver os dois disparos no monitor.
- [ ] Reiniciar a placa logo depois de um disparo e confirmar que não dispara de novo.
- [ ] Ligar a placa sem internet e confirmar que nada dispara até o NTP sincronizar.
