<?php

namespace Database\Factories;

use App\Models\Device;
use App\Models\User;
use Illuminate\Database\Eloquent\Factories\Factory;
use Illuminate\Support\Str;

/**
 * @extends Factory<Device>
 */
class DeviceFactory extends Factory
{
    protected $model = Device::class;

    public function definition(): array
    {
        return [
            'serial_code' => strtoupper(Str::random(16)),
            'name' => 'Alimentador '.fake()->firstName(),
            'status' => 'offline',
            'api_token' => hash('sha256', Str::random(64)),
        ];
    }

    /** Dispositivo cujo token em texto puro é $plain (para chamar as rotas de ingest). */
    public function withToken(string $plain): static
    {
        return $this->state(fn () => ['api_token' => hash('sha256', $plain)]);
    }

    public function pairedTo(User $user): static
    {
        return $this->state(fn () => ['user_id' => $user->id, 'paired_at' => now()]);
    }
}
