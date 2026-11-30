# Gebäude

> Automatisch erzeugt aus `data/buildings.json`. Nicht direkt bearbeiten – `node tools/generate-docs.mjs` ausführen.

Die Stufe ist reiner Preisfaktor (Raster aus `data/balance.json`) und sagt nichts über die Stufe der benötigten Forschung aus. Die Wirkung `forschung` ist in **FP pro Minute** angegeben. Wirkungen stehen als Zahlen in `stats`; jedes Gebäude trägt seine Werte einmal bei, verschiedene Gebäude addieren sich.

## Planetengebäude – 86 Bauten

| Stufe | Gebäude | Rasse | Baukosten | Unterhalt | Wirkung | Tech-Voraussetzung |
|---:|---|---|---:|---:|---|---|
| 1 | **Abwehrbatterie** | — | 100 | 1 | Orbitalabwehr 20 | Kohärenzlaser |
| 1 | **Fabrikhalle** | — | 100 | 1 | Produktion 8 | Manufaktur |
| 1 | **Hydroponikfarm** | — | 100 | 1 | Nahrung 6 | Lebenserhaltung |
| 1 | **Genlabor** | — | 100 | 1 | Bevölkerungswachstum +15 % · bewohnbare Planetklasse 4 | Genetische Anpassung |
| 1 | **Marktplatz** | — | 100 | 1 | Credits 8 | Tauschhandel |
| 1 | **Garnison** | — | 100 | 1 | Bodentruppen 10 | Truppenausbildung |
| 1 | **Fissionskraftwerk** | — | 100 | 1 | Energie 20 | Fissionsspaltreaktor |
| 1 | **Forschungslabor** | — | 100 | 1 | Forschungspunkte 10 | Kolonialverwaltung |
| 1 | **Lagerhalle** | — | 100 | 1 | Lagerkapazität 500 | Frachtraum |
| 1 | **Krankenstation** | — | 100 | 1 | Bevölkerungswachstum +5 % | Erste Hilfe |
| 1 | **Tagebaumine** | — | 100 | 1 | Erz 6 | Tagebau |
| 1 | **Ordnungsamt** | — | 100 | 1 | Unruhe -10 % | Provinzverwaltung |
| 1 | **Raffinerie** | — | 100 | 1 | Erzveredelung +15 % | Stahllegierung |
| 1 | **Rechenzentrum** | — | 100 | 1 | Forschung +10 % · Produktionsbonus +5 % | Expertensysteme |
| 1 | **Geheimdienstzentrale** | — | 100 | 1 | Agenten 1 · Aufklärung +10 % | Spionagenetz |
| 1 | **Terraforming-Station** | — | 100 | 1 | Klimastufen 1 | Atmosphärenanalyse |
| 1 | **Unterhaltungszentrum** | — | 100 | 1 | Moral +8 % | Kolonialverwaltung |
| 1 | **Kolonialamt** | — | 100 | 1 | Verwaltungskapazität 1 | Kolonialverwaltung |
| 1 | **Planetare Werft** | — | 100 | 1 | max. Rumpfgröße (Slots) 4 | Korvettenrumpf |
| 1 | **Wohnblock** | — | 100 | 1 | Wohnraum 2 | Lebenserhaltung |
| 2 | **Laserbunker** | — | 250 | 3 | Orbitalabwehr 55 | Freie-Elektronen-Laser |
| 2 | **Industriekomplex** | — | 250 | 3 | Produktion 20 | Fließband |
| 2 | **Agrarkomplex** | — | 250 | 3 | Nahrung 14 | Wasseraufbereitung |
| 2 | **Klonbank** | — | 250 | 3 | Bevölkerungswachstum +35 % · Moral -8 % | Klonbevölkerung |
| 2 | **Handelszentrum** | — | 250 | 3 | Credits 22 | Währung |
| 2 | **Militärbasis** | — | 250 | 3 | Bodentruppen 30 · Verteidigung +10 % | Planetare Verteidigung |
| 2 | **Fusionskraftwerk** | — | 250 | 3 | Energie 60 | Fusionsreaktor |
| 2 | **Kristallgarten** | kristallin | 250 | 3 | Nahrung 30 · Klimastufen 1 | Biosphären-Impfung |
| 2 | **Forschungszentrum** | — | 250 | 3 | Forschungspunkte 25 | Expertensysteme |
| 2 | **Umschlaglager** | — | 250 | 3 | Lagerkapazität 1500 | Containersystem |
| 2 | **Krankenhaus** | — | 250 | 3 | Bevölkerungswachstum +12 % · Seuchenrisiko +10 % | Krankenhauswesen |
| 2 | **Tiefenmine** | — | 250 | 3 | Erz 14 | Tiefenbergbau |
| 2 | **Brutkammer** | organisch | 250 | 3 | Bevölkerungswachstum +20 % · Moral -3 % | Kryoschlaf |
| 2 | **Überwachungsnetz** | — | 250 | 3 | Unruhe -25 % · Moral -5 % | Propaganda |
| 2 | **Schmelzkomplex** | — | 250 | 3 | Erzveredelung +35 % | Keramik |
| 2 | **Quantenrechner** | — | 250 | 3 | Forschung +25 % · Bauzeit +10 % | Neuronale Netze |
| 2 | **Sabotageschule** | — | 250 | 3 | Agenten 2 · Sabotage | Sabotage |
| 2 | **Garnison** | terran | 250 | 3 | Bodentruppen 25 · Moral +4 % | Planetare Verteidigung |
| 2 | **Atmosphärenprozessor** | — | 250 | 3 | Klimastufen 1 | Treibhausgase |
| 2 | **Holodeck-Komplex** | — | 250 | 3 | Moral +18 % · Unruhe -10 % | Expertensysteme |
| 2 | **Provinzregierung** | — | 250 | 3 | Verwaltungskapazität 2 · Unruhe -5 % | Provinzverwaltung |
| 2 | **Wohnviertel** | — | 250 | 3 | Wohnraum 5 · Moral +5 % | Wasseraufbereitung |
| 3 | **Raketensilo** | — | 600 | 6 | Orbitalabwehr 110 | Fusions-Torpedo |
| 3 | **Roboterwerk** | — | 600 | 6 | Produktion 42 · Arbeiterbedarf +10 % | Robotik |
| 3 | **Klimahausfarm** | — | 600 | 6 | Nahrung 28 | Atmosphärenanalyse |
| 3 | **Börse** | — | 600 | 6 | Credits 50 · Forschungsetat +5 % | Börse |
| 3 | **Landungsakademie** | — | 600 | 6 | Bodentruppen 60 · Invasionsverluste +15 % | Landungstruppen |
| 3 | **Antimateriekraftwerk** | — | 600 | 6 | Energie 150 | Antimaterie-Reaktor |
| 3 | **Akademie** | — | 600 | 6 | Forschungspunkte 50 · Bauzeit +10 % | Neuronale Netze |
| 3 | **Orbitalaufzug-Terminal** | — | 600 | 6 | Lagerkapazität 4000 · Handel +10 % | Orbitalaufzug |
| 3 | **Regenerationsklinik** | — | 600 | 6 | Bevölkerungswachstum +25 % · Heilung (Runden) 1 | Regeneration |
| 3 | **Automatisierte Grube** | — | 600 | 6 | Erz 30 · Arbeiterbedarf +8 % | Automatisierter Abbau |
| 3 | **Nährschleimbecken** | organisch | 600 | 6 | Nahrung 40 | Treibhausgase |
| 3 | **Supraleitergießerei** | — | 600 | 6 | Erzveredelung +60 % · Handel +5 % | Supraleiter |
| 3 | **Planetarer Schildgenerator** | — | 600 | 6 | planetarer Schild +25 % | Planetarer Schild I |
| 3 | **Ingenieursakademie** | terran | 600 | 6 | Forschungspunkte 40 | Fließband |
| 3 | **Serienwerft** | terran | 600 | 6 | Produktion 50 | Werftstandorte |
| 3 | **Biosphärenkuppel** | — | 600 | 6 | Klimastufen 1 · Bevölkerungswachstum +5 % | Biosphären-Impfung |
| 3 | **Autonomes Verwaltungsnetz** | — | 600 | 6 | Verwaltungskapazität 4 · Unterhalt +15 % | Autonome Verwaltung |
| 3 | **Planetare Großwerft** | — | 600 | 6 | max. Rumpfgröße (Slots) 8 | Zerstörerrumpf |
| 3 | **Arkologie I** | — | 600 | 6 | Wohnraum 12 · autark | Habitattechnik |
| 4 | **Ionenkanone** | — | 1.400 | 12 | Orbitalabwehr 190 · Systemausfallchance +5 % | Ionenstrahler |
| 4 | **Nanofabrik** | — | 1.400 | 12 | Produktion 80 | Nanofabrikation |
| 4 | **Genfarm** | — | 1.400 | 12 | Nahrung 50 | Biosphären-Impfung |
| 4 | **Interstellarer Handelshub** | — | 1.400 | 12 | Credits 110 · Handelsrouten 1 | Wirtschaftsprognose |
| 4 | **Planetare Festung** | — | 1.400 | 12 | Bodentruppen 120 · Schutz gegen Orbitalfeuer +30 % | Orbitalbombardement-Doktrin |
| 4 | **Singularitätskraftwerk** | — | 1.400 | 12 | Energie 320 | Singularitätsreaktor |
| 4 | **Quanteninstitut** | — | 1.400 | 12 | Forschungspunkte 95 | Bewusste KI |
| 4 | **Plasma-Schürfanlage** | — | 1.400 | 12 | Erz 55 | Plasma-Bohrer |
| 4 | **Herzbaum** | organisch | 1.400 | 12 | Heilung (Runden) 1 · Bevölkerungswachstum +10 % | Regeneration |
| 4 | **Neutroniumschmiede** | — | 1.400 | 12 | Erzveredelung +100 % | Neutroniumlegierung |
| 4 | **Schildkuppel** | — | 1.400 | 12 | planetarer Schild +50 % | Planetarer Schild II |
| 4 | **Gaia-Kern** | — | 1.400 | 12 | Klimastufen 2 · keine Habitatkosten | Gaia-Formung |
| 4 | **KI-Präfektur** | — | 1.400 | 12 | Verwaltungskapazität 7 · Korruption -100 % | KI-Regierung |
| 4 | **Arkologie II** | — | 1.400 | 12 | Wohnraum 24 · Moral +10 % | Genetische Anpassung |
| 5 | **Gravitonbatterie** | — | 3.200 | 25 | Orbitalabwehr 300 · Schilddurchdringung +100 % | Graviton-Impulsor |
| 5 | **Replikatorwerk** | — | 3.200 | 25 | Produktion 150 · Selbstreparatur | Replikatoren |
| 5 | **Autarke Nahrungsfabrik** | — | 3.200 | 25 | Nahrung 85 · klimaunabhängig | Vollterraforming |
| 5 | **Nullpunktkraftwerk** | — | 3.200 | 25 | Energie 600 · kein Brennstoffbedarf | Nullpunktfeld-Generator |
| 5 | **Hyperintelligenz-Labor** | — | 3.200 | 25 | Forschungspunkte 180 | Hyperintelligenz |
| 5 | **Kernbohrung** | — | 3.200 | 25 | Erz 90 · unerschöpflich | Kernbohrung |
| 5 | **Kontinentalschild** | — | 3.200 | 25 | planetarer Schild +75 % | Planetarer Schild III |
| 5 | **Habitat-Ring** | — | 3.200 | 25 | Wohnraum 45 · keine Umweltkosten | Klonbevölkerung |
| 6 | **Materiedrucker** | — | 7.500 | 55 | Produktion 260 | Materiedruck |
| 6 | **Molekularer Extraktor** | — | 7.500 | 55 | Erz 140 · kein Abraum | Molekularer Abbau |
| 6 | **Planetarer Nullschild** | — | 7.500 | 55 | planetarer Schild +95 % · reflektiert Orbitalfeuer | Planetarer Nullschild |

