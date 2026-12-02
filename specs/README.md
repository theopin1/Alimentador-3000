# Specs do Alimentador 3000

Este projeto segue **Spec-Driven Development (SDD)** e **Test-Driven Development (TDD)**: nenhuma mudança de comportamento entra sem uma spec aprovada, e nenhum código de produção é escrito sem um teste falhando antes.

## Estrutura

```
specs/
  README.md        # este arquivo
  _template.md     # modelo de toda spec
  api/
    openapi.yaml   # contrato da API v1 (fonte da verdade para back e front)
  features/
    NNN-nome.md    # uma spec por funcionalidade
```

## Ciclo de vida

| Status | Significado |
|---|---|
| `draft` | Em escrita ou em revisão. Ainda não pode ter código. |
| `approved` | Aprovada pelo responsável. Os testes podem ser escritos. |
| `implemented` | Todos os ACs têm teste passando e o código está na branch principal. |
| `superseded` | Substituída por outra spec (indicar qual). |

O status fica no cabeçalho da spec. Mudar uma spec `approved` ou `implemented` exige voltar para `draft` e aprovar de novo.

## Como escrever

1. Copie `_template.md` para `features/NNN-nome-curto.md`, com o próximo número livre.
2. Descreva primeiro o **comportamento atual** (engenharia reversa do código), depois o **desejado**.
3. Escreva requisitos em formato **EARS**, cada um com ID `REQ-<ÁREA>-NN`:
   - Sempre: *"O sistema deve …"*
   - Evento: *"Quando <gatilho>, o sistema deve …"*
   - Estado: *"Enquanto <estado>, o sistema deve …"*
   - Indesejado: *"Se <condição>, então o sistema deve …"*
   - Opcional: *"Onde <recurso existir>, o sistema deve …"*
4. Escreva critérios de aceitação em **Given/When/Then**, cada um com ID `AC-<ÁREA>-NN`. Todo AC vira pelo menos um teste, que cita o ID (`// AC-FWS-03`, `#[Group('AC-ALERT-01')]`, `it('AC-FEED-02 …')`).
5. Tudo que exigir decisão de produto vai para **Perguntas em aberto**, com uma recomendação. Não decida sozinho.

## Como implementar

1. Spec `approved`.
2. Testes de caracterização do comportamento atual (verdes).
3. Para cada AC: **Red** (teste falha pelo motivo certo) → **Green** (mínimo para passar) → **Refactor** (com tudo verde).
4. Atualize `openapi.yaml` e os tipos do front se o contrato mudou.
5. Rode todas as suítes, lint e análise estática.
6. Marque a spec como `implemented` e preencha a tabela de rastreabilidade.
