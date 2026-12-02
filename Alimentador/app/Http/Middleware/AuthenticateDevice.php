<?php

namespace App\Http\Middleware;

use App\Models\Device;
use Closure;
use Illuminate\Http\Request;
use Illuminate\Support\Facades\Log;
use Illuminate\Support\Facades\RateLimiter;
use Symfony\Component\HttpFoundation\Response;

/**
 * Autentica o dispositivo pelo header X-Device-Token (spec 001).
 */
final class AuthenticateDevice
{
    /** Chave do dispositivo autenticado em $request->attributes. */
    public const ATTRIBUTE = 'authenticated_device';

    public function handle(Request $request, Closure $next): Response
    {
        $header = $request->header('X-Device-Token');
        $token = is_string($header) ? trim($header) : '';   // REQ-DEV-01

        if ($token === '') {
            return response()->json([
                'message' => 'Token do dispositivo não fornecido.',
            ], 401);
        }

        // REQ-DEV-03b: falhas de token contam por IP, para não deixar adivinhar em série.
        $failuresKey = 'device-auth-failures:'.$request->ip();
        $maxFailures = (int) config('alimentador.device_auth_failures_per_minute');
        if (RateLimiter::tooManyAttempts($failuresKey, $maxFailures)) {
            return response()->json([
                'message' => 'Muitas tentativas com token inválido. Aguarde um minuto.',
            ], 429);
        }

        $device = Device::findByToken($token);

        if (! $device) {
            RateLimiter::hit($failuresKey, 60);
            Log::warning('Tentativa de autenticação de device com token inválido.', [
                'ip' => $request->ip(),
            ]);

            return response()->json([
                'message' => 'Dispositivo não autenticado.',
            ], 401);
        }

        // REQ-DEV-03: limite por dispositivo, contado aqui porque o throttle do Laravel
        // roda antes deste middleware (prioridade) e ainda não saberia qual é o dispositivo.
        $deviceKey = 'device-requests:'.$device->id;
        if (RateLimiter::tooManyAttempts($deviceKey, (int) config('alimentador.device_rate_limit_per_minute'))) {
            return response()->json([
                'message' => 'Muitas requisições deste alimentador. Aguarde um minuto.',
            ], 429, ['Retry-After' => RateLimiter::availableIn($deviceKey)]);
        }
        RateLimiter::hit($deviceKey, 60);

        $device->markSeen();

        // REQ-DEV-02: fica nos atributos da requisição, nunca no input do cliente.
        $request->attributes->set(self::ATTRIBUTE, $device);

        return $next($request);
    }

    /** O dispositivo autenticado por este middleware. */
    public static function device(Request $request): Device
    {
        return $request->attributes->get(self::ATTRIBUTE);
    }
}
