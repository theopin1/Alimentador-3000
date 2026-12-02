<?php

namespace Tests\Feature\Api\V1;

use App\Enums\FeedingEventStatus;
use App\Models\Device;
use App\Models\FeedingEvent;
use App\Models\FeedingSchedule;
use App\Models\User;
use Illuminate\Foundation\Testing\RefreshDatabase;
use Illuminate\Support\Carbon;
use Illuminate\Testing\TestResponse;
use Laravel\Sanctum\Sanctum;
use PHPUnit\Framework\Attributes\Group;
use Tests\TestCase;

/**
 * Spec 005: parear e desparear o alimentador (AC-PAIR-01 a 08).
 */
class DevicePairingTest extends TestCase
{
    use RefreshDatabase;

    private const SERIAL = 'ABCDEFGH23456789';

    private const TOKEN = 'token-do-dispositivo';

    private User $user;

    protected function setUp(): void
    {
        parent::setUp();
        $this->user = User::factory()->create();
        Sanctum::actingAs($this->user);
    }

    private function pair(string $serial = self::SERIAL, ?string $name = null): TestResponse
    {
        return $this->postJson('/api/v1/devices/pair', array_filter(['serial_code' => $serial, 'name' => $name]));
    }

    #[Group('AC-PAIR-01')]
    public function test_pairs_a_free_device(): void
    {
        $device = Device::factory()->create(['serial_code' => self::SERIAL]);

        $this->pair(name: 'Rex')->assertOk()->assertJsonPath('device.name', 'Rex');

        $device->refresh();
        $this->assertSame($this->user->id, $device->user_id);
        $this->assertNotNull($device->paired_at);
    }

    #[Group('AC-PAIR-02')]
    public function test_cannot_pair_a_device_owned_by_someone_else(): void
    {
        $other = User::factory()->create();
        $device = Device::factory()->pairedTo($other)->create(['serial_code' => self::SERIAL]);

        $this->pair()->assertConflict();

        $this->assertSame($other->id, $device->fresh()->user_id);
    }

    #[Group('AC-PAIR-03')]
    public function test_re_pairing_own_device_is_idempotent(): void
    {
        Carbon::setTestNow('2026-12-01 10:00:00');
        $device = Device::factory()->pairedTo($this->user)->create(['serial_code' => self::SERIAL, 'name' => 'Rex']);
        Carbon::setTestNow('2026-12-01 12:00:00');

        $this->pair(name: 'Rex 2')->assertOk()->assertJsonPath('device.name', 'Rex 2');

        $this->assertSame('2026-12-01 10:00:00', $device->fresh()->paired_at->format('Y-m-d H:i:s'));
    }

    #[Group('AC-PAIR-04')]
    public function test_unknown_or_malformed_serial_is_rejected(): void
    {
        $this->pair('NAOEXISTE2345678')->assertUnprocessable();
        $this->pair('CURTO')->assertUnprocessable();
    }

    #[Group('AC-PAIR-05')]
    public function test_pairing_attempts_are_rate_limited_per_user(): void
    {
        for ($i = 0; $i < 10; $i++) {
            $this->pair('NAOEXISTE234567'.($i % 10))->assertUnprocessable();
        }

        $this->pair()->assertTooManyRequests();
    }

    #[Group('AC-PAIR-06')]
    public function test_unpairing_cleans_up_the_previous_owner_state(): void
    {
        $device = Device::factory()->pairedTo($this->user)->create();
        FeedingSchedule::factory()->for($device)->count(2)->create();
        $command = FeedingEvent::factory()->for($device)->pendingManual()->create();
        $alert = $device->alerts()->create(['type' => 'low_reservoir', 'message' => 'Ração baixa', 'severity' => 'critical']);

        $this->deleteJson("/api/v1/devices/{$device->id}")->assertOk();

        $this->assertSame(0, $device->feedingSchedules()->count());
        $this->assertSame(FeedingEventStatus::Timeout, $command->fresh()->status);
        $this->assertNotNull($alert->fresh()->resolved_at);
        $this->assertNull($device->fresh()->user_id);
    }

    #[Group('AC-PAIR-07')]
    public function test_unpaired_device_gets_nothing_to_do(): void
    {
        $device = Device::factory()->pairedTo($this->user)->withToken(self::TOKEN)->create();
        FeedingSchedule::factory()->for($device)->create();
        FeedingEvent::factory()->for($device)->pendingManual()->create();

        $this->deleteJson("/api/v1/devices/{$device->id}")->assertOk();

        $headers = ['X-Device-Token' => self::TOKEN];
        $this->getJson('/api/v1/ingest/schedules', $headers)->assertOk()->assertExactJson(['schedules' => []]);
        $this->getJson('/api/v1/ingest/commands', $headers)->assertOk()->assertExactJson(['commands' => []]);
    }

    #[Group('AC-PAIR-08')]
    public function test_only_the_owner_can_see_edit_or_unpair(): void
    {
        $device = Device::factory()->pairedTo(User::factory()->create())->create();

        $this->getJson("/api/v1/devices/{$device->id}")->assertForbidden();
        $this->putJson("/api/v1/devices/{$device->id}", ['name' => 'Meu'])->assertForbidden();
        $this->deleteJson("/api/v1/devices/{$device->id}")->assertForbidden();

        $this->assertNotNull($device->fresh()->user_id);
    }
}
