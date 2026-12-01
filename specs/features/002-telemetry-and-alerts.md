# 002: Telemetria e alertas

| Campo | Valor |
|---|---|
| Status | **implemented** na branch `refactor`, sem commit (aguardando autorização, merge na `main` e teste na placa) |
| Área (prefixo dos IDs) | TEL |
| Subprojeto | API, Firmware e Front |
| Código envolvido | `Alimentador/app/Services/TelemetryService.php`, `AlertService.php`, `Http/Requests/StoreTelemetryRequest.php`, `Models/TelemetryReading.php`; `firmware/main/main.c::telemetry_task`, `send_telemetry`; front `services/types.ts`, `pages/alerts/components/alertUtils.ts`, `DeviceCard.tsx`, `DeviceDetailPage.tsx` |
| Specs relacionadas | 008 (leitura dos sensores), 001 (autenticação do dispositivo) |

## 1. Contexto e problema

O alimentador envia leituras de nível de ração, temperatura e umidade, e a API gera alertas quando algo sai do normal. Hoje os números chegam errados ou são mal interpretados, então o dono recebe **alertas falsos o tempo todo** e pode **não ser avisado** quando a ração acaba.

## 2. Comportamento atual

**Firmware (`telemetry_task`, `send_telemetry`)**
- Envia uma leitura a cada **~3 s**: são ~28.800 linhas por dia por dispositivo no banco.
- `reservoir_level_cm` = `30 − distância do HC-SR04` (`RESERVOIR_HEIGHT_CM = 30`), ou seja, a **altura da ração** em cm. **[BUG]** O reservatório real tem 14 cm (Q1): com até 16 cm de distância, o firmware calcula 14 cm ou mais de ração, e leituras de 14 a 30 cm de distância, que significam reservatório vazio, viram 0 a 16 cm de ração.
- **[BUG?]** Se o HC-SR04 falha, a leitura inteira é descartada, inclusive temperatura e umidade.
- **[BUG?]** Se o DHT11 falha, envia `temperature: 0` e `humidity: 0`, como se fossem leituras reais.
- **[BUG?]** Sempre envia `battery_voltage: 0.0` (não há sensor de bateria) e `bowl_level_cm`, coluna que já foi removida.
- **[BUG?]** `read_at` vai na hora **local** sem fuso (`2026-12-01 08:00:05`). A API está em UTC e grava esse valor como UTC: as leituras ficam **3 h deslocadas**.

**API (`TelemetryService`, `TelemetryReading`)**
- Aceita `reservoir_level_cm` (0–400), `temperature`, `humidity`, `battery_voltage` e `read_at` opcionais.
- A porcentagem exibida no app (`reservoir_level_percentage`) usa uma altura fixa de **14 cm**, que é a altura real (Q1). Como o firmware envia o nível calculado com 30 cm, o app mostra **100%** enquanto a distância medida for de até 16 cm, ou seja, o reservatório quase todo.
- Alertas, com limites fixos no código:
  - `low_reservoir` (crítico) se `reservoir_level_cm < 2.9`;
  - `high_temperature` (aviso) se `> 35 °C`;
  - `high_humidity` (aviso) se `> 12 %`.
- **[BUG?]** O DHT11 mede umidade **do ar** (faixa de 20–90%). Com o limite em 12%, o alerta de umidade fica **ligado o tempo todo**.
- **[BUG?]** Sem histerese: um valor oscilando em volta do limite cria e resolve o alerta a cada leitura (a cada 3 s).
- **[BUG?]** Os zeros falsos do DHT11 **resolvem** os alertas de temperatura e umidade.
- Um alerta não é duplicado enquanto houver outro igual sem resolver (`createIfNotExists`). Marcar como lido e resolver exigem ser o dono.

**Front**
- **[BUG?]** Espera severidades `low | medium | high | critical`; a API usa `info | warning | critical`. "Aviso" e "Informativo" aparecem como texto cru.
- Mostra o nível do reservatório pela porcentagem da API.

## 3. Requisitos (EARS)

**Contrato da leitura**
- **REQ-TEL-01:** O firmware deve enviar o nível do reservatório em **porcentagem** (0–100), calculada com a altura real do reservatório configurada no dispositivo.
- **REQ-TEL-02:** Se um sensor falhar, o firmware deve enviar `null` nos campos desse sensor e manter os campos dos outros.
- **REQ-TEL-03:** O firmware deve enviar `read_at` em UTC, com fuso (`…Z`).
- **REQ-TEL-04:** Se `read_at` vier sem fuso, a API deve usar a hora de recebimento, para continuar aceitando firmwares antigos sem deslocar as leituras.
- **REQ-TEL-05:** O firmware deve enviar uma leitura a cada intervalo configurável, por padrão **60 s**.

