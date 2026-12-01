# 008: Leitura dos sensores no firmware

| Campo | Valor |
|---|---|
| Status | **implemented** na branch `refactor`, sem commit (aguardando autorização, merge na `main` e teste na placa) |
| Área (prefixo dos IDs) | SEN |
| Subprojeto | Firmware |
| Código envolvido | `firmware/main/main.c` (`hcsr04_read_cm`, `dht11_read`, `telemetry_task`); novo `firmware/sdkconfig.defaults` |
| Specs relacionadas | 002 (telemetria: o que é enviado), 007 (espaço na flash) |

## 1. Contexto e problema

A spec 002 definiu **o que** o firmware envia (porcentagem, `null` para sensor com falha, UTC). Esta trata de **como** ele lê os sensores. Hoje cada valor vem de uma única leitura sem filtro, e o driver do DHT11 tem falhas que fazem a leitura falhar à toa ou, pior, **aceitar 0 °C e 0% como se fossem reais**. Além disso, a partição do app tem só **5% livre**, o que trava qualquer evolução do firmware.

## 2. Comportamento atual

**HC-SR04 (`hcsr04_read_cm`)**
- Faz **uma** medição por leitura e devolve a distância, ou −1 se não houver eco em 3 ms.
- **[BUG?]** Sem filtro: um eco falso (comum com ração granulada, que espalha o som) vira uma leitura de nível errada, e um único valor ruim pode abrir ou resolver o alerta de ração baixa (spec 002).

**DHT11 (`dht11_read`)**
- **[BUG?]** O contador de timeout **não é zerado** entre as três esperas do início da resposta (~20–40 µs, 80 µs e 80 µs). Somadas, passam do limite de 100 iterações, então a leitura pode falhar mesmo com o sensor respondendo normalmente.
- **[BUG?]** A leitura dos 40 bits roda **com interrupções ligadas**. As interrupções do Wi‑Fi atrasam o laço, trocam bits e derrubam o checksum.
- **[BUG?]** Um quadro todo em zero (`00 00 00 00 00`) passa no checksum (0 = 0) e vira **0 °C e 0%** aceitos como leitura válida. É o que acontece com a linha de dados presa em nível baixo.
- **[BUG?]** Não confere a faixa do sensor (0–50 °C e 20–90%).
- Amostra cada bit 35 µs depois da subida. O bit 0 dura ~26–28 µs e o bit 1 ~70 µs, então a margem para o bit 0 é de só ~7 µs.
- Ignora os decimais da temperatura (`data[3]`), que as versões novas do DHT11 enviam.

**Flash**
- Partição padrão (`factory` de 1 MB). Depois das specs 007, 004, 009 e 002, o binário tem `0xf2570` bytes: **5% livre**.

## 3. Requisitos (EARS)

**Nível (HC-SR04)**
- **REQ-SEN-01:** O firmware deve medir a distância 5 vezes por leitura e usar a **mediana** das medições válidas.
- **REQ-SEN-02:** Se menos de 3 das 5 medições forem válidas, o firmware deve considerar a leitura do nível como falha (`null`, spec 002).

**Temperatura e umidade (DHT11)**
- **REQ-SEN-03:** O firmware deve capturar os tempos dos 40 bits com as interrupções desligadas e decodificá-los depois, fora da seção crítica.
- **REQ-SEN-04:** O firmware deve classificar cada bit pela duração do pulso alto (1 se ≥ 50 µs), em vez de amostrar num instante fixo.
- **REQ-SEN-05:** O firmware deve recusar o quadro do DHT11 se o checksum falhar, se todos os bytes forem zero, ou se a temperatura ficar fora de 0–50 °C ou a umidade fora de 20–90%.
- **REQ-SEN-06:** O firmware deve usar o byte de decimais da temperatura.
- **REQ-SEN-07:** Cada espera do protocolo do DHT11 deve ter seu próprio limite de tempo.

**Flash**
- **REQ-SEN-08:** O firmware deve usar a tabela de partições "single app large" (app de 1500 KB), mantendo a NVS no mesmo lugar.

## 4. Critérios de aceitação

**Nível (módulo puro, testado no computador)**
- **AC-SEN-01** (REQ-SEN-01)
  - **Given** as medições 7,0; 7,1; 6,9; 40,0 e 7,0 cm
  - **When** o firmware calcula a distância
  - **Then** o resultado é 7,0 cm (o eco falso de 40 cm é descartado pela mediana)
- **AC-SEN-02** (REQ-SEN-01)
  - **Given** as medições 8,0; −1; 7,0; −1 e 9,0 cm (duas sem eco)
  - **Then** o resultado é 8,0 cm (mediana das 3 válidas)
