# Asset-Abnahme: Modern Pax, 16. November 2026

Der freigegebene erste Ausbau enthält zwei ausgearbeitete Kriegsschiffe, drei
Planetentypen sowie kompatible Arche, Station und Asteroiden. Modelle und Texturen
wurden lokal mit Blender 5.2.1 LTS und Python/NumPy erzeugt. Es wurden keine fremden
Modelle, Originaldateien von Pax Imperia, Bildquellen oder kostenpflichtigen
Provider verwendet. Die Provenienz lautet `LicenseRef-ProjectOriginal`; sie ist
eine Herkunftskennzeichnung für diese Projektquellen.

## Quellen und Nachweise

- Generatoren: [build_ships.py](../../Tools/blender/build_ships.py),
  [build_planets.py](../../Tools/blender/build_planets.py) und
  [pax_asset_common.py](../../Tools/blender/pax_asset_common.py).
- Bearbeitbare Quellen: `Tools/blender/source/<Asset>.blend`; Exporte:
  `Tools/blender/out/<Asset>.fbx`; Texturen: `Tools/blender/out/Textures`;
  betrachtete Vorschauen: `Tools/blender/out/Previews`.
- [Assetmanifest](../../Tools/blender/out/asset-manifest.json): tatsächliche
  Dreiecke, UVs, Materialslots, Maße, Quellen und SHA-256-Prüfsummen.
- [Produktionsprüfung](../../Tools/blender/out/production-validation.json),
  [unabhängige FBX-Prüfung](../../Tools/blender/out/fbx-validation.json) und
  [erneut geöffnete Blender-Quellen](../../Tools/blender/out/source-reopen-validation.json).
- [Unreal-Importbeleg](../../Saved/PaxImport/latest-success.json), aktuell
  `20261116T160601_b5faa339`: zehn Meshes und elf Texturen erfolgreich geprüft.
  Ausführliche Wiederholungsschritte stehen in
  [ASSET_PRODUCTION.md](../../Tools/blender/ASSET_PRODUCTION.md).

## Gemessene Geometrie

Die Tabelle zeigt Dreiecke aus den binären FBX-Dateien. Jedes Asset besitzt drei
explizite LODs. Die beiden Hero-Schiffe liegen mit LOD0 im vorgesehenen Bereich von
30.000–70.000 Dreiecken; die verbindliche Schiffsgrenze für LOD2 beträgt 5.000.

| Modell | FBX LOD0 | FBX LOD1 | FBX LOD2 | Unreal LOD2 |
|---|---:|---:|---:|---:|
| Korvette `CRV_Lance_01` | 41.964 | 10.496 | 2.036 | 2.036 |
| Kreuzer `CRL_Vigil_01` | 57.108 | 17.436 | 3.356 | 3.356 |
| Arche `ARK_01` | 13.364 | 6.836 | 2.052 | 2.052 |
| Fels-/Ozean-/Gasplanet, jeweils | 20.224 | 6.016 | 1.472 | 1.472 |
| Ringstation `STN_Ring_01` | 5.512 | 3.400 | 1.768 | 1.768 |
| Asteroiden `AST_01` bis `03`, jeweils | 1.280 | 320 | 80 | 80 |

Unreal importiert die Korvette mit 40.808/10.492/2.036 Dreiecken; dabei ist das
Entfernen degenerierter Flächen eingeschaltet. Die übrigen gemeldeten Unreal-Zahlen stimmen mit der Tabelle
überein. Die ursprünglichen Schiffs-LOD2 verletzten das Budget mit
14.512/20.162/12.036 Dreiecken; der
[Ausgangsnachweis](../../Tools/blender/baseline-budget-validation.json) bleibt erhalten.

Blender arbeitet in Metern, mit Bug entlang +X und +Z nach oben. Der FBX-Export
deklariert `UnitScaleFactor=100`. Die tatsächlichen Abmessungen betragen bei der
Korvette etwa 15,545 × 7,2 × 3,08 m und beim Kreuzer 22,445 × 10,7 × 5,405 m.
Fels-/Ozeanplanet haben 3 m, der Gasplanet 3,6 m Grundradius. Die Spielansicht
normalisiert die Darstellung anhand der importierten Bounds.

## Gemeinsame Oberflächen

Alle elf Texturen haben 2048 × 2048 Pixel. Die Schiffe verwenden eine gemeinsame
PBR-Gruppe: sRGB-BaseColor, lineare Tangenten-Normalmap und lineares ORM mit
R=Umgebungsverdeckung, G=Rauheit, B=Metall. Die Normalmaps verwenden OpenGL +Y;
Unreal invertiert beim Import den grünen Kanal. Planeten besitzen eigene
BaseColor-/ORM-Paare, eine gemeinsame feine Normalmap und eine separate Wolkenmaske.

UV0 ist vorhanden. Im Rumpfatlas wählt die untere V-Hälfte Graphit und die obere
Elfenbeinpanzerung. Die Texturfläche wird bewusst wiederverwendet; UV0 ist keine
eindeutige Lightmap-Abwicklung. Die Vertex-Farbe `Accent.R` markiert Fenster,
Antriebe und Erkennungsstreifen. Schiffe und Station haben zwei Materialslots,
Planeten/Asteroiden einen. Der Laufzeitcode weist den Fraktions-MID allen
Schiffsslots zu. Atmosphäre und bewegte Wolken entstehen als Unreal-Materialebenen.

## Prüfliste und Aussagegrenzen

- [x] Zehn FBX unabhängig geparst: genau LOD0/1/2, UVs, nichtleere Geometrie und
  Schiffs-LOD2 innerhalb des Budgets.
- [x] Alle zehn gespeicherten `.blend` erneut geöffnet; Messwerte und Prüfsummen
  bestätigt, keine negativen Skalierungen oder offenen Geometriemodifikatoren.
- [x] Elf PNGs auf 2048², CRC und Prüfsummen geprüft. Die erneute statische
  Abschlussprüfung fand keine Abweichung bei Quellen, Exporten oder Texturen.
- [x] Hero-/Draufsichten und entfernte Schiffssilhouetten betrachtet; die großen
  Rumpf-, Brücken- und Antriebsformen bleiben bei LOD2 erhalten. Fels-, Ozean- und
  Gasoberflächen wurden ebenfalls betrachtet und überarbeitet.
- [x] Importbeleg bestätigt drei Unreal-LODs, UV0 auf jeder Stufe und höchstens
  zwei Slots. Der aktuelle Importcode prüft Texturfarbraum, Maskenkompression und
  Normalmap-Konvention und übernimmt die gelieferten Normalen ausdrücklich.

Diese Nachweise decken Assetproduktion, Export und den protokollierten Import ab.
Ein Blender-Bild ersetzt keine Spielabnahme. Die betrachteten Laufzeitbilder,
Shader-/Integrationstests, der gepackte Windows-Build und der faire
Performancevergleich gehören zum Gesamtabnahmebericht. Sinkende Dreieckzahlen
allein belegen keinen FPS-Gewinn. LOD-Umschaltabstände und sichtbares Aufpoppen
müssen im tatsächlichen Spielprofil beurteilt werden. Android und echtes LAN
benötigen eigene Ergebnisse. Die Arche und die unterstützenden Umgebungsassets
bleiben bewusst einfacher ausgearbeitet als die beiden Hero-Schiffe.
