<?php

namespace App\Services;

use App\Models\Device;

/**
 * Spec 005 (REQ-PAIR-05): cadastra alimentadores novos com serial e token aleatórios.
 */
final class DeviceProvisioner
{
    /** Sem 0, O, 1 e I, que se confundem quando o serial é lido na etiqueta. */
    private const SERIAL_ALPHABET = 'ABCDEFGHJKLMNPQRSTUVWXYZ23456789';

    private const SERIAL_LENGTH = 16;

    /**
     * @return array{device: Device, token: string} o token em texto puro só existe aqui
     */
    public function provision(): array
    {
        $token = Device::generateApiToken();

        $device = Device::create([
            'serial_code' => $this->uniqueSerial(),
            'api_token' => $token['hash'],
            'status' => 'offline',
        ]);

        return ['device' => $device, 'token' => $token['plain']];
    }

    private function uniqueSerial(): string
    {
        do {
            $serial = '';
            for ($i = 0; $i < self::SERIAL_LENGTH; $i++) {
                $serial .= self::SERIAL_ALPHABET[random_int(0, strlen(self::SERIAL_ALPHABET) - 1)];
            }
        } while (Device::where('serial_code', $serial)->exists());

        return $serial;
    }
}
