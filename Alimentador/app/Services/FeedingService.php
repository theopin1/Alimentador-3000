<?php

namespace App\Services;

use App\Enums\FeedingEventStatus;
use App\Exceptions\CommandNotPendingException;
use App\Exceptions\ManualFeedAlreadyPendingException;
use App\Models\Device;
use App\Models\FeedingEvent;
use App\Models\FeedingSchedule;
use Illuminate\Contracts\Pagination\LengthAwarePaginator;
use Illuminate\Database\Eloquent\Collection;
use Illuminate\Database\Eloquent\ModelNotFoundException;
use Illuminate\Database\Eloquent\Relations\HasMany;
use Illuminate\Support\Carbon;
use Illuminate\Support\Facades\DB;
use Illuminate\Support\Facades\Log;

final class FeedingService
{
    private const DEFAULT_PORTION_GRAMS = 50;

    private const MAX_SCHEDULES_PER_DEVICE = 20;

    /** Q1 da spec 004: um comando manual vale por 2 minutos. */
    public const COMMAND_TTL_SECONDS = 120;

    public function listSchedules(Device $device): Collection
    {
        return $device->feedingSchedules()
            ->orderBy('scheduled_time')
            ->limit(self::MAX_SCHEDULES_PER_DEVICE)
            ->get();
    }

    /**
     * Agendamentos que o firmware precisa: só os ativos e só os campos usados (spec 007, AC-FWS-17).
     */
    public function listActiveSchedulesForDevice(Device $device): Collection
    {
        return $device->feedingSchedules()
            ->where('is_active', true)
            ->orderBy('scheduled_time')
            ->limit(self::MAX_SCHEDULES_PER_DEVICE)
            ->get(['id', 'scheduled_time', 'portion_grams', 'days_of_week', 'is_active']);
    }

    public function createSchedule(Device $device, array $data): FeedingSchedule
    {
        $schedule = $device->feedingSchedules()->create([
            'scheduled_time' => $data['scheduled_time'],
            'portion_grams' => $data['portion_grams'],
            'days_of_week' => $data['days_of_week'] ?? [1, 2, 3, 4, 5, 6, 7],
            'is_active' => $data['is_active'] ?? true,
        ]);

        Log::info('Agendamento de alimentação criado.', [
            'device_id' => $device->id,
            'schedule_id' => $schedule->id,
            'time' => $data['scheduled_time'],
        ]);

        return $schedule;
    }

    public function updateSchedule(FeedingSchedule $schedule, array $data): FeedingSchedule
    {
        $schedule->update($data);

        Log::info('Agendamento atualizado.', [
            'schedule_id' => $schedule->id,
            'device_id' => $schedule->device_id,
        ]);

        return $schedule->fresh();
    }

    public function deleteSchedule(FeedingSchedule $schedule): void
    {
        $scheduleId = $schedule->id;
        $deviceId = $schedule->device_id;

        $schedule->delete();

        Log::info('Agendamento removido.', [
            'schedule_id' => $scheduleId,
            'device_id' => $deviceId,
        ]);
    }

    /**
     * REQ-HIST-06/07: histórico do mais novo para o mais antigo pela data efetiva
     * (executed_at, ou created_at se ainda não executado), igual em qualquer banco.
     */
    public function getEventHistory(Device $device, int $perPage = 30, ?FeedingEventStatus $status = null): LengthAwarePaginator
    {
        return $device->feedingEvents()
            ->with('schedule:id,scheduled_time')
            ->since($device->paired_at)
            ->when($status, fn ($query) => $query->where('status', $status))
            ->orderByRaw('COALESCE(executed_at, created_at) DESC')
            ->orderByDesc('id')
            ->paginate(min($perPage, 100));
    }

