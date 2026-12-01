@echo off
rem Roda as migrations do back (Laravel)
cd /d "%~dp0Alimentador"
php artisan migrate --force
echo.
pause
