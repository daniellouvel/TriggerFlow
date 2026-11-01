@echo off
REM Editeur.bat - lance l'editeur TriggerFlow (pc-editor) et l'ouvre dans le navigateur.
REM Double-cliquer dessus. Fermer la fenetre noire arrete l'editeur.
REM Web Serial (connexion USB au boitier) demande Chrome ou Edge.

title TriggerFlow - Editeur
cd /d "%~dp0pc-editor"

REM Arrete un ancien serveur reste ouvert sur le port 5173 : il peut servir
REM une version perimee des fichiers (page blanche).
powershell -NoProfile -Command "Get-NetTCPConnection -LocalPort 5173 -State Listen -ErrorAction SilentlyContinue | ForEach-Object { Stop-Process -Id $_.OwningProcess -Force -ErrorAction SilentlyContinue }"

if not exist node_modules (
    echo Premiere utilisation : installation des dependances...
    call npm install || goto :erreur
)

echo.
echo Editeur TriggerFlow sur http://localhost:5173
echo Fermer cette fenetre pour arreter l'editeur.
echo.
call npx vite --force --open || goto :erreur
exit /b 0

:erreur
echo.
echo L'editeur n'a pas pu demarrer (voir le message ci-dessus).
pause
exit /b 1
