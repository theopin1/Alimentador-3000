# 006: Autenticação do usuário

| Campo | Valor |
|---|---|
| Status | **implemented** na branch `refactor`, sem commit (aguardando autorização e merge na `main`) |
| Área (prefixo dos IDs) | AUTH |
| Subprojeto | API e Front |
| Código envolvido | `Alimentador/app/Http/Controllers/Api/V1/AuthController.php`, `Services/AuthService.php`, `Models/User.php`, `Providers/AppServiceProvider.php`, `routes/api.php`; front `services/api.ts`, `contexts/AuthContext.tsx` |
| Specs relacionadas | 001 (autenticação do dispositivo) |

## 1. Contexto e problema

O dono cria uma conta, entra com e-mail e senha e recebe um token do Sanctum, que o app guarda e manda em toda requisição. O fluxo funciona, mas **não tem nenhuma defesa contra quem tenta adivinhar senhas**, os tokens **nunca expiram**, e o mesmo e-mail com letras maiúsculas diferentes vira contas diferentes.

## 2. Comportamento atual

**Cadastro (`POST /api/v1/auth/register`)**
- Exige `name`, `email` (único) e `password` com pelo menos 8 caracteres e confirmação. Responde 201 com o usuário e um token.
- A senha passa por `Hash::make` e pelo cast `hashed`; o cast não refaz o hash de um valor já cifrado, então o login funciona (ver AC-AUTH-01).
- **[BUG?]** O e-mail não é normalizado: `Ana@Email.com` e `ana@email.com` viram **duas contas**, e quem se cadastrou com maiúsculas não entra digitando em minúsculas.

**Login (`POST /api/v1/auth/login`)**
- Com credenciais erradas, 422 com *"As credenciais informadas estão incorretas."*, a mesma mensagem para e-mail inexistente e senha errada.
- **[BUG?]** O único limite é o global de 120 req/min por IP: dá para tentar **120 senhas por minuto** na mesma conta.
- **[BUG?]** Cada login cria um token novo, e **nenhum expira** (não existe `config/sanctum.php`, então `expiration` é nulo). Um token roubado vale para sempre.
- Registra o e-mail digitado no log a cada falha.

**Logout (`POST /api/v1/auth/logout`)**
- Apaga só o token usado na requisição.

**Front**
- Guarda o token no `localStorage`. Quando a API responde 401, o interceptor do axios **apaga o token**, mas **[BUG?]** o `AuthContext` não fica sabendo: o app continua mostrando as telas internas, e todas as chamadas seguintes falham até o usuário recarregar a página.

## 3. Requisitos (EARS)

- **REQ-AUTH-01:** A API deve gravar e comparar o e-mail sem espaços em volta e em minúsculas, no cadastro e no login.
- **REQ-AUTH-02:** Se o mesmo e-mail errar a senha 5 vezes em 1 minuto vindo do mesmo IP, a API deve responder 429 às próximas tentativas até o minuto passar.
- **REQ-AUTH-03:** Quando o login der certo, a API deve zerar o contador de tentativas daquele e-mail e IP.
- **REQ-AUTH-04:** A API deve emitir tokens que expiram depois de um prazo configurável (padrão 30 dias).
- **REQ-AUTH-05:** Quando a API responder 401 a uma requisição autenticada, o app deve encerrar a sessão e voltar para a tela de login.

## 4. Critérios de aceitação

**Cadastro e login**
- **AC-AUTH-01** (caracterização)
  - **Given** uma conta criada com a senha `segredo123`
  - **When** o dono faz login com ela
  - **Then** recebe 200 com um token que acessa `GET /auth/user`
- **AC-AUTH-02** (caracterização)
  - **Given** um e-mail inexistente ou uma senha errada
  - **When** alguém tenta o login
  - **Then** recebe 422 com *"As credenciais informadas estão incorretas."* nos dois casos
