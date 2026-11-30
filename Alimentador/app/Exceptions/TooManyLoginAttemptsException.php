<?php

namespace App\Exceptions;

use Illuminate\Http\JsonResponse;
use Symfony\Component\HttpKernel\Exception\TooManyRequestsHttpException;

/**
 * Login bloqueado depois de muitas senhas erradas (spec 006, AC-AUTH-05).
 */
final class TooManyLoginAttemptsException extends TooManyRequestsHttpException
{
    public function __construct(private readonly int $retryAfter)
    {
        parent::__construct($retryAfter, 'Muitas tentativas de login. Tente de novo em 1 minuto.');
    }

    public function render(): JsonResponse
    {
        return response()->json(['message' => $this->getMessage()], 429, ['Retry-After' => $this->retryAfter]);
    }
}
