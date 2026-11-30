<?php

namespace App\Http\Controllers\Api\V1;

use App\Enums\FeedingEventStatus;
use App\Http\Controllers\Controller;
use App\Http\Middleware\AuthenticateDevice;
use App\Http\Requests\StoreFeedingReportRequest;
use App\Services\FeedingService;
use Illuminate\Http\JsonResponse;
use Illuminate\Support\Carbon;

/**
 * Refeições registradas pelo próprio dispositivo (spec 009).
 */
final class DeviceEventController extends Controller
{
    public function __construct(
        private readonly FeedingService $feedingService,
    ) {}

    public function store(StoreFeedingReportRequest $request): JsonResponse
    {
        [$event, $created] = $this->feedingService->recordScheduledFeeding(
            device: AuthenticateDevice::device($request),
            scheduleId: $request->validated('schedule_id'),
            portionGrams: (int) $request->validated('portion_grams'),
            executedAt: Carbon::parse($request->validated('executed_at'))->utc(),
            status: FeedingEventStatus::from($request->validated('status')),
        );

        return response()->json(['event' => $event], $created ? 201 : 200);
    }
}
