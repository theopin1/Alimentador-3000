<?php

namespace Tests\Feature\Api\V1;

use App\Models\Device;
use App\Models\TelemetryReading;
use Illuminate\Foundation\Testing\RefreshDatabase;
use Illuminate\Testing\TestResponse;
use PHPUnit\Framework\Attributes\Group;
use Tests\TestCase;

/**
 * Spec 001: autenticação do dispositivo nas rotas de ingest (AC-DEV-01 a 04b).
 */
class DeviceAuthTest extends TestCase
{
    use RefreshDatabase;

    private const TOKEN_A = 'token-do-dispositivo-a';

    private const TOKEN_B = 'token-do-dispositivo-b';

    private Device $deviceA;

    protected function setUp(): void
    {
        parent::setUp();
        $this->deviceA = Device::factory()->withToken(self::TOKEN_A)->create();
        Device::factory()->withToken(self::TOKEN_B)->create();
    }

    private function commands(?string $token): TestResponse
    {
        return $this->getJson('/api/v1/ingest/commands', $token === null ? [] : ['X-Device-Token' => $token]);
    }

    #[Group('AC-DEV-01')]
    public function test_token_with_surrounding_spaces_is_accepted(): void
    {
        $this->commands('  '.self::TOKEN_A.' ')->assertOk();
    }

    #[Group('AC-DEV-02')]
    public function test_missing_or_unknown_token_is_unauthorized(): void
    {
        $this->commands(null)->assertUnauthorized()->assertJsonPath('message', 'Token do dispositivo não fornecido.');
        $this->commands('nao-existe')->assertUnauthorized()->assertJsonPath('message', 'Dispositivo não autenticado.');
    }

    #[Group('AC-DEV-03')]
    public function test_request_body_cannot_choose_the_device(): void
    {
        $other = Device::factory()->create();

        $this->postJson('/api/v1/ingest/telemetry', [
            'temperature' => 24,
            'authenticated_device' => $other->id,
        ], ['X-Device-Token' => self::TOKEN_A])->assertCreated();

        $this->assertSame($this->deviceA->id, TelemetryReading::sole()->device_id);
    }

    #[Group('AC-DEV-04')]
    public function test_rate_limit_is_per_device_not_per_ip(): void
    {
        config(['alimentador.device_rate_limit_per_minute' => 5]);

        for ($i = 0; $i < 5; $i++) {
            $this->commands(self::TOKEN_A)->assertOk();
        }
        for ($i = 0; $i < 4; $i++) {
            $this->commands(self::TOKEN_B)->assertOk();
        }

        // Mesmo IP: A esgotou o limite dele, B ainda tem uma requisição.
        $this->commands(self::TOKEN_A)->assertTooManyRequests();
        $this->commands(self::TOKEN_B)->assertOk();
    }

    #[Group('AC-DEV-04')]
    public function test_ingest_is_not_subject_to_the_global_per_ip_limit(): void
    {
        config(['alimentador.device_rate_limit_per_minute' => 500]);

        // O limite global da API é 120/min por IP; as rotas de ingest não podem herdá-lo.
        for ($i = 0; $i < 125; $i++) {
            $this->commands(self::TOKEN_A)->assertOk();
        }
    }

    #[Group('AC-DEV-04b')]
    public function test_repeated_invalid_tokens_from_same_ip_are_throttled(): void
    {
        config(['alimentador.device_auth_failures_per_minute' => 3]);

        $this->commands('errado-1')->assertUnauthorized();
        $this->commands('errado-2')->assertUnauthorized();
        $this->commands('errado-3')->assertUnauthorized();
        $this->commands('errado-4')->assertTooManyRequests();
    }
}
