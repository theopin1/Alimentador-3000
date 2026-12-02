<?php

namespace Tests\Feature\Api\V1;

use App\Models\Device;
use App\Models\FeedingSchedule;
use App\Models\User;
use Illuminate\Foundation\Testing\RefreshDatabase;
use Laravel\Sanctum\Sanctum;
use PHPUnit\Framework\Attributes\Group;
use Tests\TestCase;

/**
 * Spec 007, AC-FWS-17: payload de agendamentos que o firmware recebe.
 */
class DeviceScheduleIngestTest extends TestCase
{
    use RefreshDatabase;

    private const TOKEN = 'token-de-teste-do-dispositivo';

    private function deviceWithSchedules(): Device
    {
        $device = Device::factory()->withToken(self::TOKEN)->create();
        FeedingSchedule::factory()->for($device)->create(['scheduled_time' => '08:00']);
        FeedingSchedule::factory()->for($device)->inactive()->create(['scheduled_time' => '12:00']);
        FeedingSchedule::factory()->for($device)->create(['scheduled_time' => '18:00']);

        return $device;
    }

    #[Group('AC-FWS-17')]
    public function test_device_receives_only_active_schedules_with_minimal_fields(): void
    {
        $this->deviceWithSchedules();

        $response = $this->getJson('/api/v1/ingest/schedules', ['X-Device-Token' => self::TOKEN]);

        $response->assertOk()
            ->assertJsonCount(2, 'schedules')
            ->assertJsonStructure(['schedules' => [['id', 'scheduled_time', 'portion_grams', 'days_of_week', 'is_active']]]);

        foreach ($response->json('schedules') as $schedule) {
            $this->assertEqualsCanonicalizing(
                ['id', 'scheduled_time', 'portion_grams', 'days_of_week', 'is_active'],
                array_keys($schedule),
            );
            $this->assertTrue($schedule['is_active']);
        }
    }

    #[Group('AC-FWS-17')]
    public function test_user_route_still_lists_all_schedules(): void
    {
        $user = User::factory()->create();
        $device = $this->deviceWithSchedules();
        $device->update(['user_id' => $user->id, 'paired_at' => now()]);
        Sanctum::actingAs($user);

        $this->getJson("/api/v1/devices/{$device->id}/schedules")
            ->assertOk()
            ->assertJsonCount(3, 'schedules')
            ->assertJsonStructure(['schedules' => [['id', 'device_id', 'scheduled_time', 'is_active', 'created_at']]]);
    }

    public function test_ingest_requires_device_token(): void
    {
        $this->getJson('/api/v1/ingest/schedules')->assertUnauthorized();
        $this->getJson('/api/v1/ingest/schedules', ['X-Device-Token' => 'errado'])->assertUnauthorized();
    }
}
