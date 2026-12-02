<?php

namespace App\Models\Concerns;

use Illuminate\Database\Eloquent\Builder;
use Illuminate\Support\Carbon;

/**
 * Spec 005 (REQ-PAIR-04): registros de um dispositivo a partir do pareamento atual,
 * para o novo dono não ver o que pertence ao dono anterior.
 */
trait BelongsToCurrentPairing
{
    public function scopeSince(Builder $query, ?Carbon $pairedAt): Builder
    {
        return $pairedAt === null
            ? $query
            : $query->where($query->qualifyColumn('created_at'), '>=', $pairedAt);
    }
}
