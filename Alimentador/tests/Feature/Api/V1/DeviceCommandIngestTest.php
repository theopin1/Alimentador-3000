<?php

namespace Tests\Feature\Api\V1;

use App\Enums\FeedingEventStatus;
use App\Models\Device;
use App\Models\FeedingEvent;
use Illuminate\Foundation\Testing\RefreshDatabase;
use Illuminate\Testing\TestResponse;
use PHPUnit\Framework\Attributes\Group;
use Tests\TestCase;

/**
 * Spec 004: o dispositivo busca e confirma comandos manuais (AC-FEED-07 a 15).
 */
class DeviceCommandIngestTest extends TestCase
{
    use RefreshDatabase;

    private const TOKEN_A = 'token-do-dispositivo-a';

    private const TOKEN_B = 'token-do-dispositivo-b';

    private Device $deviceA;

    private Device $deviceB;

    protected function setUp(): void
    {
        parent::setUp();
        $this->deviceA = Device::factory()->withToken(self::TOKEN_A)->create();
        $this->deviceB = Device::factory()->withToken(self::TOKEN_B)->create();
    }

    private function pendingFor(Device $device, array $attributes = []): FeedingEvent
    {
        return FeedingEvent::factory()->for($device)->pendingManual()->create($attributes);
    }

    private function commands(string $token = self::TOKEN_A): TestResponse
    {
        return $this->getJson('/api/v1/ingest/commands', ['X-Device-Token' => $token]);
    }

    private function reportResult(int $id, mixed $status, string $token = self::TOKEN_A): TestResponse
    {
        return $this->postJson("/api/v1/ingest/commands/{$id}/result", ['status' => $status], ['X-Device-Token' => $token]);
    }

    #[Group('AC-FEED-07')]
    public function test_device_receives_its_pending_command(): void
    {
        $event = $this->pendingFor($this->deviceA, ['portion_grams' => 30]);

        $response = $this->commands()->assertOk()
            ->assertJsonCount(1, 'commands')
            ->assertJsonPath('commands.0.id', $event->id)
            ->assertJsonPath('commands.0.type', 'feed')
            ->assertJsonPath('commands.0.portion_grams', 30);

        $this->assertEqualsCanonicalizing(['id', 'type', 'portion_grams', 'expires_at'], array_keys($response->json('commands.0')));
        $this->assertEquals(
            $event->created_at->addSeconds(120)->toIso8601String(),
            $response->json('commands.0.expires_at'),
        );
    }

    #[Group('AC-FEED-08')]
    public function test_device_does_not_see_other_device_commands(): void
    {
        $this->pendingFor($this->deviceB);

        $this->commands()->assertOk()->assertExactJson(['commands' => []]);
    }

    #[Group('AC-FEED-09')]
    public function test_expired_command_is_not_delivered_and_becomes_timeout(): void
    {
        $event = $this->pendingFor($this->deviceA, ['created_at' => now()->subMinutes(3)]);

        $this->commands()->assertOk()->assertExactJson(['commands' => []]);

        $this->assertSame(FeedingEventStatus::Timeout, $event->fresh()->status);
    }

    #[Group('AC-FEED-10')]
    public function test_success_result_completes_the_command(): void
    {
        $event = $this->pendingFor($this->deviceA);

        $this->reportResult($event->id, 'success')->assertOk()->assertJsonPath('event.status', 'success');

        $event->refresh();
        $this->assertSame(FeedingEventStatus::Success, $event->status);
        $this->assertNotNull($event->executed_at);
        $this->commands()->assertExactJson(['commands' => []]);
    }

    #[Group('AC-FEED-23')]
    public function test_ack_route_from_older_firmware_also_completes_the_command(): void
    {
        $event = $this->pendingFor($this->deviceA);

        $this->postJson("/api/v1/ingest/commands/{$event->id}/ack", ['status' => 'success'], ['X-Device-Token' => self::TOKEN_A])
            ->assertOk()
            ->assertJsonPath('event.status', 'success');

        $this->assertSame(FeedingEventStatus::Success, $event->fresh()->status);
    }

    #[Group('AC-FEED-11')]
    public function test_failed_result_is_recorded(): void
    {
        $event = $this->pendingFor($this->deviceA);

        $this->reportResult($event->id, 'failed')->assertOk();

        $this->assertSame(FeedingEventStatus::Failed, $event->fresh()->status);
    }

    #[Group('AC-FEED-12')]
    public function test_device_cannot_report_result_of_other_device_command(): void
    {
        $event = $this->pendingFor($this->deviceB);

        $this->reportResult($event->id, 'success')->assertNotFound();

        $this->assertSame(FeedingEventStatus::Pending, $event->fresh()->status);
    }

    #[Group('AC-FEED-13')]
    public function test_result_for_finished_command_is_conflict(): void
    {
        $done = FeedingEvent::factory()->for($this->deviceA)->create(['status' => 'success']);
        $expired = FeedingEvent::factory()->for($this->deviceA)->create(['status' => 'timeout', 'executed_at' => null]);

        $this->reportResult($done->id, 'failed')->assertConflict();
        $this->reportResult($expired->id, 'success')->assertConflict();

        $this->assertSame(FeedingEventStatus::Success, $done->fresh()->status);
        $this->assertSame(FeedingEventStatus::Timeout, $expired->fresh()->status);
    }

    #[Group('AC-FEED-14')]
    public function test_result_status_must_be_success_or_failed(): void
    {
        $event = $this->pendingFor($this->deviceA);

        $this->reportResult($event->id, 'talvez')->assertUnprocessable();
        $this->reportResult($event->id, 'pending')->assertUnprocessable();

        $this->assertSame(FeedingEventStatus::Pending, $event->fresh()->status);
    }

    #[Group('AC-FEED-15')]
    public function test_command_routes_require_device_token(): void
    {
        $event = $this->pendingFor($this->deviceA);

        $this->getJson('/api/v1/ingest/commands')->assertUnauthorized();
        $this->commands('token-errado')->assertUnauthorized();
        $this->postJson("/api/v1/ingest/commands/{$event->id}/result", ['status' => 'success'])->assertUnauthorized();
        $this->reportResult($event->id, 'success', 'token-errado')->assertUnauthorized();
    }
}