**Alertas**
- **REQ-TEL-06:** Quando o nível ficar abaixo do limite de ração baixa, a API deve criar um alerta crítico `low_reservoir`, a menos que já exista um não resolvido.
- **REQ-TEL-07:** A API só deve resolver automaticamente um alerta quando o valor voltar além de uma **margem** (histerese), e não ao cruzar o próprio limite.
- **REQ-TEL-08:** Se um campo vier `null`, a API não deve criar nem resolver alertas daquele campo.
- **REQ-TEL-09:** Os limites e as margens devem ficar em `config/alimentador.php`, configuráveis por variável de ambiente.

**Front**
- **REQ-TEL-10:** O app deve mostrar as severidades `info`, `warning` e `critical` com rótulos em português.

## 4. Critérios de aceitação

Limites propostos (Q2): ração baixa < 15% (resolve ≥ 20%); temperatura > 35 °C (resolve ≤ 33 °C); umidade > 75% (resolve ≤ 70%).

**Ingest (API, `POST /api/v1/ingest/telemetry`)**
- **AC-TEL-01** (REQ-TEL-01, REQ-TEL-03)
  - **Given** o dispositivo autenticado
  - **When** envia `{"reservoir_level_percent":42.5,"temperature":24.1,"humidity":55,"read_at":"2026-12-01T11:00:05Z"}`
  - **Then** recebe **201**, a leitura guarda 42,5%, e `read_at` é 2026-12-01 11:00:05 UTC
- **AC-TEL-02** (REQ-TEL-04)
  - **Given** um firmware antigo
  - **When** envia `read_at: "2026-12-01 08:00:05"` (sem fuso)
  - **Then** recebe **201** e `read_at` é a hora de recebimento
- **AC-TEL-03** (REQ-TEL-01)
  - **Given** `reservoir_level_percent` igual a −1 ou 101, ou `read_at` mais de 5 min no futuro
  - **When** o dispositivo envia
  - **Then** recebe **422**
- **AC-TEL-04** (REQ-TEL-02)
  - **Given** uma leitura com `temperature: null`, `humidity: null` e `reservoir_level_percent: 30`
  - **When** o dispositivo envia
  - **Then** recebe **201** e a leitura é gravada com temperatura e umidade nulas
- **AC-TEL-05** (REQ-TEL-01)
  - **Given** um firmware antigo que envia só `reservoir_level_cm: 15`
  - **When** a leitura é exibida
  - **Then** `reservoir_level_percentage` é 100 (15 cm é mais que a altura de 14 cm, então fica limitado a 100%); e com `reservoir_level_cm: 7`, é 50

**Alertas (API)**
- **AC-TEL-06** (REQ-TEL-06)
  - **Given** nenhum alerta aberto
  - **When** chegam leituras com 14% e depois 10%
  - **Then** existe **um** alerta crítico `low_reservoir` aberto
- **AC-TEL-07** (REQ-TEL-07)
  - **Given** um alerta `low_reservoir` aberto
  - **When** chega uma leitura com 17% (acima do limite, abaixo da margem)
  - **Then** o alerta continua aberto; e **When** chega 20%, **Then** ele é resolvido
- **AC-TEL-08** (REQ-TEL-06, REQ-TEL-07)
  - **Given** a temperatura passa de 34 para 36 °C, depois 34 e depois 33 °C
  - **Then** o alerta `high_temperature` abre com 36, continua aberto com 34 e é resolvido com 33
- **AC-TEL-09** (REQ-TEL-06, REQ-TEL-07)
  - **Given** a umidade passa por 60, 80, 72 e 70%
  - **Then** com 60 não há alerta; com 80 abre `high_humidity`; com 72 continua aberto; com 70 é resolvido
- **AC-TEL-10** (REQ-TEL-08)
  - **Given** alertas `high_temperature` e `high_humidity` abertos
  - **When** chega uma leitura com `temperature: null` e `humidity: null`
  - **Then** os dois continuam abertos
- **AC-TEL-11** (REQ-TEL-09)
  - **Given** `ALIMENTADOR_ALERT_LOW_RESERVOIR_PERCENT=30`
  - **When** chega uma leitura com 25%
  - **Then** o alerta `low_reservoir` é criado
