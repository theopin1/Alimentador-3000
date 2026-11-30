<?php

namespace App\Http\Controllers\Api\V1;

use App\Enums\FeedingEventStatus;
use App\Http\Controllers\Controller;
use App\Http\Middleware\AuthenticateDevice;
use App\Http\Requests\StoreCommandResultRequest;
use App\Services\FeedingService;
use Illuminate\Http\JsonResponse;
use Illuminate\Http\Request;

/**
 * Comandos que o dispositivo busca e confirma (spec 004).
 */
final class DeviceCommandController extends Controller
{
    public function __construct(
        private readonly FeedingService $feedingService,
    ) {}

    public function index(Request $request): JsonResponse
    {
        $device = AuthenticateDevice::device($request);
        $command = $this->feedingService->nextPendingCommand($device);

        return response()->json([
            'commands' => $command ? [[
                'id' => $command->id,
                'type' => 'feed',
                'portion_grams' => $command->portion_grams,
                'expires_at' => $command->created_at
                    ->addSeconds(FeedingService::COMMAND_TTL_SECONDS)
                    ->toIso8601String(),
            ]] : [],
        ]);
    }

    public function result(StoreCommandResultRequest $request, int $command): JsonResponse
    {
        $event = $this->feedingService->recordCommandResult(
            device: AuthenticateDevice::device($request),
            commandId: $command,
            status: FeedingEventStatus::from($request->validated('status')),
        );

        return response()->json(['event' => $event]);
    }
}
