<?php

namespace App\Http\Requests;

use Closure;
use Illuminate\Foundation\Http\FormRequest;

class StoreFeedingScheduleRequest extends FormRequest
{
    public function authorize(): bool
    {
        return true;
    }

    public function rules(): array
    {
        return [
            'scheduled_time' => [
                'required',
                'date_format:H:i',
                // Spec 003 (REQ-SCH-07): só minutos múltiplos de 5 (decisão de produto, vinda da main).
                function (string $attribute, mixed $value, Closure $fail) {
                    if (is_string($value) && preg_match('/^\d{2}:(\d{2})$/', $value, $m) && ((int) $m[1]) % 5 !== 0) {
                        $fail('Escolha um horário com minutos de 5 em 5 (ex.: 08:30, 08:35, 08:40).');
                    }
                },
            ],
            'portion_grams' => ['required', 'integer', 'min:10', 'max:500'],
            // Spec 003 (REQ-SCH-04): vazio ou ausente significa todos os dias.
            'days_of_week' => ['nullable', 'array', 'max:7'],
            'days_of_week.*' => ['integer', 'min:1', 'max:7'],
            'is_active' => ['nullable', 'boolean'],
        ];
    }

    public function messages(): array
    {
        return [
            'scheduled_time.required' => 'O horário de alimentação é obrigatório.',
            'scheduled_time.date_format' => 'Formato de horário inválido. Use HH:MM.',
            'portion_grams.required' => 'A porção em gramas é obrigatória.',
            'portion_grams.min' => 'Porção mínima: 10g.',
            'portion_grams.max' => 'Porção máxima: 500g.',
        ];
    }
}
