# Assetpipeline und Wiederherstellung

Diese Anleitung beschreibt den lokalen Blender-/Unreal-Ausbau vom 16.11.2026.
Die Quellen liegen unter `Tools/blender`, die bearbeitbaren Szenen unter
`Tools/blender/source`, FBX und Texturen unter `Tools/blender/out`. Das
`asset-manifest.json` dokumentiert die erzeugten Dateien und ihre Hashes.

## Sicher neu aufbauen

Nur einen Import-, Editor-, Build- oder Paketlauf gleichzeitig für dieses
Projekt ausführen. Vorher aktive Prozesse und freien Speicher prüfen; einen
laufenden fremden Editor nicht beenden. Die Pipeline verwendet Unreal 5.8.3.

`Tools/unreal/Import/prepare_quality_content.py` ist der gemeinsame Einstieg:

1. Alle FBX-/PNG-Quellen prüfen, anschließend isoliert importieren und validieren.
2. Bestehende Meshes sichern, geprüfte Daten übernehmen und den Rollback prüfen.
3. Alle sieben Materialien zuerst unter einem neuen
   `/Game/PaxShaderValidation/Run_...` erstellen und kompilieren.
4. Danach die Produktionsmaterialien unter `/Game/Pax/Materials` mit eigenen
   Graphsicherungen neu aufbauen. Abschließend den normalen Karteneinstieg prüfen.

Für reine Materialänderungen kann `PAX_REUSE_VALIDATED_IMPORT=1` gesetzt werden.
Dann muss ein erfolgreicher Importbeleg vorliegen; jede Quelldatei muss weiterhin
denselben SHA256 besitzen und jedes importierte Asset existieren. Eine geänderte
Blender-Quelle benötigt einen vollständigen Importlauf ohne diese Variable.

Beispiel für einen Materiallauf, nachdem die Prozess-/Speicherprüfung erfolgt ist:

```powershell
$env:PAX_REUSE_VALIDATED_IMPORT = '1'
try {
    & 'C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe' `
      'F:\PaxAeterna\PaxAeterna.uproject' `
      '-ExecutePythonScript=F:/PaxAeterna/Tools/unreal/Import/prepare_quality_content.py' `
      '-abslog=F:/PaxAeterna/Saved/QualityUpgrade/import-validation/manual-rebuild.log' `
      -unattended -nosplash -nop4 -nosound -RenderOffscreen
}
finally {
    Remove-Item Env:PAX_REUSE_VALIDATED_IMPORT -ErrorAction SilentlyContinue
}
```

Für die Shaderabnahme kein `-nullrhi` verwenden. Im frischen Protokoll müssen
zwei erfolgreiche Gruppen mit je sieben Materialien und abschließend
`[PaxQualityContent] SUCCESS` stehen. Ein Prozess-Exitcode allein ersetzt diese
Prüfung nicht. Skript- oder Shaderfehler dürfen nicht übergangen werden.

## Verträge und Nachweise

- Jedes Mesh besitzt drei LODs, Geometrie und UV0. Schiff-LOD2 darf höchstens
  5.000 Dreiecke enthalten; die tatsächlichen Unreal-Zahlen stehen im Importbeleg.
- Texturen sind 2048×2048. BaseColor ist sRGB; ORM ist linear mit R=AO,
  G=Rauheit und B=Metall. Die OpenGL-Normalmaps werden beim Import auf dem grünen
  Kanal umgekehrt. Die R-Vertexfarbe steuert die Fraktionsakzente.
- Gewichtet erzeugte Normalen werden importiert, Tangenten mit MikkTSpace
  berechnet. Die tatsächlich importierten Einstellungen wurden separat geprüft.
- Texturen werden unter unveränderlichen Hash-Pfaden gespeichert. Der atomar
  veröffentlichte Beleg `Saved/PaxImport/latest-success.json` bestimmt die vom
  Materialgenerator verwendeten Versionen.
- Der Generator entfernt alte Materialknoten über eine unabhängige Liste und
  verlangt anschließend eine leere Graphsammlung. Doppelte Parameternamen oder
  Kompilierfehler brechen den Aufbau ab. Die verkürzte native Unreal-Pinbenennung
  wird bei jeder Verbindung am tatsächlichen Knoten geprüft.

`verify_failed_import.py` prüft in Unreal fehlende und defekte FBX-Eingaben.
Dabei bleiben die kanonischen Inhaltsdateien bytegleich. Der zusätzliche
`verify_collision_rollback.py` injiziert einen Fehler an einer isolierten
Schiffskopie und prüft die Wiederherstellung von Mesh, UVs, Materialien und
zusätzlicher Nicht-Box-Kollision. Die Nachweise werden unter `Saved/PaxImport`
abgelegt. Portable Regressionen laufen mit:

```powershell
python -m unittest discover -s F:\PaxAeterna\Tools\tests -v
```

## Wiederherstellung und Grenzen

Die Mesh-Übernahme besitzt einen automatischen Rollback für berührte Assets.
Kollisionsdaten werden als Struktur in den eigenen BodySetup kopiert; ein
BodySetup eines anderen Assets wird nicht zugewiesen. Sicherungen liegen unter
`/Game/PaxImportBackups/<Lauf-ID>`.

Materialgraphen erhalten vor jeder Änderung Sicherungen unter
`/Game/PaxMaterialBackups/<Lauf-ID>`. Dafür gibt es keine automatische vollständige
Rücknahme über alle sieben Materialien. Bei einem Fehler den kanonischen Lauf
stoppen und den passenden gesicherten Stand bewusst wiederherstellen. Die
vorgeschaltete Staging-Kompilierung ist deshalb Teil des verbindlichen Ablaufs.

Der Ausgangsstand ist unter `Saved/Backups/2026-11-16-upgrade-baseline` erhalten:
`tracked-fd89527.zip` enthält versionierte Quellen, `Content` die separat
gesicherten Assets und `content-hashes.json` deren Prüfsummen. **Content ist in
diesem Projekt von Git ausgeschlossen.** Eine Git-Rücknahme allein stellt die
Assetdateien daher nicht wieder her. Eine Inhaltskopie nur bei geschlossenem
Editor zurückspielen und zuvor den aktuellen Stand separat erhalten.

Staging, Sicherungen und ältere Texturversionen werden absichtlich behalten.
Sie nicht ohne Prüfung ihrer Verweise als vermeintlichen Cache entfernen.

Unscharfe Editor-Captures können von noch kompilierenden Texturen oder nicht
residenten Mips stammen. Vor der Bildprüfung müssen Assetkompilierung,
Textur-Vorladen und Renderbefehle abgeschlossen sein. Für Fraktionsfarben kann
`diagnose_ship_colors.py` MeshDescription-/Render-Vertexfarben und tatsächliche
Materialinstanzwerte getrennt protokollieren; mit
`PAX_SHIP_DIAGNOSTIC_MODE=mids` entfällt der erneute FBX-Export.

Ein erfolgreicher Import und Shaderlauf beweist weder eine bestimmte Bildrate
noch einen getesteten Paket-Build. Performance, Windows-Spieltest, Android und
LAN besitzen jeweils eigene Prüfergebnisse.
