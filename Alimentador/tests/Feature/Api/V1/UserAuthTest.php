<?php

namespace Tests\Feature\Api\V1;

use App\Models\User;
use Illuminate\Foundation\Testing\RefreshDatabase;
use Illuminate\Support\Carbon;
use Illuminate\Testing\TestResponse;
use PHPUnit\Framework\Attributes\Group;
use Tests\TestCase;

/**
 * Spec 006: cadastro, login e tokens do usuário (AC-AUTH-01 a 04, 08 e 09).
 */
class UserAuthTest extends TestCase
{
    use RefreshDatabase;

    private function register(string $email, string $password = 'segredo123', ?string $confirmation = null): TestResponse
    {
        return $this->postJson('/api/v1/auth/register', [
            'name' => 'Ana',
            'email' => $email,
            'password' => $password,
            'password_confirmation' => $confirmation ?? $password,
        ]);
    }

    private function login(string $email, string $password = 'segredo123'): TestResponse
    {
        return $this->postJson('/api/v1/auth/login', ['email' => $email, 'password' => $password]);
    }

    /** O guard do Sanctum guarda o usuário entre requisições do mesmo teste; cada chamada precisa autenticar de novo. */
    private function me(string $token): TestResponse
    {
        $this->app['auth']->forgetGuards();

        return $this->getJson('/api/v1/auth/user', ['Authorization' => "Bearer {$token}"]);
    }

    #[Group('AC-AUTH-01')]
    public function test_registered_user_can_log_in(): void
    {
        $this->register('ana@email.com')->assertCreated();

        $token = $this->login('ana@email.com')->assertOk()->json('token');

        $this->me($token)->assertOk()->assertJsonPath('user.email', 'ana@email.com');
    }

    #[Group('AC-AUTH-02')]
    public function test_wrong_email_or_password_get_the_same_message(): void
    {
        $this->register('ana@email.com');
        $message = 'As credenciais informadas estão incorretas.';

        $this->login('ninguem@email.com')->assertUnprocessable()->assertJsonPath('errors.email.0', $message);
        $this->login('ana@email.com', 'errada123')->assertUnprocessable()->assertJsonPath('errors.email.0', $message);
    }

    #[Group('AC-AUTH-03')]
    public function test_email_is_normalized(): void
    {
        $this->register(' Ana@Email.COM ')->assertCreated()->assertJsonPath('user.email', 'ana@email.com');

        $this->register('ana@email.com')->assertUnprocessable();
        $this->login('ANA@email.com')->assertOk();
        $this->assertSame(1, User::count());
    }

    #[Group('AC-AUTH-04')]
    public function test_weak_or_unconfirmed_password_is_rejected(): void
    {
        $this->register('ana@email.com', '1234567')->assertUnprocessable();
        $this->register('ana@email.com', 'segredo123', 'outra-coisa')->assertUnprocessable();

        $this->assertSame(0, User::count());
    }

    #[Group('AC-AUTH-08')]
    public function test_tokens_expire_after_30_days(): void
    {
        Carbon::setTestNow('2026-12-01 10:00:00');
        $this->register('ana@email.com');
        $token = $this->login('ana@email.com')->json('token');

        Carbon::setTestNow('2026-12-30 10:00:00');
        $this->me($token)->assertOk();

        Carbon::setTestNow('2027-01-01 10:00:00');
        $this->me($token)->assertUnauthorized();
    }

    #[Group('AC-AUTH-09')]
    public function test_logout_only_revokes_the_current_token(): void
    {
        $this->register('ana@email.com');
        $phone = $this->login('ana@email.com')->json('token');
        $laptop = $this->login('ana@email.com')->json('token');

        $this->app['auth']->forgetGuards();
        $this->postJson('/api/v1/auth/logout', [], ['Authorization' => "Bearer {$phone}"])->assertOk();

        $this->me($phone)->assertUnauthorized();
        $this->me($laptop)->assertOk();
    }
}