- **AC-SEN-03** (REQ-SEN-02)
  - **Given** só 2 medições válidas de 5
  - **Then** a leitura do nível é falha

**DHT11 (módulo puro, testado no computador)**
- **AC-SEN-04** (REQ-SEN-04)
  - **Given** 40 pulsos altos, com 26 µs para os bits 0 e 70 µs para os bits 1
  - **When** o firmware monta os bytes
  - **Then** os 5 bytes correspondem aos bits enviados
- **AC-SEN-05** (REQ-SEN-05, REQ-SEN-06)
  - **Given** o quadro `55, 0, 24, 3, 82` (checksum certo)
  - **Then** a leitura é 24,3 °C e 55%
- **AC-SEN-06** (REQ-SEN-05)
  - **Given** o quadro `55, 0, 24, 3, 81` (checksum errado)
  - **Then** a leitura é recusada
- **AC-SEN-07** (REQ-SEN-05)
  - **Given** o quadro `0, 0, 0, 0, 0`
  - **Then** a leitura é recusada, apesar do checksum "certo"
- **AC-SEN-08** (REQ-SEN-05)
  - **Given** quadros com checksum certo e temperatura de 60 °C, ou umidade de 5% ou 95%
  - **Then** são recusados

**Flash**
- **AC-SEN-09** (REQ-SEN-08)
  - **Given** um build a partir do `sdkconfig.defaults`
  - **When** o `idf.py build` termina
  - **Then** a menor partição de app tem 1500 KB (`0x177000`) e sobram pelo menos 30% livres

## 5. Contrato

Novo módulo puro `firmware/components/sensors/`:

```c
#define SENSORS_ULTRASONIC_SAMPLES 5

/* Mediana das medições >= 0; false se houver menos de 3 válidas. */
bool sensors_distance_median(const float samples[], size_t n, float *out_cm);

/* Monta os 5 bytes a partir das durações dos 40 pulsos altos (µs). */
void sensors_dht11_bytes_from_pulses(const uint16_t high_us[40], uint8_t out[5]);

/* Valida checksum, quadro zerado e faixas; preenche temperatura (com decimal) e umidade. */
bool sensors_dht11_decode(const uint8_t data[5], float *temperature_c, float *humidity_pct);
```

No `main.c`, `hcsr04_read_cm` continua fazendo uma medição; a `telemetry_task` chama 5 vezes (com 60 ms entre elas, o intervalo mínimo do HC-SR04) e passa para `sensors_distance_median`. `dht11_read` passa a só capturar os pulsos, dentro de `portENTER_CRITICAL`, com um limite de tempo por espera, e chama as duas funções de decodificação.

`firmware/sdkconfig.defaults` (novo): `CONFIG_PARTITION_TABLE_SINGLE_APP_LARGE=y`.

## 6. Casos de borda e erros

- **Ração muito perto do sensor** (menos de ~2 cm, a zona cega do HC-SR04): as medições tendem a falhar ou a dar valores aleatórios; com a mediana, ou a leitura falha (nível `null`) ou o valor fica limitado a 100% pela spec 002.
- **Seção crítica do DHT11:** dura ~4 ms (40 bits de até ~120 µs). Fica dentro do limite do watchdog de interrupções e não atrapalha o Wi‑Fi de forma perceptível.
- **Quem já tem um `sdkconfig` local:** o `sdkconfig.defaults` só vale para `sdkconfig` novo. É preciso apagar o `sdkconfig` (e reconfigurar URL, token, fuso, altura e intervalo no `menuconfig`) ou mudar a partição no `menuconfig` (Partition Table → Single factory app (large), no OTA). O primeiro `idf.py flash` depois disso grava a tabela nova.
- **Dados já gravados na placa:** a NVS fica no mesmo endereço nas duas tabelas, então o Wi‑Fi salvo pelo app ESP-Touch e o estado dos disparos (spec 007) continuam lá.

## 7. Requisitos não funcionais

- **Tempo da leitura:** 5 medições do HC-SR04 com 60 ms entre elas somam ~0,3 s, a cada 60 s.
- **Tamanho:** depois da troca de partição, sobra espaço para as próximas specs (meta: ≥ 30% livre).

## 8. Estratégia de testes

- **Testes no computador:** AC-SEN-01 a 08 em `firmware/test/host/test_sensors.c`, com o Unity no container ESP-IDF, como nas specs anteriores.
- **Build:** AC-SEN-09 conferido na saída do `idf.py build` (o CI do firmware já roda o build).
- **Placa (manual):**
  - comparar o nível do app com uma régua, com o reservatório cheio, pela metade e vazio;
  - deixar a placa 1 hora ligada e conferir no monitor que as falhas do DHT11 ficam raras (menos de 1 em cada 10 leituras);
  - conferir que o Wi‑Fi salvo continua funcionando depois de gravar a tabela de partições nova.

