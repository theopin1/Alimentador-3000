# 010: Estado dos formulários do front sem `setState` em efeito

| Campo | Valor |
|---|---|
| Status | **implemented** na branch `refactor`, sem commit (aguardando autorização e merge na `main`) |
| Área (prefixo dos IDs) | FORM |
| Subprojeto | Front |
| Código envolvido | `pages/device-detail/components/ScheduleFormModal.tsx`, `pages/device-detail/components/DeviceEditModal.tsx`, `pages/alerts/components/AlertDetailModal.tsx`, `pages/history/HistoryPage.tsx` |
| Specs relacionadas | 003 (validação de porção no `ScheduleFormModal`) |

## 1. Contexto e problema

O lint do front (`react-hooks/set-state-in-effect`) aponta 4 erros, e por causa deles **o workflow do front fica vermelho no CI** desde a Fase 0. Os 4 são o mesmo padrão: um `useEffect` que copia props para o estado quando o modal abre ou quando a lista de alimentadores carrega. Isso faz o componente renderizar duas vezes (uma com o estado velho, outra com o novo) e pode mostrar por um instante os dados do formulário anterior.

## 2. Comportamento atual (que precisa ser mantido)

- **`ScheduleFormModal`:** ao abrir, preenche horário, porção, dias e "ativo" com o agendamento em edição, ou com os padrões (08:00, 20 g, nenhum dia, ativo) num agendamento novo; limpa o erro anterior.
- **`DeviceEditModal`:** ao abrir, preenche nome, latitude e longitude com os dados atuais do alimentador e limpa o erro; o que foi digitado e cancelado não volta na próxima abertura.
- **`AlertDetailModal`:** ao fechar, desliga os indicadores de "marcando como lido" e "resolvendo".
- **`HistoryPage`:** se veio de um alimentador (`initialDeviceId`), mostra o histórico dele; senão, mostra o do primeiro alimentador assim que a lista carrega; a escolha do usuário no seletor é mantida.

## 3. Requisitos (EARS)

- **REQ-FORM-01:** Os três modais devem montar o conteúdo do formulário de novo a cada abertura (com `key`), com o estado inicial vindo das props, sem `useEffect` para copiar props, e mantendo o conteúdo visível durante a animação de fechar.
- **REQ-FORM-02:** A `HistoryPage` deve calcular o alimentador exibido no render: a escolha do usuário, senão o `initialDeviceId`, senão o primeiro da lista.
- **REQ-FORM-03:** O comportamento visível descrito na seção 2 deve continuar o mesmo.
- **REQ-FORM-04:** `npm run lint` deve terminar sem erros.

## 4. Critérios de aceitação

Os ACs de 01 a 06 e o 08 são de **caracterização**: escritos antes e precisam passar no código atual e depois da mudança.

- **AC-FORM-01** (REQ-FORM-03)
  - **Given** o `ScheduleFormModal` aberto para editar o agendamento das 12:30, 40 g, segundas
  - **Then** os campos mostram 12:30, 40, segunda marcada e "ativo"
- **AC-FORM-02** (REQ-FORM-03)
  - **Given** o modal fechado depois de editar aquele agendamento
  - **When** ele é aberto para um agendamento novo
  - **Then** os campos mostram 08:00, 20, nenhum dia e "ativo", sem a mensagem de erro anterior
- **AC-FORM-03** (REQ-FORM-03)
  - **Given** o `DeviceEditModal` aberto para o alimentador "Rex"
  - **When** o dono digita "Outro nome", cancela e abre de novo
  - **Then** o campo mostra "Rex"
- **AC-FORM-04** (REQ-FORM-03)
  - **Given** o `AlertDetailModal` com um "marcar como lido" em andamento
  - **When** o modal é fechado e aberto de novo para outro alerta
  - **Then** o botão de marcar como lido não aparece como carregando
- **AC-FORM-05** (REQ-FORM-03)
  - **Given** a `HistoryPage` aberta sem `initialDeviceId`, e a lista de alimentadores carrega com "Rex" e "Bob"
  - **Then** o histórico de "Rex" é carregado
- **AC-FORM-06** (REQ-FORM-03)
  - **Given** a `HistoryPage` aberta com `initialDeviceId` igual ao "Bob"
  - **Then** o histórico de "Bob" é carregado, mesmo com "Rex" sendo o primeiro da lista
- **AC-FORM-07** (REQ-FORM-04)
  - **When** `npm run lint` roda
  - **Then** termina sem erros
