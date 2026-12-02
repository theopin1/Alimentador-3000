<?php

use Illuminate\Database\Migrations\Migration;
use Illuminate\Database\Schema\Blueprint;
use Illuminate\Support\Facades\Schema;

/**
 * Spec 002 (REQ-TEL-01): o firmware passa a enviar o nível em porcentagem,
 * calculado com a altura real do reservatório.
 */
return new class extends Migration
{
    public function up(): void
    {
        Schema::table('telemetry_readings', function (Blueprint $table) {
            $table->decimal('reservoir_level_percent', 5, 2)->nullable()->after('reservoir_level_cm');
        });
    }

    public function down(): void
    {
        Schema::table('telemetry_readings', function (Blueprint $table) {
            $table->dropColumn('reservoir_level_percent');
        });
    }
};
