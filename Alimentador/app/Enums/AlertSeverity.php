<?php

namespace App\Enums;

/**
 * Severidade de um alerta (os mesmos valores do enum do banco).
 */
enum AlertSeverity: string
{
    case Info = 'info';
    case Warning = 'warning';
    case Critical = 'critical';
}
