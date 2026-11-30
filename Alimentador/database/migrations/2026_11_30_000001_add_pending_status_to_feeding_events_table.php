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
        Schema::table('feeding_events', function (Blueprint $table) {
            $table->enum('status', ['pending', 'success', 'failed', 'timeout'])
                ->default('success')
                ->change();
        });
    }

    public function down(): void
    {
        DB::table('feeding_events')->where('status', 'pending')->update(['status' => 'timeout']);

        Schema::table('feeding_events', function (Blueprint $table) {
            $table->enum('status', ['success', 'failed', 'timeout'])
                ->default('success')
                ->change();
        });
    }
};
