<?php

namespace Tests\Feature\Api\V1;

use App\Models\Alert;
use App\Models\Device;
use App\Models\FeedingEvent;
use App\Models\TelemetryReading;
use App\Models\User;
use Illuminate\Foundation\Testing\RefreshDatabase;
use Illuminate\Support\Carbon;
use Laravel\Sanctum\Sanctum;
use PHPUnit\Framework\Attributes\Group;
use Tests\TestCase;

/**
 * Spec 005: cada dono vê só os dados a partir do seu pareamento (AC-PAIR-09).
 */
class DeviceOwnershipDataTest extends TestCase
{
    use RefreshDatabase;

    private Device $device;

    private function at(string $time): void
    {
        Carbon::setTestNow("2026-12-01 {$time}");
    }

    private function recordActivity(string $label): void
    {
        FeedingEvent::factory()->for($this->device)->create(['portion_grams' => 10 + strlen($label)]);
        $this->device->telemetryReadings()->create(['temperature' => 20 + strlen($label), 'read_at' => now()]);
        $this->device->alerts()->create(['type' => 'high_temperature', 'message' => $label, 'severity' => 'warning']);
    }

    #[Group('AC-PAIR-09')]
    public function test_new_owner_only_sees_data_from_their_pairing_onwards(): void
    {
        $ownerA = User::factory()->create();
        $ownerB = User::factory()->create();

        $this->at('08:00:00');
        $this->device = Device::factory()->pairedTo($ownerA)->create();
        $this->at('09:00:00');
        $this->recordActivity('A');

        $this->at('10:00:00');
        Sanctum::actingAs($ownerA);
        $this->deleteJson("/api/v1/devices/{$this->device->id}")->assertOk();

        $this->at('11:00:00');
        Sanctum::actingAs($ownerB);
        $this->postJson('/api/v1/devices/pair', ['serial_code' => $this->device->serial_code])->assertOk();
        $this->at('12:00:00');
        $this->recordActivity('BB');

        $id = $this->device->id;
        $this->assertSame([12], array_column($this->getJson("/api/v1/devices/{$id}/events")->json('data'), 'portion_grams'));
        $this->assertSame(['22.00'], array_column($this->getJson("/api/v1/devices/{$id}/telemetry")->json('data'), 'temperature'));
        $this->assertSame('22.00', $this->getJson("/api/v1/devices/{$id}/telemetry/latest")->json('reading.temperature'));
        $this->assertSame(['BB'], array_column($this->getJson('/api/v1/alerts')->json('data'), 'message'));

        // Os dados do dono anterior continuam no banco (escondidos, não apagados).
        $this->assertSame(2, FeedingEvent::count());
        $this->assertSame(2, TelemetryReading::count());
        $this->assertSame(2, Alert::count());
    }
}
