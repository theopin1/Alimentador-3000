<?php

namespace Tests\Feature\Api\V1;

use App\Models\Device;
use App\Models\TelemetryReading;
use Illuminate\Foundation\Testing\RefreshDatabase;
use Illuminate\Support\Carbon;
use Illuminate\Testing\TestResponse;
use PHPUnit\Framework\Attributes\Group;
use Tests\TestCase;

/**
 * Spec 002: contrato da leitura de telemetria (AC-TEL-01 a 05).
 */
class TelemetryIngestTest extends TestCase
{
    use RefreshDatabase;

    private const TOKEN = 'token-do-dispositivo';

    protected function setUp(): void
    {
        parent::setUp();
        Carbon::setTestNow('2026-12-01 11:10:00');
        Device::factory()->withToken(self::TOKEN)->create();
    }

    private function send(array $reading): TestResponse
    {
        return $this->postJson('/api/v1/ingest/telemetry', $reading, ['X-Device-Token' => self::TOKEN]);
    }

    #[Group('AC-TEL-01')]
    public function test_reading_with_percent_and_utc_time(): void
    {
        $this->send([
            'reservoir_level_percent' => 42.5,
            'temperature' => 24.1,
            'humidity' => 55,
            'read_at' => '2026-12-01T11:00:05Z',
        ])->assertCreated()->assertJsonPath('reading.reservoir_level_percentage', 42.5);

        $reading = TelemetryReading::sole();
        $this->assertEquals(42.5, (float) $reading->reservoir_level_percent);
        $this->assertTrue($reading->read_at->equalTo(Carbon::parse('2026-12-01 11:00:05', 'UTC')));
    }

    #[Group('AC-TEL-02')]
    public function test_read_at_without_timezone_uses_receipt_time(): void
    {
        $this->send(['temperature' => 24, 'read_at' => '2026-12-01 08:00:05'])->assertCreated();

        $this->assertTrue(TelemetryReading::sole()->read_at->equalTo(now()));
    }

    #[Group('AC-TEL-02')]
    public function test_null_read_at_from_unsynced_clock_uses_receipt_time(): void
    {
        $this->send(['temperature' => 24, 'read_at' => null])->assertCreated();

        $this->assertTrue(TelemetryReading::sole()->read_at->equalTo(now()));
    }

    #[Group('AC-TEL-03')]
    public function test_invalid_values_are_rejected(): void
    {
        $this->send(['reservoir_level_percent' => -1])->assertUnprocessable();
        $this->send(['reservoir_level_percent' => 101])->assertUnprocessable();
        $this->send(['temperature' => 24, 'read_at' => '2026-12-01T11:16:00Z'])->assertUnprocessable();

        $this->assertSame(0, TelemetryReading::count());
    }

    #[Group('AC-TEL-04')]
    public function test_failed_sensor_fields_are_stored_as_null(): void
    {
        $this->send(['reservoir_level_percent' => 30, 'temperature' => null, 'humidity' => null])->assertCreated();

        $reading = TelemetryReading::sole();
        $this->assertNull($reading->temperature);
        $this->assertNull($reading->humidity);
        $this->assertEquals(30, (float) $reading->reservoir_level_percent);
    }

    #[Group('AC-TEL-05')]
    public function test_legacy_centimeters_are_converted_with_14_cm_height(): void
    {
        $this->send(['reservoir_level_cm' => 15])->assertCreated()->assertJsonPath('reading.reservoir_level_percentage', 100);
        $this->send(['reservoir_level_cm' => 7])->assertCreated()->assertJsonPath('reading.reservoir_level_percentage', 50);
    }
}
