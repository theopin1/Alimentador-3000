<?php

namespace Tests\Feature\Api\V1;

use App\Models\Device;
use App\Models\FeedingEvent;
use App\Models\FeedingSchedule;
use App\Models\User;
use Illuminate\Foundation\Testing\RefreshDatabase;
use Illuminate\Support\Carbon;
use Laravel\Sanctum\Sanctum;
use PHPUnit\Framework\Attributes\Group;
use Tests\TestCase;

/**
 * Spec 009: histórico de alimentações visto pelo app (AC-HIST-06 a 08).
 */
class FeedingHistoryTest extends TestCase
{
    use RefreshDatabase;

    private Device $device;

    protected function setUp(): void
    {
        parent::setUp();
        $owner = User::factory()->create();
        $this->device = Device::factory()->pairedTo($owner)->create();
        Sanctum::actingAs($owner);
    }

    private function event(array $attributes): FeedingEvent
    {
        return FeedingEvent::factory()->for($this->device)->create($attributes);
    }

    private function historyIds(string $query = ''): array
    {
        return array_column(
            $this->getJson("/api/v1/devices/{$this->device->id}/events{$query}")->assertOk()->json('data'),
            'id',
        );
    }

    #[Group('AC-HIST-06')]
    public function test_history_is_ordered_by_effective_date_with_pending_in_place(): void
    {
        $a = $this->event(['executed_at' => Carbon::parse('2026-12-01 10:00'), 'created_at' => Carbon::parse('2026-12-01 10:00')]);
        $b = $this->event(['status' => 'pending', 'executed_at' => null, 'created_at' => Carbon::parse('2026-12-01 10:05')]);
        $c = $this->event(['executed_at' => Carbon::parse('2026-12-01 09:00'), 'created_at' => Carbon::parse('2026-12-01 09:00')]);
        $older = $this->event(['status' => 'timeout', 'executed_at' => null, 'created_at' => Carbon::parse('2026-12-01 08:00')]);

        $this->assertSame([$b->id, $a->id, $c->id, $older->id], $this->historyIds());
    }

    #[Group('AC-HIST-07')]
    public function test_history_can_be_filtered_by_status(): void
    {
        $success = $this->event(['status' => 'success']);
        $this->event(['status' => 'pending', 'executed_at' => null]);
        $this->event(['status' => 'failed']);
        $this->event(['status' => 'timeout', 'executed_at' => null]);

        $this->assertSame([$success->id], $this->historyIds('?status=success'));
        $this->getJson("/api/v1/devices/{$this->device->id}/events?status=xyz")->assertUnprocessable();
    }

    #[Group('AC-HIST-08')]
    public function test_scheduled_events_include_their_schedule(): void
    {
        $schedule = FeedingSchedule::factory()->for($this->device)->create(['scheduled_time' => '08:00']);
        $this->event(['trigger_type' => 'scheduled', 'schedule_id' => $schedule->id]);

        $this->getJson("/api/v1/devices/{$this->device->id}/events")
            ->assertOk()
            ->assertJsonPath('data.0.schedule.id', $schedule->id)
            ->assertJsonPath('data.0.schedule.scheduled_time', fn ($time) => str_starts_with($time, '08:00'));
    }
}