- **AC-TEL-12** (caracterização)
  - **Given** um alerta do dispositivo de outro usuário
  - **When** o usuário tenta marcá-lo como lido ou resolvê-lo
  - **Then** recebe **403** e o alerta não muda

**Firmware (módulo puro, testado no computador)**
- **AC-TEL-13** (REQ-TEL-01)
  - **Given** um reservatório de 14 cm
  - **When** o sensor mede 0; 2,8; 14 e 20 cm de distância
  - **Then** a porcentagem é 100, 80, 0 e 0 (limitada entre 0 e 100)
- **AC-TEL-14** (REQ-TEL-02, REQ-TEL-03)
  - **Given** a distância válida e o DHT11 com falha, às 2026-12-01 11:00:05 UTC
  - **When** o JSON é montado
  - **Then** é `{"reservoir_level_percent":80.0,"temperature":null,"humidity":null,"read_at":"2026-12-01T11:00:05Z"}`, sem `battery_voltage` e sem `bowl_level_cm`
- **AC-TEL-15** (REQ-TEL-02)
  - **Given** o HC-SR04 com falha e o DHT11 ok (24,1 °C, 55%)
  - **When** o JSON é montado
  - **Then** `reservoir_level_percent` é `null`, e temperatura e umidade são enviadas

**Front**
- **AC-TEL-16** (REQ-TEL-10)
  - **Given** alertas com severidade `info`, `warning` e `critical`
  - **When** são exibidos
  - **Then** os rótulos são "Informativo", "Atenção" e "Crítico"

## 5. Contrato

### Dispositivo → API (`POST /api/v1/ingest/telemetry`)

```json
{ "reservoir_level_percent": 80.0, "temperature": 24.1, "humidity": 55.0, "read_at": "2026-12-01T11:00:05Z" }
```

Todos os campos são opcionais e aceitam `null`. Por compatibilidade, `reservoir_level_cm` e `battery_voltage` continuam aceitos. `read_at` sem fuso é substituído pela hora de recebimento.

### Banco

- Coluna nova `telemetry_readings.reservoir_level_percent` (`decimal(5,2)`, aceita nulo).
- `reservoir_level_percentage` (o campo calculado que o app já usa) passa a devolver a coluna nova. Para leituras antigas, só com `reservoir_level_cm`, calcula com a altura configurada (`ALIMENTADOR_RESERVOIR_HEIGHT_CM`, padrão 14).
- Tipos e severidades dos alertas viram Enums PHP (`AlertType`, `AlertSeverity`) com cast no model. As colunas continuam como enum do banco: nenhum valor novo foi necessário, então não há migration para elas (diferente da spec 004).

### Configuração (`config/alimentador.php`)

| Chave | Variável de ambiente | Padrão |
|---|---|---|
| `alerts.low_reservoir_percent` | `ALIMENTADOR_ALERT_LOW_RESERVOIR_PERCENT` | 15 |
| `alerts.low_reservoir_clear_percent` | `ALIMENTADOR_ALERT_LOW_RESERVOIR_CLEAR_PERCENT` | 20 |
| `alerts.high_temperature_c` | `ALIMENTADOR_ALERT_HIGH_TEMPERATURE_C` | 35 |
| `alerts.high_temperature_clear_c` | `ALIMENTADOR_ALERT_HIGH_TEMPERATURE_CLEAR_C` | 33 |
| `alerts.high_humidity_percent` | `ALIMENTADOR_ALERT_HIGH_HUMIDITY_PERCENT` | 75 |
| `alerts.high_humidity_clear_percent` | `ALIMENTADOR_ALERT_HIGH_HUMIDITY_CLEAR_PERCENT` | 70 |
| `reservoir_height_cm` | `ALIMENTADOR_RESERVOIR_HEIGHT_CM` | 14 |

### Firmware

- Kconfig ganha `ALIMENTADOR_RESERVOIR_HEIGHT_MM` (padrão 140, ou seja, 14 cm; em mm porque o Kconfig só aceita inteiros) e `ALIMENTADOR_TELEMETRY_INTERVAL_S` (padrão 60). O `RESERVOIR_HEIGHT_CM = 30` fixo saiu.
- Sem NTP sincronizado, o firmware envia `read_at: null` (o relógio estaria em 1970), e a API usa a hora de recebimento (REQ-TEL-04).
- Novo módulo puro `firmware/components/telemetry/`:

