<?php

namespace Tests\Feature\Api\V1;

use App\Enums\FeedingEventStatus;
use App\Models\Device;
use App\Models\FeedingEvent;
use App\Models\FeedingSchedule;
use Illuminate\Foundation\Testing\RefreshDatabase;
use Illuminate\Support\Carbon;
use Illuminate\Testing\TestResponse;
use PHPUnit\Framework\Attributes\Group;
use Tests\TestCase;

/**
 * Spec 009: o dispositivo registra as refeições agendadas (AC-HIST-01 a 05).
 */
class DeviceEventIngestTest extends TestCase
{
    use RefreshDatabase;

    private const TOKEN = 'token-do-dispositivo-a';

    private Device $device;

    private FeedingSchedule $schedule;

    protected function setUp(): void
    {
        parent::setUp();
        Carbon::setTestNow('2026-12-01 11:10:00');
        $this->device = Device::factory()->withToken(self::TOKEN)->create();
        $this->schedule = FeedingSchedule::factory()->for($this->device)->create(['scheduled_time' => '08:00', 'portion_grams' => 40]);
    }

    private function report(array $overrides = [], ?string $token = self::TOKEN): TestResponse
    {
        $payload = array_merge([
            'schedule_id' => $this->schedule->id,
            'portion_grams' => 40,
            'executed_at' => '2026-12-01T11:00:05Z',
            'status' => 'success',
        ], $overrides);

        return $this->postJson('/api/v1/ingest/events', $payload, $token ? ['X-Device-Token' => $token] : []);
    }

    #[Group('AC-HIST-01')]
    public function test_device_records_scheduled_feeding(): void
    {
        $this->report()->assertCreated()->assertJsonPath('event.trigger_type', 'scheduled');

        $event = FeedingEvent::sole();
        $this->assertSame($this->device->id, $event->device_id);
        $this->assertSame($this->schedule->id, $event->schedule_id);
        $this->assertSame(40, $event->portion_grams);
        $this->assertSame(FeedingEventStatus::Success, $event->status);
        $this->assertTrue($event->executed_at->equalTo(Carbon::parse('2026-12-01 11:00:05', 'UTC')));
    }

    #[Group('AC-HIST-02')]
    public function test_repeated_report_is_not_duplicated(): void
    {
        $first = $this->report()->assertCreated()->json('event.id');

        $this->report()->assertOk()->assertJsonPath('event.id', $first);

        $this->assertSame(1, FeedingEvent::count());
    }

    #[Group('AC-HIST-03')]
    public function test_unknown_or_foreign_schedule_is_recorded_without_schedule(): void
    {
        $foreign = FeedingSchedule::factory()->create();

        $this->report(['schedule_id' => $foreign->id])->assertCreated();
        $this->report(['schedule_id' => 999, 'executed_at' => '2026-12-01T11:01:00Z'])->assertCreated();

        $this->assertSame(2, FeedingEvent::whereNull('schedule_id')->count());
        $this->assertSame(0, $foreign->device->feedingEvents()->count());
    }

    #[Group('AC-HIST-04')]
    public function test_invalid_reports_are_rejected(): void
    {
        $invalid = [
            ['executed_at' => null],
            ['executed_at' => 'ontem'],
            ['executed_at' => '2026-12-01T11:16:00Z'],   // mais de 5 min no futuro
            ['executed_at' => '2026-11-23T11:00:00Z'],   // mais de 7 dias atrás
            ['portion_grams' => 5],
            ['portion_grams' => 501],
            ['status' => 'pending'],
            ['status' => 'talvez'],
        ];

        foreach ($invalid as $override) {
            $this->report($override)->assertUnprocessable();
        }

        $this->assertSame(0, FeedingEvent::count());
    }

    #[Group('AC-HIST-05')]
    public function test_requires_device_token(): void
    {
        $this->report([], null)->assertUnauthorized();
        $this->report([], 'token-errado')->assertUnauthorized();
    }
}
