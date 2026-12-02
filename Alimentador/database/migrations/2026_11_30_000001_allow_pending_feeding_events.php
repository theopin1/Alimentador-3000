<?php

use Illuminate\Database\Migrations\Migration;
use Illuminate\Database\Schema\Blueprint;
use Illuminate\Support\Facades\DB;
use Illuminate\Support\Facades\Schema;

/**
 * Spec 004: comandos manuais ficam pendentes até o dispositivo executar.
 * O status deixa de ser enum do banco (validado pelo Enum App\Enums\FeedingEventStatus)
 * e executed_at passa a aceitar nulo.
 */
return new class extends Migration
{
    public function up(): void
    {
        // No PostgreSQL, o enum do Laravel é um varchar com CHECK; o change() não remove o CHECK.
        if (DB::getDriverName() === 'pgsql') {
            DB::statement('ALTER TABLE feeding_events DROP CONSTRAINT IF EXISTS feeding_events_status_check');
        }

        Schema::table('feeding_events', function (Blueprint $table) {
            $table->string('status', 20)->default('pending')->change();
            $table->timestamp('executed_at')->nullable()->change();
            $table->index(['device_id', 'status']);
        });
    }

    public function down(): void
    {
        // Dados que não cabem no formato antigo.
        DB::table('feeding_events')->where('status', 'pending')->update(['status' => 'timeout']);
        DB::table('feeding_events')->whereNull('executed_at')->update(['executed_at' => DB::raw('created_at')]);

        Schema::table('feeding_events', function (Blueprint $table) {
            $table->dropIndex(['device_id', 'status']);
        });

        // O Laravel gera SQL inválido ao voltar para enum no PostgreSQL; faz à mão.
        if (DB::getDriverName() === 'pgsql') {
            DB::statement("ALTER TABLE feeding_events ALTER COLUMN status TYPE varchar(255), ALTER COLUMN status SET DEFAULT 'success', ALTER COLUMN executed_at SET NOT NULL");
            DB::statement("ALTER TABLE feeding_events ADD CONSTRAINT feeding_events_status_check CHECK (status IN ('success', 'failed', 'timeout'))");

            return;
        }

        Schema::table('feeding_events', function (Blueprint $table) {
            $table->enum('status', ['success', 'failed', 'timeout'])->default('success')->change();
            $table->timestamp('executed_at')->nullable(false)->change();
        });
    }
};