## Orbitalgebäude – 36 Bauten

| Stufe | Gebäude | Rasse | Baukosten | Unterhalt | Wirkung | Tech-Voraussetzung |
|---:|---|---|---:|---:|---|---|
| 1 | **Asteroiden-Extraktor** | — | 100 | 1 | Erz 30 | Asteroidenbergbau |
| 1 | **Reparaturdock** | — | 100 | 1 | Reparatur je Runde 20 | Modulbauweise |
| 1 | **Forschungssatellit** | — | 100 | 1 | Forschungspunkte 8 · Sichtweite 1 | Subraumsonde |
| 1 | **Orbitalhabitat** | — | 100 | 1 | Wohnraum 6 | Habitattechnik |
| 1 | **Raumhafen** | — | 100 | 1 | Dockplätze 1 · Handel +10 % | Frachtraum |
| 1 | **Handelsstation** | — | 100 | 1 | Credits 20 | Währung |
| 1 | **Verteidigungsplattform** | — | 100 | 1 | Orbitalabwehr 40 | Gaslaser |
| 1 | **Schildsatellit** | — | 100 | 1 | Systemschild +15 % | Frequenzmodulation |
| 1 | **Sensorphalanx** | — | 100 | 1 | Sichtweite 2 | Tachyon-Scanner |
| 1 | **Raumstation** | — | 100 | 1 | Forschungspunkte 10 · Dockplätze 1 | Fregattenrumpf |
| 1 | **Treibstoffdepot** | — | 100 | 1 | Versorgungsreichweite 1 | Fusionsreaktor |
| 1 | **Orbitalwerft** | — | 100 | 1 | max. Rumpfgröße (Slots) 6 | Korvettenrumpf |
| 2 | **Schürfring** | — | 250 | 3 | Erz 80 | Plasma-Bohrer |
| 2 | **Wartungsring** | — | 250 | 3 | Reparatur je Runde 50 · Hüllenregeneration +3 % | Autonome Reparaturdrohnen |
| 2 | **Orbitalinstitut** | — | 250 | 3 | Forschungspunkte 30 · Projektkosten +5 % | Neuronale Netze |
| 2 | **Wohnring** | — | 250 | 3 | Wohnraum 18 | Kryoschlaf |
| 2 | **Umschlagstation** | — | 250 | 3 | Dockplätze 3 · Handel +20 % | Containersystem |
| 2 | **Freihafen** | — | 250 | 3 | Credits 55 · Handelsrouten 1 | Interstellarer Handel |
| 2 | **Waffenplattform** | — | 250 | 3 | Orbitalabwehr 90 | Röntgenlaser |
| 2 | **Schildgürtel** | — | 250 | 3 | Systemschild +35 % | Absorptionsschild |
| 2 | **Tiefraumscanner** | — | 250 | 3 | Sichtweite 4 · Sprungerkennung | Gravitationsdetektor |
| 2 | **Orbitalstation** | — | 250 | 3 | Forschungspunkte 25 · Dockplätze 2 | Kreuzerrumpf |
| 2 | **Antimaterietank** | — | 250 | 3 | Versorgungsreichweite 2 · Sprungladung +20 % | Antimaterie-Reaktor |
| 2 | **Großwerft** | — | 250 | 3 | max. Rumpfgröße (Slots) 9 · Baukosten +10 % | Zerstörerrumpf |
| 3 | **O'Neill-Zylinder** | — | 600 | 6 | Wohnraum 40 · eigene Biosphäre | Klonbevölkerung |
| 3 | **Massetreiber-Terminal** | — | 600 | 6 | Versorgungsreichweite 1 · Frachtkosten +15 % | Massetreiber-Katapult |
| 3 | **Orbitalfort** | — | 600 | 6 | Orbitalabwehr 180 · Ziele je Schuss 3 | Fusionsplasmakanone |
| 3 | **Planetarer Schutzring** | — | 600 | 6 | Systemschild +60 % · planetarer Schild +20 % | Quantenschild |
| 3 | **Omnisensor-Array** | — | 600 | 6 | Sichtweite 8 · ignoriert Tarnung | Präkognitiver Scanner |
| 3 | **Sternenbasis** | — | 600 | 6 | Forschungspunkte 50 · Dockplätze 4 · Verteidigung +20 % | Schlachtschiffrumpf |
| 3 | **Titanwerft** | — | 600 | 6 | max. Rumpfgröße (Slots) 16 | Schwerer Kreuzer |
| 3 | **Resonanzhalle** | kristallin | 600 | 6 | Forschungspunkte 40 | Hyperfunk |
| 4 | **Sternenfestung** | — | 1.400 | 12 | Orbitalabwehr 350 · Schilddurchdringung +100 % | Graviton-Impulsor |
| 4 | **Tiefraumbasis** | — | 1.400 | 12 | Forschungspunkte 90 · Dockplätze 6 · Versorgungsreichweite 1 | Leviathanrumpf |
| 4 | **Superschiff-Dock** | — | 1.400 | 12 | max. Rumpfgröße (Slots) 40 · Schiffe je Werftslot 1 | Dreadnought-Rumpf |
| 4 | **Schilddom** | kristallin | 1.400 | 12 | planetarer Schild +50 % | Planetarer Schild I |

