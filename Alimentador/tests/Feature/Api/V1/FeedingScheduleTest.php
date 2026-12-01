<?php

namespace Tests\Feature\Api\V1;

use App\Models\Device;
use App\Models\FeedingSchedule;
use App\Models\User;
use Illuminate\Foundation\Testing\RefreshDatabase;
use Illuminate\Testing\TestResponse;
use Laravel\Sanctum\Sanctum;
use PHPUnit\Framework\Attributes\Group;
use Tests\TestCase;

/**
 * Spec 003: agendamentos de alimentação na API (AC-SCH-01 a 10).
 */
class FeedingScheduleTest extends TestCase
{
    use RefreshDatabase;

    private const TOKEN = 'token-do-dispositivo';

    private Device $device;

    protected function setUp(): void
    {
        parent::setUp();
        $owner = User::factory()->create();
        $this->device = Device::factory()->pairedTo($owner)->withToken(self::TOKEN)->create();
        Sanctum::actingAs($owner);
    }

    private function create(array $payload): TestResponse
    {
        return $this->postJson("/api/v1/devices/{$this->device->id}/schedules", $payload + ['portion_grams' => 40]);
    }

    private function update(FeedingSchedule $schedule, array $payload): TestResponse
    {
        return $this->putJson("/api/v1/schedules/{$schedule->id}", $payload + ['portion_grams' => 40]);
    }

    private function scheduleAt(string $time, array $attributes = []): FeedingSchedule
    {
        return FeedingSchedule::factory()->for($this->device)->create(['scheduled_time' => $time] + $attributes);
    }

    #[Group('AC-SCH-01')]
    public function test_creates_schedule(): void
    {
        $this->create(['scheduled_time' => '08:00', 'days_of_week' => [1, 3, 5]])
            ->assertCreated()
            ->assertJsonPath('schedule.scheduled_time', '08:00')
            ->assertJsonPath('schedule.days_of_week', [1, 3, 5])
            ->assertJsonPath('schedule.is_active', true);
    }

    #[Group('AC-SCH-02')]
    public function test_missing_days_means_every_day_on_create(): void
    {
        $this->create(['scheduled_time' => '08:00'])->assertCreated()
            ->assertJsonPath('schedule.days_of_week', [1, 2, 3, 4, 5, 6, 7]);
    }

    #[Group('AC-SCH-03')]
    public function test_refuses_more_than_20_schedules(): void
    {
        for ($h = 0; $h < 20; $h++) {
            $this->scheduleAt(sprintf('%02d:00', $h));
        }

        $this->create(['scheduled_time' => '21:30'])
            ->assertUnprocessable()
            ->assertJsonPath('errors.scheduled_time.0', 'Limite de 20 agendamentos por alimentador.');

        $this->assertSame(20, $this->device->feedingSchedules()->count());
    }

    #[Group('AC-SCH-04')]
    public function test_refuses_duplicate_time_even_if_inactive(): void
    {
        $this->scheduleAt('08:00', ['is_active' => false]);

        $this->create(['scheduled_time' => '08:00'])
            ->assertUnprocessable()
            ->assertJsonPath('errors.scheduled_time.0', 'Já existe um agendamento neste horário.');
    }

    #[Group('AC-SCH-05')]
    public function test_days_are_deduplicated_and_sorted(): void
    {
        $this->create(['scheduled_time' => '08:00', 'days_of_week' => [3, 1, 1]])
            ->assertCreated()
            ->assertJsonPath('schedule.days_of_week', [1, 3]);
    }

    #[Group('AC-SCH-06')]
    public function test_edit_cannot_move_onto_another_schedules_time(): void
    {
        $morning = $this->scheduleAt('08:00');
        $noon = $this->scheduleAt('12:00');

        $this->update($noon, ['scheduled_time' => '08:00'])->assertUnprocessable();
        $this->update($morning, ['scheduled_time' => '08:00', 'portion_grams' => 60])->assertOk();

        $this->assertSame(60, $morning->fresh()->portion_grams);
    }

    #[Group('AC-SCH-07')]
    public function test_empty_days_on_edit_means_every_day(): void
    {
        foreach ([[], ['days_of_week' => null], ['days_of_week' => []]] as $variant) {
            $schedule = $this->scheduleAt('08:00', ['days_of_week' => [1]]);

            $this->update($schedule, ['scheduled_time' => '08:00'] + $variant)
                ->assertOk()
                ->assertJsonPath('schedule.days_of_week', [1, 2, 3, 4, 5, 6, 7]);

            $schedule->delete();
        }
    }

    #[Group('AC-SCH-08')]
    public function test_time_is_always_hh_mm(): void
    {
        $this->scheduleAt('08:00:00');

        $this->getJson("/api/v1/devices/{$this->device->id}/schedules")
            ->assertOk()->assertJsonPath('schedules.0.scheduled_time', '08:00');
        $this->getJson('/api/v1/ingest/schedules', ['X-Device-Token' => self::TOKEN])
            ->assertOk()->assertJsonPath('schedules.0.scheduled_time', '08:00');
    }

    #[Group('AC-SCH-12')]
    public function test_minutes_must_be_multiples_of_five(): void
    {
        $this->create(['scheduled_time' => '08:03'])
            ->assertUnprocessable()
            ->assertJsonPath('errors.scheduled_time.0', 'Escolha um horário com minutos de 5 em 5 (ex.: 08:30, 08:35, 08:40).');

        $this->create(['scheduled_time' => '08:05'])->assertCreated();

        $schedule = $this->device->feedingSchedules()->sole();
        $this->update($schedule, ['scheduled_time' => '08:07'])->assertUnprocessable();
    }

    #[Group('AC-SCH-09')]
    public function test_only_owner_manages_schedules(): void
    {
        $schedule = $this->scheduleAt('08:00');
        Sanctum::actingAs(User::factory()->create());

        $this->getJson("/api/v1/devices/{$this->device->id}/schedules")->assertForbidden();
        $this->create(['scheduled_time' => '09:00'])->assertForbidden();
        $this->update($schedule, ['scheduled_time' => '10:00'])->assertForbidden();
        $this->deleteJson("/api/v1/schedules/{$schedule->id}")->assertForbidden();

        $this->assertSame(1, $this->device->feedingSchedules()->count());
        $this->assertStringStartsWith('08:00', $schedule->fresh()->scheduled_time);
    }

    #[Group('AC-SCH-10')]
    public function test_invalid_input_is_rejected(): void
    {
        $invalid = [
            ['scheduled_time' => '25:00'],
            ['scheduled_time' => '8h'],
            ['scheduled_time' => '08:00', 'portion_grams' => 5],
            ['scheduled_time' => '08:00', 'portion_grams' => 501],
            ['scheduled_time' => '08:00', 'days_of_week' => [0]],
            ['scheduled_time' => '08:00', 'days_of_week' => [8]],
        ];

        foreach ($invalid as $payload) {
            $this->create($payload)->assertUnprocessable();
        }

        $this->assertSame(0, $this->device->feedingSchedules()->count());
    }
}
