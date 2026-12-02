<?php

namespace App\Http\Requests;

use Illuminate\Foundation\Http\FormRequest;

class StoreCommandResultRequest extends FormRequest
{
    public function authorize(): bool
    {
        return true;
    }

    public function rules(): array
    {
        return [
            'status' => ['required', 'string', 'in:success,failed'],
        ];
    }

    public function messages(): array
    {
        return [
            'status.in' => 'O resultado deve ser success ou failed.',
        ];
    }
}
