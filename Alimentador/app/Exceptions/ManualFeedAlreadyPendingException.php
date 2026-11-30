<?php

namespace App\Exceptions;

use App\Models\FeedingEvent;
use Illuminate\Http\JsonResponse;
use Symfony\Component\HttpKernel\Exception\ConflictHttpException;

/**
 * Já existe um comando manual aguardando o dispositivo (spec 004, AC-FEED-03).
 */
final class ManualFeedAlreadyPendingException extends ConflictHttpException
{
    public function __construct(
        public readonly FeedingEvent $event,
    ) {
        parent::__construct('Já existe uma alimentação aguardando o alimentador.');
    }

    public function render(): JsonResponse
    {
        return response()->json([
            'message' => $this->getMessage(),
            'event' => $this->event,
        ], 409);
    }
}