```c
typedef struct { bool has_distance; float distance_cm; bool has_climate; float temperature_c; float humidity_pct; bool has_time; time_t read_at; } telemetry_sample_t;

float  telemetry_reservoir_percent(float distance_cm, float height_cm);   /* 0..100 */
size_t telemetry_json(const telemetry_sample_t *s, float height_cm, char *buf, size_t cap);
```

## 6. Casos de borda e erros

- **Distância maior que a altura** (sensor mal posicionado ou eco falso): vira 0% em vez de a leitura ser descartada, e um registro de log avisa. A leitura dos outros sensores é enviada assim mesmo.
- **Distância negativa ou timeout do HC-SR04:** o nível vai `null`.
- **Alerta aberto e limite alterado na configuração:** vale o limite novo na próxima leitura.
- **Volume de dados:** com 60 s, são ~1.440 linhas por dia por dispositivo (contra ~28.800 hoje). A limpeza de leituras antigas fica fora de escopo (ver Q5).

## 7. Requisitos não funcionais

- **Firmware:** o binário pode crescer no máximo ~1,5 KB (sobram 5% da partição). Se passar disso, a tabela de partições entra como pré-requisito.
- **API:** a avaliação de alertas continua dentro da mesma transação da leitura.
- **Compatibilidade:** firmwares antigos (com `reservoir_level_cm` e `read_at` sem fuso) continuam funcionando, sem deslocar horários.

## 8. Estratégia de testes

- **API:** testes de Feature para AC-TEL-01 a 12 (`TelemetryIngestTest.php`, `TelemetryAlertsTest.php`, `AlertAuthorizationTest.php`), rodados no SQLite e no PostgreSQL 16. Antes de mudar, testes de caracterização provam que o limite de umidade de 12% dispara com 20%, que o zero falso resolve alertas e que o nível calculado com 30 cm aparece como 100% no app.
- **Firmware:** testes no computador para AC-TEL-13 a 15 (`test_telemetry.c`).
- **Front:** Vitest para AC-TEL-16 (`alertUtils.test.ts`).
- **Placa (manual):** desconectar o DHT11 e conferir que a temperatura aparece "—" no app sem resolver alertas; esvaziar o reservatório e conferir um único alerta crítico.

## 9. Fora de escopo

- Marcar o dispositivo como **offline** quando ele para de enviar leituras (o tipo `device_offline` existe, mas nada o gera). Fica para a spec 001, com o status do dispositivo.
- Notificação push ou e-mail dos alertas.
- Limpeza e retenção de leituras antigas.
- Calibração e filtros dos sensores (média de várias medições, descarte de ecos): spec 008.
- Sensor de bateria.

## 10. Perguntas em aberto

| # | Pergunta | Recomendação | Decisão |
|---|---|---|---|
| Q1 | Qual é a altura real do reservatório: 30 cm (firmware) ou 14 cm (API)? | Tratá-la como configuração do dispositivo (Kconfig), já que cada modelo físico pode ter uma altura diferente. A API usa o mesmo padrão só para leituras antigas. | **14 cm** (decisão do usuário, 30/11/2026). O `RESERVOIR_HEIGHT_CM = 30` do firmware está errado. |
| Q2 | Limites dos alertas: ração < 15% (resolve ≥ 20%), temperatura > 35 °C (≤ 33), umidade > 75% (≤ 70)? | **Sim.** 12% de umidade do ar é impossível de atingir num ambiente real; 75% sustentado já favorece mofo na ração. Os limites ficam configuráveis. | aprovada a recomendação |
| Q3 | Enviar o nível em porcentagem pelo firmware, em vez de a API converter cm em %? | **Sim.** A altura é uma característica física do aparelho; quem conhece o aparelho é o firmware. | aprovada a recomendação |
| Q4 | Intervalo de telemetria: 60 s? | **Sim, configurável no Kconfig.** Nível de ração e clima mudam devagar; 3 s só enche o banco. | aprovada a recomendação; **padrão mudado para 300 s (5 min)** pelo usuário em 30/11/2026, no merge com a `main` |
| Q5 | Apagar leituras antigas (ex.: manter 90 dias)? | **Fora desta spec.** Com 60 s, o volume cai 20 vezes; a retenção vira uma tarefa agendada numa spec própria. | aprovada a recomendação |
| Q6 | `read_at` sem fuso: recusar (422) ou usar a hora de recebimento? | **Usar a hora de recebimento.** Recusar quebraria os dispositivos com firmware antigo até serem atualizados. | aprovada a recomendação |

