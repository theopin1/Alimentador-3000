<?php

namespace App\Services;

use App\Exceptions\TooManyLoginAttemptsException;
use App\Models\User;
use Illuminate\Support\Facades\Hash;
use Illuminate\Support\Facades\Log;
use Illuminate\Support\Facades\RateLimiter;
use Illuminate\Support\Str;
use Illuminate\Validation\ValidationException;

final class AuthService
{
    /** REQ-AUTH-01: e-mail sem espaços em volta e em minúsculas. */
    public static function normalizeEmail(string $email): string
    {
        return Str::lower(trim($email));
    }

    public function register(array $data): array
    {
        $user = User::create([
            'name' => $data['name'],
            'email' => self::normalizeEmail($data['email']),
            'password' => Hash::make($data['password']),
        ]);

        Log::info('Novo usuário registrado.', [
            'user_id' => $user->id,
        ]);

        return [
            'user' => $user,
            'token' => $this->issueToken($user),
        ];
    }

    /**
     * @throws TooManyLoginAttemptsException depois de 5 senhas erradas no minuto (REQ-AUTH-02)
     * @throws ValidationException com credenciais erradas
     */
    public function login(array $credentials, string $ip): array
    {
        $email = self::normalizeEmail($credentials['email']);
        $emailHash = hash('sha256', $email);

        // REQ-AUTH-02: por e-mail + IP, para ninguém conseguir bloquear a conta de outra pessoa (Q2).
        $throttleKey = 'login:'.$emailHash.'|'.$ip;
        $maxAttempts = (int) config('alimentador.login_attempts_per_minute');
        if (RateLimiter::tooManyAttempts($throttleKey, $maxAttempts)) {
            throw new TooManyLoginAttemptsException(RateLimiter::availableIn($throttleKey));
        }

        // Contas antigas podem ter maiúsculas gravadas; compara em minúsculas e fica com a mais antiga (Q4).
        $user = User::whereRaw('LOWER(email) = ?', [$email])->orderBy('id')->first();

        if (! $user || ! Hash::check($credentials['password'], $user->password)) {
            RateLimiter::hit($throttleKey, 60);
            Log::warning('Tentativa de login com credenciais inválidas.', [
                'email_sha256' => $emailHash,   // Q5: sem o e-mail em texto no log
                'ip' => $ip,
            ]);

            throw ValidationException::withMessages([
                'email' => ['As credenciais informadas estão incorretas.'],
            ]);
        }

        RateLimiter::clear($throttleKey);   // REQ-AUTH-03

        Log::info('Login realizado.', [
            'user_id' => $user->id,
        ]);

        return [
            'user' => $user,
            'token' => $this->issueToken($user),
        ];
    }

    public function logout(User $user): void
    {
        $token = $user->currentAccessToken();
        $token->delete();

        Log::info('Logout realizado.', [
            'user_id' => $user->id,
        ]);
    }

    /** REQ-AUTH-04: todo token novo expira (padrão 30 dias). */
    private function issueToken(User $user): string
    {
        return $user->createToken(
            'auth-token',
            ['*'],
            now()->addDays((int) config('alimentador.user_token_days')),
        )->plainTextToken;
    }
}
