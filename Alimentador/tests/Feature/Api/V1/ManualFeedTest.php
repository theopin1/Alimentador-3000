<?php

namespace Tests\Feature\Api\V1;

use App\Models\Device;
use App\Models\FeedingEvent;
use App\Models\User;
use Illuminate\Foundation\Testing\RefreshDatabase;
use Illuminate\Testing\TestResponse;
use Laravel\Sanctum\Sanctum;
use Tests\TestCase;

/**
 * Spec 004: pedido de alimentação manual pelo app.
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
    }

    private function feed(array $payload = []): TestResponse
    {
        return $this->postJson("/api/v1/devices/{$this->device->id}/feed", $payload);
    }

    /** Caracterização: hoje o pedido é gravado como sucesso, sem o dispositivo saber. */
    public function test_char_feed_is_recorded_as_success_immediately(): void
    {
        Sanctum::actingAs($this->owner);

        $this->feed(['portion_grams' => 30])
            ->assertCreated()
            ->assertJsonPath('event.status', 'success');

        $this->assertSame(1, FeedingEvent::count());
    }
}
