<?php

namespace App\Enums;

/**
 * Situação de uma alimentação (spec 004).
 */
enum FeedingEventStatus: string
{
    /** Comando criado, aguardando o dispositivo. */
    case Pending = 'pending';

    case Success = 'success';

    case Failed = 'failed';

    /** O dispositivo não respondeu dentro do prazo. */
    case Timeout = 'timeout';
}
