<?php

namespace App\Exceptions;

use Symfony\Component\HttpKernel\Exception\ConflictHttpException;

/**
 * O resultado chegou para um comando que já foi concluído ou expirou (spec 004, AC-FEED-13).
 */
final class CommandNotPendingException extends ConflictHttpException
{
    public function __construct()
    {
        parent::__construct('Este comando não está mais pendente.');
    }
}
