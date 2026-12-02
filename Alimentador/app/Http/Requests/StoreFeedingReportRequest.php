<?php

namespace App\Http\Requests;

use Illuminate\Foundation\Http\FormRequest;

/**
 * Registro de uma refeição feita pelo dispositivo (spec 009).
 */
class StoreFeedingReportRequest extends FormRequest
{
    /** Q3: aceita registros de até 7 dias atrás (fila offline) e até 5 min no futuro (relógio). */
    private const MAX_AGE_DAYS = 7;

    private const MAX_FUTURE_MINUTES = 5;

    public function authorize(): bool
    {
        return true;
    }

    public function rules(): array
    {
        return [
            'schedule_id' => ['nullable', 'integer'],
            'portion_grams' => ['required', 'integer', 'min:10', 'max:500'],
            'executed_at' => [
                'required',
                'date',
                'after_or_equal:'.now()->subDays(self::MAX_AGE_DAYS)->toIso8601String(),
                'before_or_equal:'.now()->addMinutes(self::MAX_FUTURE_MINUTES)->toIso8601String(),
            ],
            'status' => ['required', 'string', 'in:success,failed'],
        ];
    }
}
