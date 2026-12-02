<?php

namespace App\Console\Commands;

use App\Models\Device;
use Illuminate\Console\Command;
use Illuminate\Support\Facades\Log;

/**
 * Spec 001 (REQ-DEV-07): troca o token de um dispositivo, por exemplo depois de um vazamento.
 */
final class RotateDeviceToken extends Command
{
    protected $signature = 'device:rotate-token {serial : Código serial do alimentador}';

    protected $description = 'Gera um token novo para o alimentador e invalida o antigo';

    public function handle(): int
    {
        $device = Device::where('serial_code', $this->argument('serial'))->first();

        if (! $device) {
            $this->error('Alimentador não encontrado: '.$this->argument('serial'));

            return self::FAILURE;
        }

        $token = Device::generateApiToken();
        $device->forceFill(['api_token' => $token['hash']])->save();

        Log::warning('Token de alimentador trocado pelo comando device:rotate-token.', ['device_id' => $device->id]);

        $this->info('Token novo (aparece só agora, copie já):');
        $this->line($token['plain']);
        $this->newLine();
        $this->comment('O token antigo deixou de funcionar. Configure o novo no firmware:');
        $this->comment('idf.py menuconfig -> Alimentador 3000 -> Token do dispositivo');

        return self::SUCCESS;
    }
}
