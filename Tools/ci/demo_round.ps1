# Pax Aeterna - Zuschauer-Demo: komplette Runde automatisch abspielen.
#
# Startet den Editor mit der Pax-Demo-Map, baut die Runde auf und schaltet die
# Kamera auf die Battle-Cam (Tempo 0,25x). Der Zuschauer sieht von Anfang an zu:
# Planung -> Gefecht -> Ergebnis -> naechster Zyklus.
#
# Aufruf:
#   powershell -ExecutionPolicy Bypass -File F:\PaxAeterna\Tools\ci\demo_round.ps1
#
# Stoppen: Ctrl+C oder Editor schliessen.

$ErrorActionPreference = 'Stop'

$Editor = 'C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe'
$Project = 'F:\PaxAeterna\PaxAeterna.uproject'
$Map = '/Game/Pax/Demo/DemoRound'

# Demo-Map existiert evtl. noch nicht -> Editor startet mit Default-Map.
# Der Actor APaxDemoRoundActor baut die Runde unabhaengig von der Map.
& $Editor $Project $Map -windowed -ResX=1600 -ResY=900 -NOSPLASH -NOSTOPMESSAGES

if ($LASTEXITCODE -ne 0) {
    Write-Host "Editor mit Code $LASTEXITCODE beendet."
    exit $LASTEXITCODE
}
exit 0