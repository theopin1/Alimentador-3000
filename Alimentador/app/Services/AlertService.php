<?php

namespace App\Services;

use App\Enums\AlertSeverity;
use App\Enums\AlertType;
use App\Models\Alert;
use App\Models\Device;
use App\Models\User;
use Illuminate\Auth\Access\AuthorizationException;
use Illuminate\Contracts\Pagination\LengthAwarePaginator;
use Illuminate\Support\Facades\Log;

final class AlertService
{
    public function listForUser(User $user, int $perPage = 30): LengthAwarePaginator
    {
        // REQ-PAIR-04: só alertas a partir do pareamento atual de cada dispositivo.
        return $user->alerts()
            ->whereColumn('alerts.created_at', '>=', 'devices.paired_at')
            ->with('device:id,name,serial_code')
            ->orderByDesc('created_at')
            ->paginate(min($perPage, 100));
    }

    public function markAsRead(Alert $alert, User $user): void
    {
        if ($alert->device->user_id !== $user->id) {
            throw new AuthorizationException(
                'Você não tem permissão para acessar este alerta.'
            );
        }

        $alert->update(['is_read' => true]);

        Log::debug('Alerta marcado como lido.', [
            'alert_id' => $alert->id,
            'device_id' => $alert->device_id,
            'user_id' => $user->id,
        ]);
    }

    public function createIfNotExists(
        Device $device,
        AlertType $type,
        string $message,
        AlertSeverity $severity,
    ): ?Alert {
        $exists = $device->alerts()
            ->where('type', $type)
            ->whereNull('resolved_at')
            ->exists();

        if ($exists) {
            return null;
        }

        $alert = $device->alerts()->create([
            'type' => $type,
            'message' => $message,
            'severity' => $severity,
        ]);

        Log::warning('Alerta gerado automaticamente.', [
            'alert_id' => $alert->id,
            'device_id' => $device->id,
            'type' => $type->value,
            'severity' => $severity->value,
        ]);

        return $alert;
    }

    public function resolveByType(Device $device, AlertType $type): void
    {
        $updated = $device->alerts()
            ->where('type', $type)
            ->whereNull('resolved_at')
            ->update(['resolved_at' => now()]);

        if ($updated > 0) {
            Log::info('Alertas resolvidos automaticamente.', [
                'device_id' => $device->id,
                'type' => $type->value,
                'count' => $updated,
            ]);
        }
    }

    public function resolve(Alert $alert, User $user): void
    {
        if ($alert->device->user_id !== $user->id) {
            throw new AuthorizationException(
                'Você não tem permissão para acessar este alerta.'
            );
        }

        if ($alert->resolved_at === null) {
            $alert->update(['resolved_at' => now()]);

            Log::info('Alerta resolvido manualmente.', [
                'alert_id' => $alert->id,
                'device_id' => $alert->device_id,
                'user_id' => $user->id,
            ]);
        }
    }
}
