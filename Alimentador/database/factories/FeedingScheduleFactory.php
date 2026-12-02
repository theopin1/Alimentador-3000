<?php

namespace Database\Factories;

use App\Models\Device;
use App\Models\FeedingSchedule;
use Illuminate\Database\Eloquent\Factories\Factory;

/**
 * @extends Factory<FeedingSchedule>
 */
class FeedingScheduleFactory extends Factory
{
    protected $model = FeedingSchedule::class;

    public function definition(): array
    {
        return [
            'device_id' => Device::factory(),
            'scheduled_time' => sprintf('%02d:%02d', fake()->numberBetween(0, 23), fake()->randomElement([0, 15, 30, 45])),
            'portion_grams' => 50,
            'days_of_week' => [1, 2, 3, 4, 5, 6, 7],
            'is_active' => true,
        ];
    }

    public function inactive(): static
    {
        return $this->state(fn () => ['is_active' => false]);
    }
}