    /**
     * Cria um comando manual pendente para o dispositivo executar (spec 004).
     *
     * @throws ManualFeedAlreadyPendingException se já houver um comando válido aguardando
     */
    public function triggerManualFeed(Device $device, ?int $portionGrams = null): FeedingEvent
    {
        $portion = $portionGrams ?? self::DEFAULT_PORTION_GRAMS;

        $event = DB::transaction(function () use ($device, $portion) {
            $this->expireStaleCommands($device);

            $pending = $this->pendingManualCommands($device)->lockForUpdate()->first();
            if ($pending) {
                throw new ManualFeedAlreadyPendingException($pending);
            }

            return $device->feedingEvents()->create([
                'trigger_type' => 'manual',
                'portion_grams' => $portion,
                'status' => FeedingEventStatus::Pending,
                'executed_at' => null,
            ]);
        });

        Log::info('Alimentação manual solicitada.', [
            'device_id' => $device->id,
            'event_id' => $event->id,
            'grams' => $portion,
        ]);

        return $event->fresh();
    }

    /**
     * REQ-HIST-01/04/05: grava uma refeição agendada informada pelo dispositivo.
     * Um registro repetido devolve o evento existente.
     *
     * @return array{0: FeedingEvent, 1: bool} o evento e se ele foi criado agora
     */
    public function recordScheduledFeeding(
        Device $device,
        ?int $scheduleId,
        int $portionGrams,
        Carbon $executedAt,
        FeedingEventStatus $status,
    ): array {
        // Q2: agendamento apagado ou de outro dispositivo vira refeição sem agendamento.
        $ownScheduleId = $scheduleId !== null && $device->feedingSchedules()->whereKey($scheduleId)->exists()
            ? $scheduleId
            : null;

        $event = $device->feedingEvents()->firstOrCreate(
            [
                'trigger_type' => 'scheduled',
                'schedule_id' => $ownScheduleId,
                'executed_at' => $executedAt,
            ],
            [
                'portion_grams' => $portionGrams,
                'status' => $status,
            ],
        );

        if ($event->wasRecentlyCreated) {
            Log::info('Refeição agendada registrada pelo dispositivo.', [
                'device_id' => $device->id,
                'event_id' => $event->id,
                'schedule_id' => $ownScheduleId,
            ]);
        }

        return [$event, $event->wasRecentlyCreated];
    }

    /** REQ-FEED-04/05: o comando pendente mais antigo e ainda válido, ou null. */
    public function nextPendingCommand(Device $device): ?FeedingEvent
    {
        $this->expireStaleCommands($device);

        return $this->pendingManualCommands($device)->first();
    }

    /**
     * REQ-FEED-06/07: grava o resultado informado pelo dispositivo.
     *
     * @throws ModelNotFoundException se o comando não for deste dispositivo
     * @throws CommandNotPendingException se o comando já tiver terminado
     */
    public function recordCommandResult(Device $device, int $commandId, FeedingEventStatus $status): FeedingEvent
    {
        return DB::transaction(function () use ($device, $commandId, $status) {
            $event = $device->feedingEvents()
                ->where('trigger_type', 'manual')
                ->lockForUpdate()
                ->findOrFail($commandId);

            if ($event->status !== FeedingEventStatus::Pending) {
                throw new CommandNotPendingException;
            }

            $event->update(['status' => $status, 'executed_at' => now()]);

            Log::info('Resultado de alimentação manual recebido.', [
                'device_id' => $device->id,
                'event_id' => $event->id,
                'status' => $status->value,
            ]);

            return $event;
        });
    }

    /** Comandos manuais ainda aguardando o dispositivo, do mais antigo ao mais novo. */
    private function pendingManualCommands(Device $device): HasMany
    {
        return $device->feedingEvents()
            ->where('trigger_type', 'manual')
            ->where('status', FeedingEventStatus::Pending)
            ->orderBy('created_at')
            ->orderBy('id');
    }

    /** REQ-FEED-05: comandos pendentes além do TTL viram timeout. */
    private function expireStaleCommands(Device $device): void
    {
        $this->pendingManualCommands($device)
            ->where('created_at', '<=', now()->subSeconds(self::COMMAND_TTL_SECONDS))
            ->update(['status' => FeedingEventStatus::Timeout]);
    }
}
