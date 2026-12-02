<?php

namespace Tests\Feature\Api\V1;

use App\Models\Alert;
use App\Models\Device;
use Illuminate\Foundation\Testing\RefreshDatabase;
use Illuminate\Testing\TestResponse;
use PHPUnit\Framework\Attributes\Group;
use Tests\TestCase;

/**
 * Spec 002: alertas gerados pela telemetria (AC-TEL-06 a 11).
 */
class TelemetryAlertsTest extends TestCase
{
    use RefreshDatabase;

    private const TOKEN = 'token-do-dispositivo';

    private Device $device;

    protected function setUp(): void
    {
        parent::setUp();
        $this->device = Device::factory()->withToken(self::TOKEN)->create();
    }

    private function send(array $reading): TestResponse
    {
        return $this->postJson('/api/v1/ingest/telemetry', $reading, ['X-Device-Token' => self::TOKEN])->assertCreated();
    }

    private function openAlerts(string $type): int
    {
        return Alert::where('device_id', $this->device->id)->where('type', $type)->whereNull('resolved_at')->count();
    }

    private function sendSeries(string $field, array $values): array
    {
        $open = [];
        foreach ($values as $value) {
            $this->send([$field => $value]);
            $open[] = $this->openAlerts(match ($field) {
                'reservoir_level_percent' => 'low_reservoir',
                'temperature' => 'high_temperature',
                'humidity' => 'high_humidity',
            });
        }

        return $open;
    }

    #[Group('AC-TEL-06')]
    public function test_low_reservoir_creates_a_single_critical_alert(): void
    {
        $this->assertSame([1, 1], $this->sendSeries('reservoir_level_percent', [14, 10]));

        $this->assertSame('critical', Alert::sole()->severity->value);
    }

    #[Group('AC-TEL-07')]
    public function test_low_reservoir_resolves_only_past_the_margin(): void
    {
        $this->assertSame([1, 1, 0], $this->sendSeries('reservoir_level_percent', [10, 17, 20]));
    }

    #[Group('AC-TEL-08')]
    public function test_high_temperature_with_hysteresis(): void
    {
        $this->assertSame([0, 1, 1, 0], $this->sendSeries('temperature', [34, 36, 34, 33]));
    }

    #[Group('AC-TEL-09')]
    public function test_high_humidity_with_realistic_threshold(): void
    {
        $this->assertSame([0, 1, 1, 0], $this->sendSeries('humidity', [60, 80, 72, 70]));
    }

    #[Group('AC-TEL-10')]
    public function test_null_values_do_not_change_alerts(): void
    {
        $this->send(['temperature' => 40, 'humidity' => 90]);

        $this->send(['temperature' => null, 'humidity' => null, 'reservoir_level_percent' => 50]);

        $this->assertSame(1, $this->openAlerts('high_temperature'));
        $this->assertSame(1, $this->openAlerts('high_humidity'));
    }

    #[Group('AC-TEL-11')]
    public function test_thresholds_come_from_configuration(): void
    {
        config(['alimentador.alerts.low_reservoir_percent' => 30, 'alimentador.alerts.low_reservoir_clear_percent' => 35]);

        $this->assertSame([1], $this->sendSeries('reservoir_level_percent', [25]));
    }

    #[Group('AC-TEL-06')]
    public function test_legacy_centimeter_readings_also_trigger_low_reservoir(): void
    {
        // 1,4 cm de 14 cm = 10%
        $this->send(['reservoir_level_cm' => 1.4]);

        $this->assertSame(1, $this->openAlerts('low_reservoir'));
    }
}
