<?php

use Illuminate\Database\Migrations\Migration;
use Illuminate\Database\Schema\Blueprint;
use Illuminate\Support\Facades\Schema;

/**
 * Spec 009 (REQ-HIST-04): o mesmo registro de refeição enviado duas vezes pelo
 * dispositivo não pode virar dois eventos. Eventos sem agendamento (schedule_id
 * nulo) não conflitam, porque nulos são distintos em índices únicos.
 */
return new class extends Migration
{
    public function up(): void
    {
        Schema::table('feeding_events', function (Blueprint $table) {
            $table->unique(['device_id', 'schedule_id', 'executed_at'], 'feeding_events_report_unique');
        });
    }

    public function down(): void
    {
        Schema::table('feeding_events', function (Blueprint $table) {
            $table->dropUnique('feeding_events_report_unique');
        });
    }
};
