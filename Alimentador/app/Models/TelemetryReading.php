<?php

namespace App\Models;

use App\Models\Concerns\BelongsToCurrentPairing;
use Illuminate\Database\Eloquent\Casts\Attribute;
use Illuminate\Database\Eloquent\Factories\HasFactory;
use Illuminate\Database\Eloquent\Model;
use Illuminate\Database\Eloquent\Relations\BelongsTo;

class TelemetryReading extends Model
{
    use BelongsToCurrentPairing;
    use HasFactory;

    const UPDATED_AT = null;

    protected $fillable = [
        'device_id',
        'reservoir_level_cm',
        'reservoir_level_percent',
        'temperature',
        'humidity',
        'battery_voltage',
        'read_at',
    ];

    protected $appends = [
        'reservoir_level_percentage',
    ];

    protected function casts(): array
    {
        return [
            'reservoir_level_cm' => 'decimal:2',
            'reservoir_level_percent' => 'decimal:2',
            'temperature' => 'decimal:2',
            'humidity' => 'decimal:2',
            'battery_voltage' => 'decimal:2',
            'read_at' => 'datetime',
        ];
    }

    /**
     * Nível do reservatório em % (spec 002). Usa a porcentagem enviada pelo firmware;
     * para leituras antigas, só em cm, converte com a altura configurada.
     */
    protected function reservoirLevelPercentage(): Attribute
    {
        return Attribute::make(
            get: function () {
                if ($this->reservoir_level_percent !== null) {
                    return (float) $this->reservoir_level_percent;
                }
                if ($this->reservoir_level_cm === null) {
                    return null;
                }

                $height = (float) config('alimentador.reservoir_height_cm');
                $percentage = ((float) $this->reservoir_level_cm / $height) * 100;

                return round(max(0.0, min(100.0, $percentage)), 2);
            }
        );
    }

    public function device(): BelongsTo
    {
        return $this->belongsTo(Device::class);
    }
}
