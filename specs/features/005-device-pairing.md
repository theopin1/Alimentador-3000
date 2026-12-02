# 005: Pareamento do alimentador

| Campo | Valor |
|---|---|
| Status | **implemented** na branch `refactor`, sem commit (aguardando autorização e merge na `main`) |
| Área (prefixo dos IDs) | PAIR |
| Subprojeto | API |
| Código envolvido | `Alimentador/app/Services/DeviceService.php`, `Http/Controllers/Api/V1/DeviceController.php`, `Http/Requests/PairDeviceRequest.php`, `Services/FeedingService.php::getEventHistory`, `Services/TelemetryService.php::getHistory`, `Services/AlertService.php::listForUser`, `database/seeders/DeviceSeeder.php`, `routes/console.php` |
| Specs relacionadas | 001 (autenticação e comandos de token) |

## 1. Contexto e problema

O dono vincula o alimentador à conta digitando o serial impresso no aparelho, e pode desvinculá-lo para vender ou dar. Hoje, **quando um alimentador muda de dono, o novo dono herda tudo do anterior**: os agendamentos continuam soltando ração nos horários de outra pessoa, e o histórico, a telemetria e os alertas antigos aparecem para quem acabou de parear. Além disso, não existe forma oficial de **cadastrar um alimentador novo** na API; só o seeder, com tokens previsíveis.

## 2. Comportamento atual

**Parear (`POST /api/v1/devices/pair`)**
- Valida `serial_code` com 16 caracteres e existente (`exists`), senão 422 *"Alimentador não encontrado. Verifique o código serial."*.
- Se o dispositivo já tem dono, 409 *"Este alimentador já está vinculado a outro usuário."*. **[BUG?]** Isso vale até quando o dono é **o próprio usuário**, que recebe uma mensagem enganosa.
- Grava `user_id`, `name` (se enviado) e `paired_at`; responde 200 com o dispositivo.
- **[BUG?]** Sem limite próprio de tentativas: com 120 req/min, dá para testar seriais em série.

**Desparear (`DELETE /api/v1/devices/{id}`)**
- Só o dono; zera `user_id`, `paired_at` e `name`.
- **[BUG?]** Mantém os **agendamentos**: o alimentador continua soltando ração nos horários do dono anterior, inclusive depois de ser pareado por outra pessoa.
- **[BUG?]** Mantém comandos manuais **pendentes** e alertas **abertos**.
- **[BUG?]** Histórico de alimentação, telemetria e alertas não são filtrados por dono: o novo dono vê tudo do anterior.

**Cadastro de fábrica**
- `DeviceSeeder` cria dois dispositivos com tokens **previsíveis** (`plain-text-token-for-esp32-…`), sem proteção contra rodar em produção. Não é chamado pelo `DatabaseSeeder`.
- Não há comando para cadastrar um alimentador novo com serial e token aleatórios.

## 3. Requisitos (EARS)

- **REQ-PAIR-01:** Quando o dono parear de novo um alimentador que já é dele, a API deve responder 200 e atualizar o nome, se enviado.
- **REQ-PAIR-02:** A API deve limitar as tentativas de pareamento por usuário (padrão: 10/min).
- **REQ-PAIR-03:** Quando o dono desparear um alimentador, a API deve, na mesma transação: apagar os agendamentos, marcar como `timeout` os comandos manuais pendentes e resolver os alertas abertos.
- **REQ-PAIR-04:** A API deve mostrar a cada dono só o histórico de alimentação, a telemetria e os alertas registrados a partir do seu `paired_at`.
- **REQ-PAIR-05:** Um administrador deve poder cadastrar um alimentador novo com `php artisan device:provision`, que gera um serial de 16 caracteres e um token aleatório, e mostra os dois uma única vez.
- **REQ-PAIR-06:** O `DeviceSeeder` não deve rodar em produção e deve gerar tokens aleatórios, mostrando-os no terminal.

## 4. Critérios de aceitação

**Parear**
- **AC-PAIR-01** (caracterização)
  - **Given** um alimentador sem dono
  - **When** o usuário o pareia com `name: "Rex"`
  - **Then** recebe 200; o alimentador fica com o usuário, o nome e o `paired_at`
