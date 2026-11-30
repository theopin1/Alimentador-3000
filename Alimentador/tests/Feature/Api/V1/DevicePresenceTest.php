<?php

namespace Tests\Feature\Api\V1;

use App\Models\Device;
use App\Models\User;
use Illuminate\Foundation\Testing\RefreshDatabase;
use Illuminate\Support\Carbon;
use Laravel\Sanctum\Sanctum;
use PHPUnit\Framework\Attributes\Group;
use Tests\TestCase;

/**
 * Spec 001: presença do dispositivo (AC-DEV-05 a 07).
 */
class DevicePresenceTest extends TestCase
{
    use RefreshDatabase;

    private const TOKEN = 'token-do-dispositivo';

    private function at(string $time): void
    {
        Carbon::setTestNow("2026-12-01 {$time}");
    }

    private function poll(): void
    {
        $this->getJson('/api/v1/ingest/commands', ['X-Device-Token' => self::TOKEN])->assertOk();
    }

    #[Group('AC-DEV-05')]
    public function test_last_seen_is_recorded_at_most_every_30_seconds(): void
    {
        $device = Device::factory()->withToken(self::TOKEN)->create();

        $this->at('10:00:00');
        $this->poll();
        $this->assertSame('10:00:00', $device->fresh()->last_seen_at->format('H:i:s'));

        $this->at('10:00:10');
        $this->poll();
        $this->assertSame('10:00:00', $device->fresh()->last_seen_at->format('H:i:s'));

        $this->at('10:00:40');
        $this->poll();
        $this->assertSame('10:00:40', $device->fresh()->last_seen_at->format('H:i:s'));
    }

    #[Group('AC-DEV-06')]
    public function test_owner_sees_online_status_of_each_device(): void
    {
        $this->at('10:00:00');
        $owner = User::factory()->create();
        $recent = Device::factory()->pairedTo($owner)->create(['last_seen_at' => now()->subMinutes(2)]);
        $stale = Device::factory()->pairedTo($owner)->create(['last_seen_at' => now()->subMinutes(4)]);
        $never = Device::factory()->pairedTo($owner)->create();
        Sanctum::actingAs($owner);

        $devices = collect($this->getJson('/api/v1/devices')->assertOk()->json('devices'))->keyBy('id');

        $this->assertTrue($devices[$recent->id]['is_online']);
        $this->assertFalse($devices[$stale->id]['is_online']);
        $this->assertFalse($devices[$never->id]['is_online']);
        $this->assertNotNull($devices[$recent->id]['last_seen_at']);
        $this->assertArrayHasKey('last_seen_at', $devices[$never->id]);
    }

    #[Group('AC-DEV-07')]
    public function test_device_goes_offline_after_three_minutes_of_silence(): void
    {
        $owner = User::factory()->create();
        $device = Device::factory()->pairedTo($owner)->withToken(self::TOKEN)->create();
        Sanctum::actingAs($owner);

        $this->at('10:00:00');
        $this->postJson('/api/v1/ingest/telemetry', ['temperature' => 24], ['X-Device-Token' => self::TOKEN])->assertCreated();
        $this->getJson("/api/v1/devices/{$device->id}")->assertJsonPath('device.is_online', true);

        $this->at('10:04:00');
        $this->getJson("/api/v1/devices/{$device->id}")->assertJsonPath('device.is_online', false);

        // A telemetria não usa mais a coluna status para presença.
        $this->assertSame('offline', $device->fresh()->status);
    }
}
