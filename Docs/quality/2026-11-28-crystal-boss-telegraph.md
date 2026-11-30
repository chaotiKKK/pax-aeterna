# Prismenwächter: lesbare Dreifachsalve

## Änderung

Der Prismenwächter kündigt seine Salve 36 Simulationsticks lang an (1,2 Sekunden bei 30 Hz). Beim Beginn friert die Simulation die Zielrichtung ein und der Boss hält während der Aufladung seine Position. Danach fliegen drei Geschosse mit der bestehenden Streuung; die Abklingzeit beginnt erst nach dem Abschuss. Spieler können aus dem angekündigten Korridor ausweichen.

Der Host repliziert Countdown und Zielrichtung im Gegnerzustand. Die Arena zeichnet drei orange, pulsierende Bahnen aus einem wiederverwendeten Instanzpool und spielt während der Aufladung die vorhandene Boss-Angriffsanimation. Die Darstellung fügt keine Actors pro Frame hinzu. Die Netzwerkregeln sind auf Version 4 angehoben; alle Peers erhalten dieselbe Zustandsrichtung und Simulation.

## Prüfung

- Portables Sector-Survival-Ziel: CMake Release gebaut; CTest 1/1 bestanden. Der enthaltene deterministische Lauf umfasst die 24-Wellen-Simulation mit Solo- und Koop-Probe.
- Unreal 5.8.3, `PaxAeternaEditor Win64 Development`: `Result: Succeeded`; geändert wurden Simulation, Netzzustand, Darstellung und native Testdateien.
- Frischer offscreen Automationslauf: 4 Success, 0 SuccessWithWarnings, 0 Failed, 0 NotRun. Enthält den Countdown-/Netztest, den Instanzpooltest für drei Warnstrahlen sowie Beam- und Arc-Regressionen.
- Keine sichtbare Fensterprobe; es wurde kein Fenster auf einem Monitor platziert.
- Meshy-Abfrage war nur lesend. Der aktuelle Kontostand war 5.881 Credits; dieser Slice hat keine Credits verbraucht. Die lokalen Systemmodelle bleiben durch Receipts unter `Assets/Generated/Meshy/20261127-system-assets/` dokumentiert.

## Nachweise

- Build: `Saved/QualityUpgrade/AAA-BossTell-20261128/PaxAeternaEditor-AAA-BossTell-final.log`
- Unreal-Automation: `Saved/Automation/AAA-BossTell-20261128/unreal/index.json` und `unreal.log`
- Portable-Suite: `Saved/Automation/AAA-BossTell-20261128/portable/Testing/Temporary/LastTest.log`

Dies ist ein getesteter Entwicklungsstand, kein Windows-/Android-Release. Nicht eingecheckt und nicht veröffentlicht.
