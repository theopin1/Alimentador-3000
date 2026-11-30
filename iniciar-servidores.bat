@echo off
rem Abre o back (Laravel) e o front (Vite) em duas janelas
start "Back - Laravel" cmd /k "cd /d "%~dp0Alimentador" && php artisan serve --host=0.0.0.0 --port=8000"
start "Front - Vite" cmd /k "cd /d "%~dp0Alimentador-Automatico-front" && npm run dev -- --host"
