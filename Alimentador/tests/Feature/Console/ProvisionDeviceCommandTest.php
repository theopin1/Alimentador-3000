<?php

namespace Tests\Feature\Console;

use App\Models\Device;
use Database\Seeders\DeviceSeeder;
use Illuminate\Foundation\Testing\RefreshDatabase;
use Illuminate\Support\Facades\Artisan;
use PHPUnit\Framework\Attributes\Group;
use Tests\TestCase;

/**
 * Spec 005: cadastro de alimentadores novos (AC-PAIR-10 a 12).
 */
class ProvisionDeviceCommandTest extends TestCase
{
    use RefreshDatabase;

    /** Serial: 16 caracteres sem 0, O, 1 e I, que se confundem na etiqueta. */
    private const SERIAL = '/\b([A-HJ-NP-Z2-9]{16})\b/';

    private const TOKEN = '/\b([A-Za-z0-9]{64})\b/';

    /** @return array{0: string, 1: string} serial e token impressos pelo comando */
    private function provision(): array
    {
        $this->assertSame(0, Artisan::call('device:provision'));
        $output = Artisan::output();

        $this->assertMatchesRegularExpression(self::SERIAL, $output);
        $this->assertMatchesRegularExpression(self::TOKEN, $output);
        preg_match(self::SERIAL, $output, $serial);
        preg_match(self::TOKEN, $output, $token);

        return [$serial[1], $token[1]];
    }

    #[Group('AC-PAIR-10')]
    public function test_provisions_a_free_device_with_working_token(): void
    {
        [$serial, $token] = $this->provision();

        $device = Device::sole();
        $this->assertSame($serial, $device->serial_code);
        $this->assertNull($device->user_id);
        $this->getJson('/api/v1/ingest/commands', ['X-Device-Token' => $token])->assertOk();
    }

    #[Group('AC-PAIR-11')]
    public function test_each_device_gets_its_own_serial_and_token(): void
    {
        [$serialA, $tokenA] = $this->provision();
        [$serialB, $tokenB] = $this->provision();

        $this->assertNotSame($serialA, $serialB);
        $this->assertNotSame($tokenA, $tokenB);
        $this->assertSame(2, Device::count());
    }

    #[Group('AC-PAIR-12')]
    public function test_seeder_refuses_to_run_in_production(): void
    {
        $this->app['env'] = 'production';

        // Em produção o db:seed pede confirmação; o caso perigoso é alguém forçar.
        $this->artisan('db:seed', ['--class' => DeviceSeeder::class, '--force' => true])->assertSuccessful();

        $this->assertSame(0, Device::count());
    }

    #[Group('AC-PAIR-12')]
    public function test_seeder_uses_random_tokens_locally(): void
    {
        $this->seed(DeviceSeeder::class);

        $this->assertGreaterThan(0, Device::count());
        foreach (['plain-text-token-for-esp32-12345', 'plain-text-token-for-esp32-98765'] as $predictable) {
            $this->assertNull(Device::findByToken($predictable));
        }
    }
}
