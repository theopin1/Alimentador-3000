<?php

namespace App\Models;

use Illuminate\Database\Eloquent\Casts\Attribute;
use Illuminate\Database\Eloquent\Factories\HasFactory;
use Illuminate\Database\Eloquent\Model;
use Illuminate\Database\Eloquent\Relations\BelongsTo;
use Illuminate\Database\Eloquent\Relations\HasMany;

class FeedingSchedule extends Model
{
    use HasFactory;

    protected $fillable = [
        'device_id',
        'scheduled_time',
        'portion_grams',
        'days_of_week',
        'is_active',
    ];

    public const ALL_DAYS = [1, 2, 3, 4, 5, 6, 7];

    protected function casts(): array
    {
        return [
            'is_active' => 'boolean',
        ];
    }

    /**
     * REQ-SCH-05: "HH:MM" na saída, em qualquer banco. Gravado como "HH:MM:00",
     * o mesmo formato que o PostgreSQL usa, para a comparação de duplicidade funcionar igual.
     */
    protected function scheduledTime(): Attribute
    {
        return Attribute::make(
            get: fn (?string $value) => $value === null ? null : substr($value, 0, 5),
            set: fn (string $value) => substr($value, 0, 5).':00',
        );
    }

    /** REQ-SCH-03/04: sem repetição, em ordem; vazio ou nulo vira todos os dias. */
    protected function daysOfWeek(): Attribute
    {
        return Attribute::make(
            get: fn (?string $value) => $value === null ? null : json_decode($value, true),
            set: function (?array $value) {
                $days = array_values(array_unique(array_map('intval', $value ?? [])));
                sort($days);

                return json_encode($days === [] ? self::ALL_DAYS : $days);
            },
        );
    }

    public function device(): BelongsTo
    {
        return $this->belongsTo(Device::class);
    }

    public function feedingEvents(): HasMany
    {
        return $this->hasMany(FeedingEvent::class, 'schedule_id');
    }
}
