<?php

namespace Tests\Feature\Console;

use App\Models\Device;
use Illuminate\Foundation\Testing\RefreshDatabase;
use Illuminate\Support\Facades\Artisan;
use PHPUnit\Framework\Attributes\Group;
use Tests\TestCase;

/**
 * Spec 001: php artisan device:rotate-token (AC-DEV-09 e 10).
 */
class RotateDeviceTokenCommandTest extends TestCase
{
    use RefreshDatabase;

    private function commandsWith(string $token): int
    {
        return $this->getJson('/api/v1/ingest/commands', ['X-Device-Token' => $token])->status();
    }

    #[Group('AC-DEV-09')]
    public function test_rotates_token_and_invalidates_the_old_one(): void
    {
        Device::factory()->withToken('token-antigo')->create(['serial_code' => 'FEEDER-ABC-12345']);
        $this->assertSame(200, $this->commandsWith('token-antigo'));

        $exit = Artisan::call('device:rotate-token', ['serial' => 'FEEDER-ABC-12345']);
        $output = Artisan::output();

        $this->assertSame(0, $exit);
        $this->assertMatchesRegularExpression('/\b[A-Za-z0-9]{64}\b/', $output);
        preg_match('/\b([A-Za-z0-9]{64})\b/', $output, $match);

        $this->assertSame(401, $this->commandsWith('token-antigo'));
        $this->assertSame(200, $this->commandsWith($match[1]));
    }

    #[Group('AC-DEV-10')]
    public function test_unknown_serial_fails_without_changes(): void
    {
        $device = Device::factory()->withToken('token-antigo')->create();

        $this->artisan('device:rotate-token', ['serial' => 'NAO-EXISTE-00000'])->assertExitCode(1);

        $this->assertSame($device->api_token, $device->fresh()->api_token);
    }
}