- **AC-PAIR-02** (caracterização)
  - **Given** um alimentador de outro usuário
  - **When** alguém tenta pareá-lo
  - **Then** recebe 409 e nada muda
- **AC-PAIR-03** (REQ-PAIR-01)
  - **Given** um alimentador do próprio usuário
  - **When** ele o pareia de novo com `name: "Rex 2"`
  - **Then** recebe 200, o nome vira "Rex 2" e o `paired_at` não muda
- **AC-PAIR-04** (caracterização)
  - **Given** um serial inexistente ou com tamanho diferente de 16
  - **When** o usuário tenta parear
  - **Then** recebe 422
- **AC-PAIR-05** (REQ-PAIR-02)
  - **Given** um usuário
  - **When** ele faz 11 tentativas de pareamento em 1 minuto
  - **Then** a 11ª recebe 429

**Desparear**
- **AC-PAIR-06** (REQ-PAIR-03)
  - **Given** um alimentador com 2 agendamentos, 1 comando manual pendente e 1 alerta aberto
  - **When** o dono o despareia
  - **Then** os agendamentos somem, o comando vira `timeout`, o alerta é resolvido e o alimentador fica sem dono
- **AC-PAIR-07** (REQ-PAIR-03)
  - **Given** um alimentador despareado
  - **When** ele consulta seus agendamentos (`GET /ingest/schedules`) e comandos
  - **Then** recebe listas vazias
- **AC-PAIR-08** (caracterização)
  - **Given** um alimentador de outro usuário
  - **When** alguém tenta vê-lo, editá-lo ou despareá-lo
  - **Then** recebe 403

**Dados de cada dono**
- **AC-PAIR-09** (REQ-PAIR-04)
  - **Given** um alimentador com eventos, leituras e alertas do dono A, despareado e depois pareado pelo dono B
  - **When** B lista o histórico, a telemetria e os alertas
  - **Then** vê só o que foi registrado depois do seu `paired_at`; os registros de A continuam no banco

**Cadastro**
- **AC-PAIR-10** (REQ-PAIR-05)
  - **When** o administrador roda `php artisan device:provision`
  - **Then** o comando mostra um serial de 16 caracteres (letras maiúsculas e números, sem `0`, `O`, `1`, `I`) e um token de 64 caracteres; o dispositivo existe sem dono; o token é aceito nas rotas de ingest
- **AC-PAIR-11** (REQ-PAIR-05)
  - **When** o comando roda duas vezes
  - **Then** os seriais e os tokens são diferentes
- **AC-PAIR-12** (REQ-PAIR-06)
  - **Given** `APP_ENV=production`
  - **When** alguém roda o `DeviceSeeder`
  - **Then** nada é criado e o seeder avisa que não roda em produção; em ambiente local, cria dispositivos com tokens aleatórios e os mostra

## 5. Contrato

- `POST /api/v1/devices/pair`: 200 também para o próprio dono (antes, 409); 429 depois de 10 tentativas/min por usuário (limitador `pairing`).
- `DELETE /api/v1/devices/{id}`: mesma resposta de hoje, com a limpeza da REQ-PAIR-03.
- `GET /devices/{id}/events`, `GET /devices/{id}/telemetry`, `GET /devices/{id}/telemetry/latest` e `GET /alerts`: filtram por `paired_at` do dono atual.
- Comandos: `php artisan device:provision [--count=1]`.

## 6. Casos de borda e erros

- **Venda com agendamentos:** ao desparear, o firmware recebe a lista vazia na próxima consulta (até 30 s depois) e para de alimentar nos horários antigos.
- **Desparear com comando pendente:** o comando vira `timeout`, e o firmware não o recebe mais (a spec 004 só entrega comandos pendentes).
- **Mesmo dono despareia e pareia de novo:** é um pareamento novo, com `paired_at` novo; o histórico anterior deixa de aparecer. Ver Q2.
- **Serial digitado com minúsculas ou espaços:** fora de escopo; hoje o serial é comparado exatamente. Ver Q4.

## 7. Requisitos não funcionais

- A limpeza do desparear roda numa transação: ou tudo é limpo, ou nada.
- Os filtros por `paired_at` usam os índices existentes (`device_id` + data).

## 8. Estratégia de testes

