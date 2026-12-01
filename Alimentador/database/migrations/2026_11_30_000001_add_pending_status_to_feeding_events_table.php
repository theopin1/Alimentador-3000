<?php

use Illuminate\Database\Migrations\Migration;
use Illuminate\Database\Schema\Blueprint;
use Illuminate\Support\Facades\DB;
use Illuminate\Support\Facades\Schema;

return new class extends Migration
{
    /** Adiciona o status 'pending' (comando manual aguardando o ESP32). */
    public function up(): void
    {
        // No PostgreSQL, enum()->change() gera SQL inválido ("syntax error at or near check").
        // Lá quem libera o 'pending' é a migration seguinte, 2026_11_30_000001_allow_pending_feeding_events.
        if (DB::getDriverName() === 'pgsql') {
            return;
        }

        Schema::table('feeding_events', function (Blueprint $table) {
            $table->enum('status', ['pending', 'success', 'failed', 'timeout'])
                ->default('success')
                ->change();
        });
    }

    public function down(): void
    {
        if (DB::getDriverName() === 'pgsql') {
            return;
        }

        DB::table('feeding_events')->where('status', 'pending')->update(['status' => 'timeout']);

        Schema::table('feeding_events', function (Blueprint $table) {
            $table->enum('status', ['success', 'failed', 'timeout'])
                ->default('success')
                ->change();
        });
    }
};