## 11. Rastreabilidade

| AC | Teste(s) |
|---|---|
| AC-TEL-01 | `Alimentador/tests/Feature/Api/V1/TelemetryIngestTest.php::test_reading_with_percent_and_utc_time` |
| AC-TEL-02 | `Alimentador/tests/Feature/Api/V1/TelemetryIngestTest.php::test_read_at_without_timezone_uses_receipt_time`<br>`Alimentador/tests/Feature/Api/V1/TelemetryIngestTest.php::test_null_read_at_from_unsynced_clock_uses_receipt_time` |
| AC-TEL-03 | `Alimentador/tests/Feature/Api/V1/TelemetryIngestTest.php::test_invalid_values_are_rejected` |
| AC-TEL-04 | `Alimentador/tests/Feature/Api/V1/TelemetryIngestTest.php::test_failed_sensor_fields_are_stored_as_null` |
| AC-TEL-05 | `Alimentador/tests/Feature/Api/V1/TelemetryIngestTest.php::test_legacy_centimeters_are_converted_with_14_cm_height` |
| AC-TEL-06 | `Alimentador/tests/Feature/Api/V1/TelemetryAlertsTest.php::test_low_reservoir_creates_a_single_critical_alert`<br>`Alimentador/tests/Feature/Api/V1/TelemetryAlertsTest.php::test_legacy_centimeter_readings_also_trigger_low_reservoir` |
| AC-TEL-07 | `Alimentador/tests/Feature/Api/V1/TelemetryAlertsTest.php::test_low_reservoir_resolves_only_past_the_margin` |
| AC-TEL-08 | `Alimentador/tests/Feature/Api/V1/TelemetryAlertsTest.php::test_high_temperature_with_hysteresis` |
| AC-TEL-09 | `Alimentador/tests/Feature/Api/V1/TelemetryAlertsTest.php::test_high_humidity_with_realistic_threshold` |
| AC-TEL-10 | `Alimentador/tests/Feature/Api/V1/TelemetryAlertsTest.php::test_null_values_do_not_change_alerts` |
| AC-TEL-11 | `Alimentador/tests/Feature/Api/V1/TelemetryAlertsTest.php::test_thresholds_come_from_configuration` |
| AC-TEL-12 | `Alimentador/tests/Feature/Api/V1/AlertAuthorizationTest.php::test_user_cannot_touch_alerts_of_other_users_device` |
| AC-TEL-13 | `firmware/test/host/test_telemetry.c::test_AC_TEL_13_percent_from_distance` |
| AC-TEL-14 | `firmware/test/host/test_telemetry.c::test_AC_TEL_14_failed_climate_sensor_sends_null`<br>`firmware/test/host/test_telemetry.c::test_AC_TEL_14_refuses_small_buffer`<br>`firmware/test/host/test_telemetry.c::test_AC_TEL_14_unsynced_clock_sends_null_read_at` |
| AC-TEL-15 | `firmware/test/host/test_telemetry.c::test_AC_TEL_15_failed_distance_sensor_keeps_climate` |
| AC-TEL-16 | `Alimentador-Automatico-front/src/pages/alerts/components/alertUtils.test.ts` › "AC-TEL-16: %s aparece como "%s"" |

Os testes de caracterização (umidade de 20% disparando alerta, zero falso resolvendo alerta, alerta de ração em cm) foram escritos, vistos passando no código antigo e substituídos pelos testes dos ACs. Os testes da API rodam no SQLite e no PostgreSQL 16.

Integração no firmware (`main.c`, sem teste automático, coberta pelo checklist):
- REQ-TEL-02: `telemetry_task` marca `has_distance`/`has_climate` conforme cada sensor responde.
- REQ-TEL-03/04: `has_time = g_time_synced`; o horário vai em UTC.
- REQ-TEL-05: intervalo `CONFIG_ALIMENTADOR_TELEMETRY_INTERVAL_S`.

### Checklist manual na placa (pendente)
- [ ] Conferir com uma régua que o reservatório cheio mostra ~100% e vazio ~0% no app (altura de 14 cm no `menuconfig`).
- [ ] Desconectar o DHT11 e ver temperatura e umidade como "—" no app, sem resolver alertas abertos.
- [ ] Esvaziar o reservatório e ver um único alerta "Crítico"; reabastecer e vê-lo resolvido.
- [ ] Rodar `php artisan migrate` no PostgreSQL de produção.
