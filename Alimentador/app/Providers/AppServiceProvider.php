<?php

namespace App\Providers;

use Illuminate\Cache\RateLimiting\Limit;
use Illuminate\Http\Request;
use Illuminate\Support\Facades\RateLimiter;
use Illuminate\Support\ServiceProvider;

class AppServiceProvider extends ServiceProvider
{
    public function register(): void {}

    public function boot(): void
    {

        RateLimiter::for('api', function (Request $request) {
            return Limit::perMinute(120)->by($request->user()?->id ?: $request->ip());
        });

        // Spec 005 (REQ-PAIR-02): tentativas de pareamento por usuário.
        RateLimiter::for('pairing', function (Request $request) {
            return Limit::perMinute((int) config('alimentador.pairing_attempts_per_minute'))
                ->by('pairing:'.($request->user()?->id ?: $request->ip()));
        });
    }
}
