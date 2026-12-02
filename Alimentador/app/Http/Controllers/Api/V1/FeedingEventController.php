<?php

namespace App\Http\Controllers\Api\V1;

use App\Enums\FeedingEventStatus;
use App\Http\Controllers\Controller;
use App\Models\Device;
use App\Services\FeedingService;
use Illuminate\Http\JsonResponse;
use Illuminate\Http\Request;
use Illuminate\Support\Facades\Gate;
use Illuminate\Validation\Rule;

final class FeedingEventController extends Controller
{
    public function __construct(
        private readonly FeedingService $feedingService,
    ) {}

    public function index(Request $request, Device $device): JsonResponse
    {
        Gate::authorize('view', $device);

        $validated = $request->validate([
            'status' => ['nullable', Rule::enum(FeedingEventStatus::class)],
        ]);

        $events = $this->feedingService->getEventHistory(
            device: $device,
            perPage: (int) $request->get('per_page', 30),
            status: isset($validated['status']) ? FeedingEventStatus::from($validated['status']) : null,
        );

        return response()->json($events);
    }

    public function feed(Request $request, Device $device): JsonResponse
    {
        Gate::authorize('feed', $device);

        $validated = $request->validate([
            'portion_grams' => ['nullable', 'integer', 'min:10', 'max:500'],
        ]);

        $event = $this->feedingService->triggerManualFeed(
            device: $device,
            portionGrams: $validated['portion_grams'] ?? null,
        );

        return response()->json([
            'message' => 'Comando enviado ao alimentador.',
            'event' => $event,
        ], 202);
    }
}
