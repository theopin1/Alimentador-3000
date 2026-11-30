<?php

namespace Database\Seeders;

use App\Services\DeviceProvisioner;
use Illuminate\Database\Seeder;

/**
 * Alimentadores de teste para desenvolvimento local (spec 005, REQ-PAIR-06).
 * Os tokens são aleatórios e aparecem no terminal; nunca roda em produção.
 */
class DeviceSeeder extends Seeder
{
    public function run(DeviceProvisioner $provisioner): void
    {
        if (app()->environment('production')) {
            $this->command?->warn('DeviceSeeder não roda em produção. Use php artisan device:provision.');

            return;
        }

        $rows = [];
        for ($i = 0; $i < 2; $i++) {
            $created = $provisioner->provision();
            $rows[] = [$created['device']->serial_code, $created['token']];
        }

        $this->command?->table(['Serial (etiqueta)', 'Token (firmware)'], $rows);
    }
}