- **API:** testes de Feature para AC-PAIR-01 a 09 (`DevicePairingTest.php`, `DeviceOwnershipDataTest.php`), rodados no SQLite e no PostgreSQL 16; testes de comando e seeder para AC-PAIR-10 a 12. Os ACs de caracterização são escritos primeiro e devem passar no código atual.

## 9. Fora de escopo

- Confirmação física do pareamento (apertar um botão no alimentador).
- Transferência direta entre usuários (sem desparear).
- Mudanças no front: as respostas continuam com os mesmos formatos.

## 10. Perguntas em aberto

| # | Pergunta | Recomendação | Decisão |
|---|---|---|---|
| Q1 | Ao desparear, apagar os agendamentos ou só desativá-los? | **Apagar.** Desativados, eles voltariam a aparecer para o próximo dono e poderiam ser reativados por engano. | aprovada a recomendação |
| Q2 | O histórico antigo (eventos, telemetria, alertas) deve ser apagado ou só escondido do novo dono? | **Só escondido** (filtro por `paired_at`). Apagar é irreversível; esconder protege a privacidade e preserva os dados para suporte. Se o mesmo dono parear de novo, ele também deixa de ver o histórico antigo (simples e previsível). | aprovada a recomendação |
| Q3 | Limite de tentativas de pareamento? | **10/min por usuário.** Ninguém digita 10 seriais por minuto, e isso torna inviável tentar seriais em série. | aprovada a recomendação |
| Q4 | Aceitar o serial com minúsculas ou espaços? | **Não nesta spec.** O front já valida o tamanho; normalizar entra numa spec do front se houver reclamação. | aprovada a recomendação |
| Q5 | Criar o comando `device:provision` e restringir o `DeviceSeeder`? | **Sim.** É a forma segura de cadastrar alimentadores novos, sem tokens previsíveis no código. | aprovada a recomendação |

## 11. Rastreabilidade

| AC | Teste(s) |
|---|---|
| AC-PAIR-01 | `Alimentador/tests/Feature/Api/V1/DevicePairingTest.php::test_pairs_a_free_device` |
| AC-PAIR-02 | `Alimentador/tests/Feature/Api/V1/DevicePairingTest.php::test_cannot_pair_a_device_owned_by_someone_else` |
| AC-PAIR-03 | `Alimentador/tests/Feature/Api/V1/DevicePairingTest.php::test_re_pairing_own_device_is_idempotent` |
| AC-PAIR-04 | `Alimentador/tests/Feature/Api/V1/DevicePairingTest.php::test_unknown_or_malformed_serial_is_rejected` |
| AC-PAIR-05 | `Alimentador/tests/Feature/Api/V1/DevicePairingTest.php::test_pairing_attempts_are_rate_limited_per_user` |
| AC-PAIR-06 | `Alimentador/tests/Feature/Api/V1/DevicePairingTest.php::test_unpairing_cleans_up_the_previous_owner_state` |
| AC-PAIR-07 | `Alimentador/tests/Feature/Api/V1/DevicePairingTest.php::test_unpaired_device_gets_nothing_to_do` |
| AC-PAIR-08 | `Alimentador/tests/Feature/Api/V1/DevicePairingTest.php::test_only_the_owner_can_see_edit_or_unpair` |
| AC-PAIR-09 | `Alimentador/tests/Feature/Api/V1/DeviceOwnershipDataTest.php::test_new_owner_only_sees_data_from_their_pairing_onwards` |
| AC-PAIR-10 | `Alimentador/tests/Feature/Console/ProvisionDeviceCommandTest.php::test_provisions_a_free_device_with_working_token` |
| AC-PAIR-11 | `Alimentador/tests/Feature/Console/ProvisionDeviceCommandTest.php::test_each_device_gets_its_own_serial_and_token` |
| AC-PAIR-12 | `Alimentador/tests/Feature/Console/ProvisionDeviceCommandTest.php::test_seeder_refuses_to_run_in_production`<br>`Alimentador/tests/Feature/Console/ProvisionDeviceCommandTest.php::test_seeder_uses_random_tokens_locally` |

Os testes da API rodam no SQLite e no PostgreSQL 16. Os ACs de caracterização (01, 02, 04 e 08) passaram no código antigo antes das mudanças.
