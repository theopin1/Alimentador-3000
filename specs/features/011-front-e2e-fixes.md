# 011: Defeitos do front encontrados no teste ponta a ponta

| Campo | Valor |
|---|---|
| Status | **approved** (30/11/2026, o usuário autorizou a correção depois do teste ponta a ponta) |
| Área (prefixo dos IDs) | E2E |
| Subprojeto | Front |
| Código envolvido | `pages/devices/components/PairDeviceModal.tsx`, `hooks/usePairDevice.ts`; `pages/device-detail/components/ScheduleFormModal.tsx`, `DeviceEditModal.tsx`, `services/api.ts`; `strings/pt-br/alerts.ts` |
| Specs relacionadas | 010 (estado dos modais), 003 (recusas da API para agendamentos), 002 (tipos de alerta) |

## 1. Contexto e problema

O teste do app rodando (API e PostgreSQL no Docker, front no navegador e um dispositivo simulado) passou em todos os fluxos, mas mostrou 3 defeitos que **já existiam antes da refatoração**.

## 2. Comportamento atual

1. **[BUG] Laço infinito na lista de alimentadores.** O `PairDeviceModal` fica montado mesmo fechado e tem um `useEffect(() => { if (!isOpen) reset(); }, [isOpen, reset])`. O `reset` do `usePairDevice` é recriado a cada render e chama `setFieldErrors({})` (um objeto novo a cada vez), então cada execução força outro render: ~100 erros *"Maximum update depth exceeded"* por segundo e CPU ocupada enquanto a lista está aberta. O lint não pega porque o `setState` está dentro de outra função.
2. **[BUG] Mensagem da API perdida nos formulários.** O interceptor do axios rejeita com um objeto simples (`{ message, status, errors }`), mas o `ScheduleFormModal` e o `DeviceEditModal` só leem a mensagem quando o erro é um `Error`. Quando a API recusa um agendamento (horário repetido, limite de 20) ou uma edição do alimentador, o app mostra só o texto genérico.
3. **[BUG] Tipos de alerta sem tradução.** `strings/pt-br/alerts.ts` não tem `high_humidity` (aparece "High Humidity") e escreve `feeding_failure`, enquanto a API usa `feeding_failed`.

## 3. Requisitos (EARS)

- **REQ-E2E-01:** A lista de alimentadores não deve renderizar em laço com o modal de pareamento fechado.
- **REQ-E2E-02:** Ao abrir o modal de pareamento, o formulário deve estar vazio, mesmo que algo tenha sido digitado antes (comportamento atual, mantido).
- **REQ-E2E-03:** Quando a API recusar o envio de um formulário, o app deve mostrar a mensagem enviada pela API.
- **REQ-E2E-04:** Todos os tipos de alerta da API (`low_reservoir`, `high_temperature`, `high_humidity`, `device_offline`, `feeding_failed`) devem ter um título em português.

## 4. Critérios de aceitação

- **AC-E2E-01** (REQ-E2E-01)
  - **Given** o `PairDeviceModal` montado e fechado
  - **When** ele renderiza
  - **Then** não aparece nenhum erro *"Maximum update depth exceeded"* no console
- **AC-E2E-02** (REQ-E2E-02, caracterização)
  - **Given** o modal de pareamento aberto, com um serial digitado
  - **When** ele é fechado e aberto de novo
  - **Then** o campo do serial está vazio
- **AC-E2E-03** (REQ-E2E-03)
  - **Given** o formulário de agendamento
  - **When** o envio falha com `{ message: "Já existe um agendamento neste horário.", status: 422 }`
  - **Then** o app mostra *"Já existe um agendamento neste horário."*
- **AC-E2E-04** (REQ-E2E-03)
  - **Given** o formulário de edição do alimentador
  - **When** a API responde 422 com `{"message":"O nome é muito longo."}`
  - **Then** o app mostra *"O nome é muito longo."*
- **AC-E2E-05** (REQ-E2E-04)
  - **Given** cada um dos 5 tipos de alerta da API
  - **When** o título é formatado
  - **Then** ele está em português: "Reservatório baixo", "Temperatura alta", "Umidade alta", "Dispositivo offline" e "Falha na alimentação"

## 5. Contrato

Sem mudança na API. Internamente:
- o `PairDeviceModal` **mantém** o efeito que chama `reset()` quando o modal fecha, e o `reset` do `usePairDevice` passa a ser estável entre renders (`useCallback` sem dependências). Assim o efeito só roda quando `isOpen` muda, e o laço some;
  - *Desvio do plano inicial:* o padrão `key={useOpenCount(isOpen)}` da spec 010 foi descartado aqui porque o `usePairDevice` (e com ele o `isSubmitting`) precisa continuar no `PairDeviceModal`: é ele que bloqueia o fechamento pelo Esc e pelo Cancelar durante o envio (`handleCancel`). Mover o hook para um componente interno com `key` tiraria esse estado do alcance do `Modal`;
- `services/api.ts` ganha `errorMessage(error, fallback)`, que lê a mensagem tanto de um `Error` quanto do objeto do interceptor, e os dois formulários passam a usá-la.

## 8. Estratégia de testes

Vitest + Testing Library + MSW: `PairDeviceModal.test.tsx` (AC-E2E-01 e 02), `ScheduleFormModal.test.tsx` (AC-E2E-03), `DeviceEditModal.test.tsx` (AC-E2E-04) e `alertUtils.test.ts` (AC-E2E-05). Depois, de novo no navegador: lista de alimentadores sem erros no console, recusa de horário repetido com a mensagem certa e alerta de umidade em português.

## 11. Rastreabilidade

| AC | Teste(s) |
|---|---|
| AC-E2E-01 | `Alimentador-Automatico-front/src/pages/devices/components/PairDeviceModal.test.tsx` › "AC-E2E-01: fechado, não entra em laço de renderização" |
| AC-E2E-02 | `Alimentador-Automatico-front/src/pages/devices/components/PairDeviceModal.test.tsx` › "AC-E2E-02: reabre com o formulário vazio" |
| AC-E2E-03 | `Alimentador-Automatico-front/src/pages/device-detail/components/ScheduleFormModal.test.tsx` › "AC-E2E-03: mostra a mensagem que a API mandou ao recusar" |
| AC-E2E-04 | `Alimentador-Automatico-front/src/pages/device-detail/components/DeviceEditModal.test.tsx` › "AC-E2E-04: mostra a mensagem que a API mandou ao recusar" |
| AC-E2E-05 | `Alimentador-Automatico-front/src/pages/alerts/components/alertUtils.test.ts` › "AC-E2E-05: %s aparece como \"%s\"" (`it.each` com os 5 tipos) |
