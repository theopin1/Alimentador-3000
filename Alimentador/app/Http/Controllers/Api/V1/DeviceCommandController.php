<?php

namespace App\Http\Controllers\Api\V1;

use App\Http\Controllers\Controller;
use App\Services\FeedingService;
use Illuminate\Http\JsonResponse;
use Illuminate\Http\Request;

/**
 * Rotas usadas pelo ESP32 (autenticadas por X-Device-Token) para buscar
 * e confirmar comandos manuais disparados pelo botão de play do app.
 */
final class DeviceCommandController extends Controller
{
    public function __construct(
        private readonly FeedingService $feedingService,
    ) {}

    public function index(Request $request): JsonResponse
    {
        $device = $request->get('authenticated_device');

        $commands = $this->feedingService->pendingCommands($device)
            ->map(fn ($event) => [
                'id'            => $event->id,
                'type'          => 'feed',
                'portion_grams' => $event->portion_grams,
            ])
            ->values();

        return response()->json(['commands' => $commands]);
    }

    public function ack(Request $request, int $event): JsonResponse
    {
        $device = $request->get('authenticated_device');

        $validated = $request->validate([
            'status' => ['required', 'in:success,failed'],
        ]);

        $updated = $this->feedingService->acknowledgeCommand(
            device: $device,
            eventId: $event,
            success: $validated['status'] === 'success',
        );

        if (! $updated) {
            return response()->json([
                'message' => 'Comando não encontrado ou já finalizado.',
            ], 404);
        }

        return response()->json([
            'message' => 'Comando confirmado.',
            'event'   => $updated,
        ]);
    }
}
