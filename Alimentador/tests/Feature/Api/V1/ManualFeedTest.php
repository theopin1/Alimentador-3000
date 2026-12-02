<?php

namespace Tests\Feature\Api\V1;

use App\Models\Device;
use App\Models\FeedingEvent;
use App\Models\User;
use Illuminate\Foundation\Testing\RefreshDatabase;
use Illuminate\Testing\TestResponse;
use Laravel\Sanctum\Sanctum;
use PHPUnit\Framework\Attributes\Group;
use Tests\TestCase;

/**
 * Spec 004: pedido de alimentação manual pelo app (AC-FEED-01 a 06).
 */
class ManualFeedTest extends TestCase
{
    use RefreshDatabase;

    private User $owner;

    private Device $device;

    protected function setUp(): void
    {
        parent::setUp();
        $this->owner = User::factory()->create();
        $this->device = Device::factory()->pairedTo($this->owner)->create();
        Sanctum::actingAs($this->owner);
    }

    private function feed(array $payload = []): TestResponse
    {
        return $this->postJson("/api/v1/devices/{$this->device->id}/feed", $payload);
    }

    #[Group('AC-FEED-01')]
    public function test_feed_creates_pending_command(): void
    {
        $this->feed(['portion_grams' => 30])
            ->assertAccepted()
            ->assertJsonPath('event.status', 'pending')
            ->assertJsonPath('event.trigger_type', 'manual')
            ->assertJsonPath('event.portion_grams', 30)
            ->assertJsonPath('event.executed_at', null);

        $this->assertSame(1, FeedingEvent::count());
    }

    #[Group('AC-FEED-02')]
    public function test_feed_uses_default_portion(): void
    {
        $this->feed()->assertAccepted()->assertJsonPath('event.portion_grams', 50);
    }

    #[Group('AC-FEED-03')]
    public function test_feed_is_refused_while_a_command_is_pending(): void
    {
        $pending = FeedingEvent::factory()->for($this->device)->pendingManual()->create();

        $this->feed()
            ->assertConflict()
            ->assertJsonPath('message', 'Já existe uma alimentação aguardando o alimentador.')
            ->assertJsonPath('event.id', $pending->id);

        $this->assertSame(1, FeedingEvent::count());
    }

    #[Group('AC-FEED-04')]
    public function test_expired_pending_command_becomes_timeout_and_new_one_is_created(): void
    {
        $old = FeedingEvent::factory()->for($this->device)->pendingManual()
            ->create(['created_at' => now()->subMinutes(3)]);

        $this->feed()->assertAccepted()->assertJsonPath('event.status', 'pending');

        $this->assertSame('timeout', $old->fresh()->status->value);
        $this->assertSame(2, FeedingEvent::count());
    }

    #[Group('AC-FEED-05')]
    public function test_only_owner_can_feed(): void
    {
        Sanctum::actingAs(User::factory()->create());

        $this->feed()->assertForbidden();

        $this->assertSame(0, FeedingEvent::count());
    }

    #[Group('AC-FEED-06')]
    public function test_portion_must_be_between_10_and_500(): void
    {
        $this->feed(['portion_grams' => 5])->assertUnprocessable();
        $this->feed(['portion_grams' => 501])->assertUnprocessable();

        $this->assertSame(0, FeedingEvent::count());
    }
}