- **AC-FORM-08** (REQ-FORM-01)
  - **Given** o `ScheduleFormModal` aberto para o agendamento das 12:30
  - **When** ele é fechado
  - **Then** o campo de horário continua no DOM, com 12:30, enquanto o modal some (fade-out)

## 5. Contrato

Sem mudança de props nem de contrato com a API. Internamente:
- cada modal passa a ter um componente de conteúdo (`…Form` / `…Body`) **sempre montado**, com `key` igual a um contador de aberturas. O contador é atualizado **durante o render** quando `isOpen` passa de falso para verdadeiro (o padrão "guardar informação do render anterior" da documentação do React), e não num efeito;
- um hook pequeno, `useOpenCount(isOpen)`, concentra essa lógica para os três modais;
- a `HistoryPage` guarda só a escolha explícita do usuário (`useState<ID | null>(null)`) e deriva `const deviceId = chosen ?? initialDeviceId ?? devices[0]?.id ?? null`.

## 6. Casos de borda e erros

- **Animação de fechar do `Modal`:** o `Modal` tem um fade-out de 200 ms. Por isso o conteúdo continua montado depois de fechar (só a próxima abertura troca a `key`); se desmontasse ao fechar, o modal sumiria vazio durante a animação.
- **`initialDeviceId` muda com a página aberta:** passa a valer o novo, a menos que o usuário já tenha escolhido outro no seletor (hoje, o efeito ignorava a mudança depois da primeira escolha; o novo comportamento é mais previsível).

## 7. Requisitos não funcionais

- Uma renderização a menos ao abrir cada modal e ao carregar a lista do histórico.

## 8. Estratégia de testes

- **Front:** Vitest + Testing Library + MSW para AC-FORM-01 a 06 e 08 (`ScheduleFormModal.test.tsx`, `DeviceEditModal.test.tsx`, `AlertDetailModal.test.tsx`, `HistoryPage.test.tsx`). Como é uma refatoração, os testes são de caracterização: passam antes e depois.
- **AC-FORM-07:** `npm run lint`, que o CI do front já roda.

## 9. Fora de escopo

- Mudanças visuais e de texto nos modais.
- Biblioteca de formulários (React Hook Form etc.).

## 10. Perguntas em aberto

| # | Pergunta | Recomendação | Decisão |
|---|---|---|---|
| Q1 | Como resetar o formulário a cada abertura sem efeito? | **`key` com um contador de aberturas atualizado no render** (`useOpenCount`). Desmontar ao fechar seria mais simples, mas o modal sumiria vazio durante o fade-out de 200 ms. | aprovada a recomendação |
| Q2 | Se o `initialDeviceId` mudar com a página aberta, seguir o novo? | **Sim, a menos que o usuário tenha escolhido outro no seletor.** | aprovada a recomendação |

## 11. Rastreabilidade

| AC | Teste(s) |
|---|---|
| AC-FORM-01 | `Alimentador-Automatico-front/src/pages/device-detail/components/ScheduleFormModal.test.tsx` › "AC-FORM-01: abre com os dados do agendamento em edição" |
| AC-FORM-02 | `Alimentador-Automatico-front/src/pages/device-detail/components/ScheduleFormModal.test.tsx` › "AC-FORM-02: depois de editar, abrir para um novo mostra os padrões e sem erro" |
| AC-FORM-03 | `Alimentador-Automatico-front/src/pages/device-detail/components/DeviceEditModal.test.tsx` › "AC-FORM-03: reabre com o nome atual depois de cancelar uma edição" |
| AC-FORM-04 | `Alimentador-Automatico-front/src/pages/alerts/components/AlertDetailModal.test.tsx` › "AC-FORM-04: reabrir para outro alerta não mostra "marcando como lido"" |
| AC-FORM-05 | `Alimentador-Automatico-front/src/pages/history/HistoryPage.test.tsx` › "AC-FORM-05: sem alimentador inicial, mostra o primeiro da lista" |
| AC-FORM-06 | `Alimentador-Automatico-front/src/pages/history/HistoryPage.test.tsx` › "AC-FORM-06: com alimentador inicial, mostra ele mesmo não sendo o primeiro" |
| AC-FORM-07 | `npm run lint` (o CI do front roda): termina sem erros |
| AC-FORM-08 | `Alimentador-Automatico-front/src/pages/device-detail/components/ScheduleFormModal.test.tsx` › "AC-FORM-08: ao fechar, o conteúdo continua na tela durante a animação" |

Os 7 testes de caracterização (01 a 06 e 08) foram escritos antes da refatoração e passaram no código antigo; continuaram passando depois. O lint passou de 4 erros para nenhum.