- **AC-AUTH-03** (REQ-AUTH-01)
  - **Given** uma conta cadastrada como `" Ana@Email.COM "`
  - **When** alguém tenta cadastrar `ana@email.com`
  - **Then** recebe 422 (e-mail já usado); **and** o login com `ANA@email.com` funciona
- **AC-AUTH-04** (caracterização)
  - **Given** uma senha com 7 caracteres, ou sem confirmação igual
  - **When** alguém se cadastra
  - **Then** recebe 422

**Tentativas**
- **AC-AUTH-05** (REQ-AUTH-02)
  - **Given** uma conta
  - **When** alguém erra a senha 5 vezes seguidas
  - **Then** a 6ª tentativa, **mesmo com a senha certa**, recebe 429 com *"Muitas tentativas de login. Tente de novo em 1 minuto."*
- **AC-AUTH-06** (REQ-AUTH-02)
  - **Given** 5 erros no e-mail A
  - **When** alguém tenta o e-mail B do mesmo IP
  - **Then** a tentativa em B é avaliada normalmente
- **AC-AUTH-07** (REQ-AUTH-03)
  - **Given** 4 erros seguidos de um login certo
  - **When** o dono erra mais 4 vezes
  - **Then** ainda não recebe 429

**Tokens**
- **AC-AUTH-08** (REQ-AUTH-04)
  - **Given** um token emitido no login
  - **When** passam 29 dias
  - **Then** ele ainda funciona; **and When** passam 31 dias, **Then** recebe 401
- **AC-AUTH-09** (caracterização)
  - **Given** dois logins do mesmo usuário (dois aparelhos)
  - **When** ele faz logout em um
  - **Then** só aquele token deixa de funcionar

**Front**
- **AC-AUTH-10** (REQ-AUTH-05)
  - **Given** o dono logado
  - **When** uma chamada da API responde 401
  - **Then** o token sai do armazenamento e o `AuthContext` passa a `isAuthenticated: false`

## 5. Contrato

- `POST /auth/register` e `POST /auth/login`: mesmos campos e respostas de hoje. O e-mail volta normalizado. O login ganha a resposta 429.
- Tokens: `expires_at` preenchido, com prazo em `config('alimentador.user_token_days')` (`ALIMENTADOR_USER_TOKEN_DAYS`, padrão 30).
- Limite de login: `config('alimentador.login_attempts_per_minute')`, padrão 5, contado por e-mail normalizado + IP.

## 6. Casos de borda e erros

- **E-mails já gravados com maiúsculas no banco:** o login passa a comparar em minúsculas, então quem tem conta assim continua entrando. Se existirem duas contas que só diferem em maiúsculas, o login encontra a mais antiga; a fusão de contas fica fora de escopo. Ver Q4.
- **Tokens antigos, sem `expires_at`:** continuam valendo até o logout. Ver Q3.
- **Ataque distribuído (muitos IPs na mesma conta):** o limite por e-mail + IP não impede totalmente; um limite só por e-mail permitiria que um atacante bloqueasse a conta de outra pessoa. Ver Q2.

## 7. Requisitos não funcionais

- **Segurança:** a mensagem de erro continua a mesma para e-mail inexistente e senha errada, para não revelar quais e-mails têm conta.
- **Privacidade:** o log de falha de login passa a registrar o IP e um hash do e-mail, e não o e-mail em texto (ver Q5).

## 8. Estratégia de testes

- **API:** testes de Feature para AC-AUTH-01 a 09 (`UserAuthTest.php`, `LoginThrottleTest.php`), rodados no SQLite e no PostgreSQL 16, com `Carbon::setTestNow` para a expiração. Os ACs de caracterização (01, 02, 04, 09) são escritos primeiro e devem passar no código atual.
- **Front:** Vitest + MSW para AC-AUTH-10 (`AuthContext.test.tsx`).

## 9. Fora de escopo

