@echo off
rem Libera a porta 8000 (Laravel) e 5173 (Vite) no Firewall do Windows
rem Clique com o botao direito e escolha "Executar como administrador"
netsh advfirewall firewall add rule name="Alimentador - Laravel 8000" dir=in action=allow protocol=TCP localport=8000
netsh advfirewall firewall add rule name="Alimentador - Vite 5173" dir=in action=allow protocol=TCP localport=5173
echo.
pause
