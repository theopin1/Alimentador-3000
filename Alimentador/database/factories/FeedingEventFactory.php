<?php

namespace Database\Factories;

use App\Models\Device;
use App\Models\FeedingEvent;
use Illuminate\Database\Eloquent\Factories\Factory;

/**
 * @extends Factory<FeedingEvent>
 */
class FeedingEventFactory extends Factory
{
    protected $model = FeedingEvent::class;

    public function definition(): array
    {
        return [
            'device_id' => Device::factory(),
            'trigger_type' => 'manual',
            'portion_grams' => 50,
            'status' => 'success',
            'executed_at' => now(),
        ];
    }

    /** Comando manual ainda não executado pelo dispositivo. */
    public function pendingManual(): static
    {
        return $this->state(fn () => ['trigger_type' => 'manual', 'status' => 'pending', 'executed_at' => null]);
    }
}
