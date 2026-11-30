<?php

namespace App\Services;

use App\Enums\AlertSeverity;
use App\Enums\AlertType;
use App\Models\Device;
use App\Models\TelemetryReading;
use Closure;
use Illuminate\Contracts\Pagination\LengthAwarePaginator;
use Illuminate\Support\Carbon;
use Illuminate\Support\Facades\DB;
use Illuminate\Support\Facades\Log;

final class TelemetryService
{
    public function __construct(
        private readonly AlertService $alertService,
    ) {}

    public function ingest(Device $device, array $data): TelemetryReading
    {
        return DB::transaction(function () use ($device, $data) {
            $reading = $device->telemetryReadings()->create([
                'reservoir_level_cm' => $data['reservoir_level_cm'] ?? null,
                'reservoir_level_percent' => $data['reservoir_level_percent'] ?? null,
                'temperature' => $data['temperature'] ?? null,
                'humidity' => $data['humidity'] ?? null,
                'battery_voltage' => $data['battery_voltage'] ?? null,
                'read_at' => $this->readAt($data['read_at'] ?? null),
            ]);

            if ($device->status !== 'online') {
                $device->update(['status' => 'online']);
            }

            $this->evaluateAlerts($device, $reading);

            Log::debug('Telemetria registrada.', [
                'device_id' => $device->id,
                'reading_id' => $reading->id,
            ]);

            return $reading;
        });
    }

    /**
     * REQ-TEL-03/04: horário com fuso é convertido para UTC; sem fuso (firmware antigo,
     * que manda a hora local), não dá para saber o fuso, então usa a hora de recebimento.
     */
    private function readAt(?string $value): Carbon
    {
        if ($value === null || ! preg_match('/(Z|[+-]\d{2}:?\d{2})$/i', trim($value))) {
            return now();
        }

        return Carbon::parse($value)->utc();
    }

    public function getHistory(Device $device, int $perPage = 50): LengthAwarePaginator
    {
        return $device->telemetryReadings()
            ->orderByDesc('read_at')
            ->orderByDesc('id')
            ->paginate(min($perPage, 100));
    }

    public function getLatest(Device $device): ?TelemetryReading
    {
        return $device->telemetryReadings()
            ->orderByDesc('read_at')
            ->orderByDesc('id')
            ->first();
    }

    /**
     * REQ-TEL-06 a 09: cada medida abre o alerta ao passar do limite e só resolve
     * depois de voltar além da margem (histerese). Valores nulos não mudam nada.
     */
    private function evaluateAlerts(Device $device, TelemetryReading $reading): void
    {
        $limits = config('alimentador.alerts');
        $reservoir = $reading->reservoir_level_percentage;

        $this->applyRule(
            device: $device,
            type: AlertType::LowReservoir,
            severity: AlertSeverity::Critical,
            value: $reservoir,
            breached: fn (float $v) => $v < $limits['low_reservoir_percent'],
            cleared: fn (float $v) => $v >= $limits['low_reservoir_clear_percent'],
            message: fn (float $v) => "Ração acabando ({$v}% do reservatório). Reabasteça o alimentador.",
        );

        $this->applyRule(
            device: $device,
            type: AlertType::HighTemperature,
            severity: AlertSeverity::Warning,
            value: $reading->temperature,
            breached: fn (float $v) => $v > $limits['high_temperature_c'],
            cleared: fn (float $v) => $v <= $limits['high_temperature_clear_c'],
            message: fn (float $v) => "Temperatura elevada ({$v}°C). Risco de deterioração da ração.",
        );

        $this->applyRule(
            device: $device,
            type: AlertType::HighHumidity,
            severity: AlertSeverity::Warning,
            value: $reading->humidity,
            breached: fn (float $v) => $v > $limits['high_humidity_percent'],
            cleared: fn (float $v) => $v <= $limits['high_humidity_clear_percent'],
            message: fn (float $v) => "Umidade elevada ({$v}%). Risco de mofo na ração.",
        );
    }

    private function applyRule(
        Device $device,
        AlertType $type,
        AlertSeverity $severity,
        float|string|null $value,
        Closure $breached,
        Closure $cleared,
        Closure $message,
    ): void {
        if ($value === null) {
            return;   // REQ-TEL-08
        }

        $value = (float) $value;
        if ($breached($value)) {
            $this->alertService->createIfNotExists($device, $type, $message($value), $severity);
        } elseif ($cleared($value)) {
            $this->alertService->resolveByType($device, $type);
        }
    }
}
