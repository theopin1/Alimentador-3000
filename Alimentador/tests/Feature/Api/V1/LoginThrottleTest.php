<?php

namespace Tests\Feature\Api\V1;

use App\Models\User;
use Illuminate\Foundation\Testing\RefreshDatabase;
use Illuminate\Testing\TestResponse;
use PHPUnit\Framework\Attributes\Group;
use Tests\TestCase;

/**
 * Spec 006: limite de tentativas de login (AC-AUTH-05 a 07).
 */
class LoginThrottleTest extends TestCase
{
    use RefreshDatabase;

    protected function setUp(): void
    {
        parent::setUp();
        User::factory()->create(['email' => 'a@email.com', 'password' => 'segredo123']);
        User::factory()->create(['email' => 'b@email.com', 'password' => 'segredo123']);
    }

    private function login(string $email, string $password): TestResponse
    {
        return $this->postJson('/api/v1/auth/login', ['email' => $email, 'password' => $password]);
    }

    private function failTimes(string $email, int $times): void
    {
        for ($i = 0; $i < $times; $i++) {
            $this->login($email, 'errada123')->assertUnprocessable();
        }
    }

    #[Group('AC-AUTH-05')]
    public function test_sixth_attempt_after_five_failures_is_throttled(): void
    {
        $this->failTimes('a@email.com', 5);

        $this->login('a@email.com', 'segredo123')
            ->assertTooManyRequests()
            ->assertJsonPath('message', 'Muitas tentativas de login. Tente de novo em 1 minuto.');
    }

    #[Group('AC-AUTH-06')]
    public function test_throttle_is_per_email(): void
    {
        $this->failTimes('a@email.com', 5);

        $this->login('b@email.com', 'segredo123')->assertOk();
    }

    #[Group('AC-AUTH-07')]
    public function test_successful_login_resets_the_counter(): void
    {
        $this->failTimes('a@email.com', 4);
        $this->login('a@email.com', 'segredo123')->assertOk();

        $this->failTimes('a@email.com', 4);
        $this->login('a@email.com', 'errada123')->assertUnprocessable();
    }
}