**Atualização no merge com a `main` (30/11/2026):** o hardware mudou no commit `28be335`. O HC-SR04 passou para os pinos 4 (Trig) e 22 (Echo), com limite de 30 ms por medição e pull-down no Echo; com 5 medições, o pior caso da leitura do nível sobe para ~0,6 s, ainda muito abaixo do intervalo de 5 min. O servo saiu: o atuador agora é um motor DC numa ponte H (GPIO 26/27) com um LED no GPIO 25. O suporte a HTTPS (pacote de certificados) aumentou o binário em ~62 KB; a partição continua com 31% livre.

## 9. Fora de escopo

- Compensar a velocidade do som pela temperatura: em 14 cm, a diferença entre 10 °C e 35 °C é de cerca de 6 mm, menos que a precisão do HC-SR04.
- Trocar o DHT11 por um sensor melhor (DHT22, SHT31).
- Atualização pela rede (OTA), que exigiria duas partições de app.

## 10. Perguntas em aberto

| # | Pergunta | Recomendação | Decisão |
|---|---|---|---|
| Q1 | Quantas medições por leitura do nível? | **5, com mediana.** Mediana descarta ecos falsos isolados, o que uma média não faz; 5 é o mínimo para tolerar 2 falhas. | aprovada a recomendação |
| Q2 | Desligar as interrupções durante a leitura do DHT11? | **Sim, só durante a captura dos pulsos (~4 ms).** É a prática do próprio exemplo da Espressif e elimina a principal causa de checksum errado. | aprovada a recomendação |
| Q3 | Trocar para a partição "single app large" (1500 KB) agora? | **Sim.** É a mudança mais simples para sair dos 5% livres; a NVS fica no mesmo lugar. OTA, que precisaria de duas partições, fica para quando houver necessidade. | aprovada a recomendação |
| Q4 | Tentar ler o DHT11 de novo quando falhar? | **Não.** Com a seção crítica e os limites corrigidos, as falhas devem ser raras; a leitura seguinte vem em 60 s e a falha já é enviada como `null`. | aprovada a recomendação |

## 11. Rastreabilidade

| AC | Teste(s) |
|---|---|
| AC-SEN-01 | `firmware/test/host/test_sensors.c::test_AC_SEN_01_median_discards_false_echo` |
| AC-SEN-02 | `firmware/test/host/test_sensors.c::test_AC_SEN_02_median_of_valid_samples` |
| AC-SEN-03 | `firmware/test/host/test_sensors.c::test_AC_SEN_03_too_few_valid_samples_fail` |
| AC-SEN-04 | `firmware/test/host/test_sensors.c::test_AC_SEN_04_bits_from_pulse_widths` |
| AC-SEN-05 | `firmware/test/host/test_sensors.c::test_AC_SEN_05_decodes_valid_frame_with_decimal` |
| AC-SEN-06 | `firmware/test/host/test_sensors.c::test_AC_SEN_06_rejects_bad_checksum` |
| AC-SEN-07 | `firmware/test/host/test_sensors.c::test_AC_SEN_07_rejects_all_zero_frame` |
| AC-SEN-08 | `firmware/test/host/test_sensors.c::test_AC_SEN_08_rejects_out_of_range` |
| AC-SEN-09 | Saída do `idf.py build` (o CI do firmware roda o build): *"Smallest app partition is 0x177000 bytes. 0x848d0 bytes (35%) free."* |

Os testes AC-SEN-03, 06, 07 e 08 (casos de recusa) passaram já com o esqueleto, que sempre recusa; ficaram como proteção e continuaram passando com a implementação. Os casos positivos (01, 02, 04 e 05) foram vistos falhando antes.

Integração no firmware (`main.c`, sem teste automático, coberta pelo checklist):
- REQ-SEN-01/02: `telemetry_task` faz 5 medições com 60 ms entre elas e chama `sensors_distance_median`.
- REQ-SEN-03/07: `dht11_read` captura os 40 pulsos dentro de `portENTER_CRITICAL`, com `dht11_wait_while` limitando cada espera.
- REQ-SEN-08: `firmware/sdkconfig.defaults`.

### Checklist manual na placa (pendente)
- [ ] Mudar a partição no `menuconfig` (ou apagar o `sdkconfig`) e gravar com `idf.py flash`.
- [ ] Conferir que o Wi‑Fi salvo continua funcionando depois da gravação.
- [ ] Comparar o nível do app com uma régua: cheio, pela metade e vazio.
- [ ] Deixar 1 hora ligada e conferir no monitor que as falhas do DHT11 ficam abaixo de 1 em 10 leituras.
