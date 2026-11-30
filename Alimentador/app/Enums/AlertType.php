<?php

namespace App\Enums;

/**
 * Tipos de alerta (os mesmos valores do enum do banco).
 */
enum AlertType: string
{
    case LowReservoir = 'low_reservoir';
    case HighTemperature = 'high_temperature';
    case HighHumidity = 'high_humidity';
    case DeviceOffline = 'device_offline';
    case FeedingFailed = 'feeding_failed';
}