## Systemgebäude – 25 Bauten

| Stufe | Gebäude | Rasse | Baukosten | Unterhalt | Wirkung | Tech-Voraussetzung |
|---:|---|---|---:|---:|---|---|
| 1 | **Asteroidengürtel-Minen** | — | 100 | 1 | Erz 50 | Asteroidenbergbau |
| 1 | **Sonnenkollektor-Array** | — | 100 | 1 | Energie 120 | Fusionsreaktor |
| 1 | **Systemobservatorium** | — | 100 | 1 | Forschungspunkte 40 · Sichtweite 2 | Quantenradar |
| 1 | **Handelsknoten** | — | 100 | 1 | Credits 40 | Interstellarer Handel |
| 1 | **Warp-Bojen-Kette** | — | 100 | 1 | Sichtweite 1 | Hyperfunk |
| 1 | **Systemkommando** | — | 100 | 1 | Flottenkapazität 1 | Provinzverwaltung |
| 1 | **Nachschubdepot** | — | 100 | 1 | Versorgungsreichweite 1 | Nachschubkette |
| 1 | **Aufklärungsnetz** | — | 100 | 1 | Sichtweite 1 · Agenten 1 | Spionagenetz |
| 1 | **Systempatrouille** | — | 100 | 1 | Systemverteidigung 50 | Planetare Verteidigung |
| 2 | **Gasriesen-Skimmer** | — | 250 | 3 | Treibstoff 60 | Automatisierter Abbau |
| 2 | **Sprunghafen** | — | 250 | 3 | Credits 100 · Handelsrouten 1 | Börse |
| 2 | **Subraumrelais-Netz** | — | 250 | 3 | Initiative +20 % · Echtzeitkommunikation | Quantenverschränkung |
| 2 | **Flottenhauptquartier** | — | 250 | 3 | Flottenkapazität 2 · Initiative +10 % | Hyperfunk |
| 2 | **Versorgungsring** | — | 250 | 3 | Versorgungsreichweite 2 · Reparatur im Feld | Orbitalaufzug |
| 2 | **Schwarzmarkt** | — | 250 | 3 | Credits 30 · Spionagekapazität 1 | Interstellarer Handel |
| 2 | **Verteidigungsnetz** | — | 250 | 3 | Systemverteidigung 150 · koordinierte Schiffe 4 | Subraumsonde |
| 3 | **Kometenfänger** | — | 600 | 6 | Wasser 80 | Plasma-Bohrer |
| 3 | **Admiralität** | — | 600 | 6 | Flottenkapazität 3 · Initiative +20 % | Neuronale Netze |
| 3 | **Materietransmitter-Netz** | — | 600 | 6 | Materietransmitter | Materietransmitter |
| 3 | **Sternenfestungsring** | — | 600 | 6 | Systemverteidigung 400 · Verlangsamung 1 | Schlachtschiffrumpf |
| 5 | **Systemwerft** | — | 3.200 | 25 | Werftleistung +20 % | Schwerer Kreuzer |
| 6 | **Sprungtor** | — | 7.500 | 55 | Sprungtore baubar | Sprungtor-Technik |
| 6 | **Mobilwerft** | — | 7.500 | 55 | Werft im Feld · Reparatur je Runde 30 | Leviathanrumpf |
| 7 | **Dyson-Ring** | — | 18.000 | 120 | Energie 1500 · versorgt alle Planeten | Nullpunktfeld-Generator |
| 7 | **Tor-Netzwerk** | — | 18.000 | 120 | Torvernetzung · Sprungweite 1 | Wurmloch-Navigation |

