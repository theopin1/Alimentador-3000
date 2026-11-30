<?php

namespace App\Console\Commands;

use App\Services\DeviceProvisioner;
use Illuminate\Console\Command;

/**
 * Spec 005 (REQ-PAIR-05): cadastra alimentadores novos para a etiqueta e o firmware.
 */
final class ProvisionDevice extends Command
{
    protected $signature = 'device:provision {--count=1 : Quantos alimentadores cadastrar}';

    protected $description = 'Cadastra alimentadores novos e mostra o serial e o token de cada um';

    public function handle(DeviceProvisioner $provisioner): int
    {
        $count = max(1, (int) $this->option('count'));
        $rows = [];

        for ($i = 0; $i < $count; $i++) {
            $created = $provisioner->provision();
            $rows[] = [$created['device']->serial_code, $created['token']];
        }

        $this->table(['Serial (etiqueta)', 'Token (firmware)'], $rows);
        $this->comment('Os tokens aparecem só agora: copie-os para o menuconfig de cada firmware.');

        return self::SUCCESS;
    }
}