- Recuperação de senha por e-mail, verificação de e-mail e login social.
- Guardar o token em cookie `httpOnly` em vez do `localStorage` (exige mudar a arquitetura para sessão com Sanctum SPA).
- Apagar os tokens expirados do banco (`sanctum:prune-expired` precisa do agendador no cron, como o alerta offline da spec 001).
- Política de senha mais forte que 8 caracteres.

## 10. Perguntas em aberto

| # | Pergunta | Recomendação | Decisão |
|---|---|---|---|
| Q1 | Prazo do token? | **30 dias.** O app não tem renovação automática; menos que isso obriga o dono a entrar de novo com frequência. Configurável. | aprovada a recomendação |
| Q2 | Limite de login por e-mail + IP, ou só por e-mail? | **E-mail + IP, 5 por minuto** (o padrão do Laravel). Só por e-mail deixaria qualquer pessoa bloquear a conta de outra. | aprovada a recomendação |
| Q3 | Expirar também os tokens antigos, emitidos antes desta mudança? | **Não.** Expirá-los desconectaria todos os donos de uma vez; eles saem naturalmente no próximo logout. Se o vazamento de algum token for suspeito, dá para apagar a tabela de tokens. | aprovada a recomendação |
| Q4 | O que fazer com contas duplicadas por maiúsculas, se existirem? | **Nada automático nesta spec.** Antes do deploy, rodar uma consulta para ver se existem; se existirem, decidir caso a caso. | aprovada a recomendação |
| Q5 | Parar de gravar o e-mail digitado no log de falha de login? | **Sim**, gravar o IP e um hash do e-mail: ainda dá para investigar ataques, sem guardar dados pessoais no log. | aprovada a recomendação |

## 11. Rastreabilidade

| AC | Teste(s) |
|---|---|
| AC-AUTH-01 | `Alimentador/tests/Feature/Api/V1/UserAuthTest.php::test_registered_user_can_log_in` |
| AC-AUTH-02 | `Alimentador/tests/Feature/Api/V1/UserAuthTest.php::test_wrong_email_or_password_get_the_same_message` |
| AC-AUTH-03 | `Alimentador/tests/Feature/Api/V1/UserAuthTest.php::test_email_is_normalized` |
| AC-AUTH-04 | `Alimentador/tests/Feature/Api/V1/UserAuthTest.php::test_weak_or_unconfirmed_password_is_rejected` |
| AC-AUTH-05 | `Alimentador/tests/Feature/Api/V1/LoginThrottleTest.php::test_sixth_attempt_after_five_failures_is_throttled` |
| AC-AUTH-06 | `Alimentador/tests/Feature/Api/V1/LoginThrottleTest.php::test_throttle_is_per_email` |
| AC-AUTH-07 | `Alimentador/tests/Feature/Api/V1/LoginThrottleTest.php::test_successful_login_resets_the_counter` |
| AC-AUTH-08 | `Alimentador/tests/Feature/Api/V1/UserAuthTest.php::test_tokens_expire_after_30_days` |
| AC-AUTH-09 | `Alimentador/tests/Feature/Api/V1/UserAuthTest.php::test_logout_only_revokes_the_current_token` |
| AC-AUTH-10 | `Alimentador-Automatico-front/src/contexts/AuthContext.test.tsx` › "AC-AUTH-10: 401 numa chamada autenticada desloga o usuário" |

Os testes da API rodam no SQLite e no PostgreSQL 16. Os ACs de caracterização (01, 02, 04 e 09) passaram no código antigo; o AC-AUTH-01 confirmou que a senha não era cifrada duas vezes (o cast `hashed` não refaz o hash de um valor já cifrado). Os AC-AUTH-06 e 07 passavam no código antigo só porque não havia limite nenhum; continuam passando com o limite, o que mostra que ele é por e-mail e que zera no login certo.

**Antes do deploy (Q4):** rodar no banco de produção `SELECT LOWER(email), COUNT(*) FROM users GROUP BY LOWER(email) HAVING COUNT(*) > 1;` para ver se existem contas que só diferem em maiúsculas.
