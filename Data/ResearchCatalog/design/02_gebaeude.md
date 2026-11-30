# Gebäude

> Automatisch erzeugt aus `data/buildings.json`. Nicht direkt bearbeiten – `node tools/generate-docs.mjs` ausführen.

Die Stufe ist reiner Preisfaktor (Raster aus `data/balance.json`) und sagt nichts über die Stufe der benötigten Forschung aus. Die Wirkung `forschung` ist in **FP pro Minute** angegeben. Wirkungen stehen als Zahlen in `stats`; jedes Gebäude trägt seine Werte einmal bei, verschiedene Gebäude addieren sich.

## Planetengebäude – 86 Bauten

| Stufe | Gebäude | Rasse | Baukosten | Unterhalt | Wirkung | Tech-Voraussetzung | Beschreibung |
|---:|---|---|---:|---:|---|---|---|
| 1 | **Abwehrbatterie** | — | 100 | 1 | Orbitalabwehr 20 | Kohärenzlaser | Etwas wartet über der Stadt. |
| 1 | **Fabrikhalle** | — | 100 | 1 | Produktion 8 | Manufaktur | Wo Schiffe beginnen. |
| 1 | **Hydroponikfarm** | — | 100 | 1 | Nahrung 6 | Lebenserhaltung | Salat im Vakuum. |
| 1 | **Genlabor** | — | 100 | 1 | Bevölkerungswachstum +15 % · bewohnbare Planetklasse 4 | Genetische Anpassung | Der Mensch wird angepasst. |
| 1 | **Marktplatz** | — | 100 | 1 | Credits 8 | Tauschhandel | Der ehrlichste Ort einer Kolonie. |
| 1 | **Garnison** | — | 100 | 1 | Bodentruppen 10 | Truppenausbildung | Stehende Truppen, stehende Kosten. |
| 1 | **Fissionskraftwerk** | — | 100 | 1 | Energie 20 | Fissionsspaltreaktor | Der Reaktor am Stadtrand. |
| 1 | **Forschungslabor** | — | 100 | 1 | Forschungspunkte 10 | Kolonialverwaltung | Der Anfang jeder Technologie. |
| 1 | **Lagerhalle** | — | 100 | 1 | Lagerkapazität 500 | Frachtraum | Vorrat ist eine Waffe. |
| 1 | **Krankenstation** | — | 100 | 1 | Bevölkerungswachstum +5 % | Erste Hilfe | Kleine Hilfe, große Wirkung. |
| 1 | **Tagebaumine** | — | 100 | 1 | Erz 6 | Tagebau | Der erste Ertrag einer Kolonie. |
| 1 | **Ordnungsamt** | — | 100 | 1 | Unruhe -10 % | Provinzverwaltung | Regeln, die niemand liest. |
| 1 | **Raffinerie** | — | 100 | 1 | Erzveredelung +15 % | Stahllegierung | Erz wird erst hier wertvoll. |
| 1 | **Rechenzentrum** | — | 100 | 1 | Forschung +10 % · Produktionsbonus +5 % | Expertensysteme | Denken als Gebäude. |
| 1 | **Geheimdienstzentrale** | — | 100 | 1 | Agenten 1 · Aufklärung +10 % | Spionagenetz | Ein Büro ohne Schild. |
| 1 | **Terraforming-Station** | — | 100 | 1 | Klimastufen 1 | Atmosphärenanalyse | Der Planet wird bearbeitet. |
| 1 | **Unterhaltungszentrum** | — | 100 | 1 | Moral +8 % | Kolonialverwaltung | Zufriedenheit ist Infrastruktur. |
| 1 | **Kolonialamt** | — | 100 | 1 | Verwaltungskapazität 1 | Kolonialverwaltung | Ein Schreibtisch regiert. |
| 1 | **Planetare Werft** | — | 100 | 1 | max. Rumpfgröße (Slots) 4 | Korvettenrumpf | Der Rumpf entsteht am Boden. |
| 1 | **Wohnblock** | — | 100 | 1 | Wohnraum 2 | Lebenserhaltung | Platz für die ersten Siedler. |
| 2 | **Laserbunker** | — | 250 | 3 | Orbitalabwehr 55 | Freie-Elektronen-Laser | Aus dem Boden ins All. |
| 2 | **Industriekomplex** | — | 250 | 3 | Produktion 20 | Fließband | Mehr Hallen, mehr Lärm. |
| 2 | **Agrarkomplex** | — | 250 | 3 | Nahrung 14 | Wasseraufbereitung | Felder unter Kuppeln. |
| 2 | **Klonbank** | — | 250 | 3 | Bevölkerungswachstum +35 % · Moral -8 % | Klonbevölkerung | Bevölkerung auf Bestellung. |
| 2 | **Handelszentrum** | — | 250 | 3 | Credits 22 | Währung | Steuern ohne Gewalt. |
| 2 | **Militärbasis** | — | 250 | 3 | Bodentruppen 30 · Verteidigung +10 % | Planetare Verteidigung | Der Planet wird zur Festung. |
| 2 | **Fusionskraftwerk** | — | 250 | 3 | Energie 60 | Fusionsreaktor | Sauber, stark, teuer. |
| 2 | **Kristallgarten** | kristallin | 250 | 3 | Nahrung 30 · Klimastufen 1 | Biosphären-Impfung | Nahrung wächst zwischen Kristall. |
| 2 | **Forschungszentrum** | — | 250 | 3 | Forschungspunkte 25 | Expertensysteme | Viele Labore, ein Programm. |
| 2 | **Umschlaglager** | — | 250 | 3 | Lagerkapazität 1500 | Containersystem | Kisten in Bewegung. |
| 2 | **Krankenhaus** | — | 250 | 3 | Bevölkerungswachstum +12 % · Seuchenrisiko +10 % | Krankenhauswesen | Gesundheit wird Stadtplanung. |
| 2 | **Tiefenmine** | — | 250 | 3 | Erz 14 | Tiefenbergbau | Schächte bis unter den Grundwasserspiegel. |
| 2 | **Brutkammer** | organisch | 250 | 3 | Bevölkerungswachstum +20 % · Moral -3 % | Kryoschlaf | Bevölkerung wächst ohne Klinik. |
| 2 | **Überwachungsnetz** | — | 250 | 3 | Unruhe -25 % · Moral -5 % | Propaganda | Sicherheit hat einen Preis. |
| 2 | **Schmelzkomplex** | — | 250 | 3 | Erzveredelung +35 % | Keramik | Hitze als Produktionsmittel. |
| 2 | **Quantenrechner** | — | 250 | 3 | Forschung +25 % · Bauzeit +10 % | Neuronale Netze | Rechnen in allen Möglichkeiten. |
| 2 | **Sabotageschule** | — | 250 | 3 | Agenten 2 · Sabotage | Sabotage | Handwerk für den Frieden. |
| 2 | **Garnison** | terran | 250 | 3 | Bodentruppen 25 · Moral +4 % | Planetare Verteidigung | Stehende Verbände statt Miliz: billig aufzustellen, langsam zu bewegen. |
| 2 | **Atmosphärenprozessor** | — | 250 | 3 | Klimastufen 1 | Treibhausgase | Luft nach Rezept. |
| 2 | **Holodeck-Komplex** | — | 250 | 3 | Moral +18 % · Unruhe -10 % | Expertensysteme | Der Planet träumt gemeinsam. |
| 2 | **Provinzregierung** | — | 250 | 3 | Verwaltungskapazität 2 · Unruhe -5 % | Provinzverwaltung | Verwaltung mit eigenem Budget. |
| 2 | **Wohnviertel** | — | 250 | 3 | Wohnraum 5 · Moral +5 % | Wasseraufbereitung | Städte statt Baracken. |
| 3 | **Raketensilo** | — | 600 | 6 | Orbitalabwehr 110 | Fusions-Torpedo | Was nicht trifft, wird auch nicht abgefangen. |
| 3 | **Roboterwerk** | — | 600 | 6 | Produktion 42 · Arbeiterbedarf +10 % | Robotik | Licht aus, Roboter an. |
| 3 | **Klimahausfarm** | — | 600 | 6 | Nahrung 28 | Atmosphärenanalyse | Wetter ist hier eine Einstellung. |
| 3 | **Börse** | — | 600 | 6 | Credits 50 · Forschungsetat +5 % | Börse | Preise als Sprache. |
| 3 | **Landungsakademie** | — | 600 | 6 | Bodentruppen 60 · Invasionsverluste +15 % | Landungstruppen | Angriff ist auch Handwerk. |
| 3 | **Antimateriekraftwerk** | — | 600 | 6 | Energie 150 | Antimaterie-Reaktor | Sicherheitsabstand einhalten. |
| 3 | **Akademie** | — | 600 | 6 | Forschungspunkte 50 · Bauzeit +10 % | Neuronale Netze | Wissen wird weitergegeben. |
| 3 | **Orbitalaufzug-Terminal** | — | 600 | 6 | Lagerkapazität 4000 · Handel +10 % | Orbitalaufzug | Fracht fährt ohne Rakete. |
| 3 | **Regenerationsklinik** | — | 600 | 6 | Bevölkerungswachstum +25 % · Heilung (Runden) 1 | Regeneration | Verletzungen verlieren ihren Schrecken. |
| 3 | **Automatisierte Grube** | — | 600 | 6 | Erz 30 · Arbeiterbedarf +8 % | Automatisierter Abbau | Roboter graben ohne Pause. |
| 3 | **Nährschleimbecken** | organisch | 600 | 6 | Nahrung 40 | Treibhausgase | Ernährung als Biotop. |
| 3 | **Supraleitergießerei** | — | 600 | 6 | Erzveredelung +60 % · Handel +5 % | Supraleiter | Material für die nächste Stufe. |
| 3 | **Planetarer Schildgenerator** | — | 600 | 6 | planetarer Schild +25 % | Planetarer Schild I | Eine Kuppel über der Hauptstadt. |
| 3 | **Ingenieursakademie** | terran | 600 | 6 | Forschungspunkte 40 | Fließband | Papier statt Plasma – terranische Forschung ist organisiert, nicht erleuchtet. |
| 3 | **Serienwerft** | terran | 600 | 6 | Produktion 50 | Werftstandorte | Genormte Rümpfe am Fließband: mehr Produktion je Werftslot. |
| 3 | **Biosphärenkuppel** | — | 600 | 6 | Klimastufen 1 · Bevölkerungswachstum +5 % | Biosphären-Impfung | Leben wird angesiedelt. |
| 3 | **Autonomes Verwaltungsnetz** | — | 600 | 6 | Verwaltungskapazität 4 · Unterhalt +15 % | Autonome Verwaltung | Die Verwaltung verwaltet sich. |
| 3 | **Planetare Großwerft** | — | 600 | 6 | max. Rumpfgröße (Slots) 8 | Zerstörerrumpf | Für größere Rümpfe braucht es Platz. |
| 3 | **Arkologie I** | — | 600 | 6 | Wohnraum 12 · autark | Habitattechnik | Eine Stadt in einem Gebäude. |
| 4 | **Ionenkanone** | — | 1.400 | 12 | Orbitalabwehr 190 · Systemausfallchance +5 % | Ionenstrahler | Der Orbit wird unbequem. |
| 4 | **Nanofabrik** | — | 1.400 | 12 | Produktion 80 | Nanofabrikation | Was gebaut wird, baut sich selbst. |
| 4 | **Genfarm** | — | 1.400 | 12 | Nahrung 50 | Biosphären-Impfung | Ertrag nach Bauplan. |
| 4 | **Interstellarer Handelshub** | — | 1.400 | 12 | Credits 110 · Handelsrouten 1 | Wirtschaftsprognose | Ein Knoten im Netz des Reiches. |
| 4 | **Planetare Festung** | — | 1.400 | 12 | Bodentruppen 120 · Schutz gegen Orbitalfeuer +30 % | Orbitalbombardement-Doktrin | Belagerung wird zäh. |
| 4 | **Singularitätskraftwerk** | — | 1.400 | 12 | Energie 320 | Singularitätsreaktor | Ein Loch im Keller. |
| 4 | **Quanteninstitut** | — | 1.400 | 12 | Forschungspunkte 95 | Bewusste KI | Forschung an den Grundlagen selbst. |
| 4 | **Plasma-Schürfanlage** | — | 1.400 | 12 | Erz 55 | Plasma-Bohrer | Gestein verdampft, Erz bleibt. |
| 4 | **Herzbaum** | organisch | 1.400 | 12 | Heilung (Runden) 1 · Bevölkerungswachstum +10 % | Regeneration | Ein Baum, der Wunden schließt. |
| 4 | **Neutroniumschmiede** | — | 1.400 | 12 | Erzveredelung +100 % | Neutroniumlegierung | Schmieden unter Sternendruck. |
| 4 | **Schildkuppel** | — | 1.400 | 12 | planetarer Schild +50 % | Planetarer Schild II | Der Himmel ist jetzt eine Wand. |
| 4 | **Gaia-Kern** | — | 1.400 | 12 | Klimastufen 2 · keine Habitatkosten | Gaia-Formung | Der Planet wird umgebaut. |
| 4 | **KI-Präfektur** | — | 1.400 | 12 | Verwaltungskapazität 7 · Korruption -100 % | KI-Regierung | Ein Präfekt ohne Interessen. |
| 4 | **Arkologie II** | — | 1.400 | 12 | Wohnraum 24 · Moral +10 % | Genetische Anpassung | Wohnen als Ingenieursleistung. |
| 5 | **Gravitonbatterie** | — | 3.200 | 25 | Orbitalabwehr 300 · Schilddurchdringung +100 % | Graviton-Impulsor | Der Planet wehrt sich ernsthaft. |
| 5 | **Replikatorwerk** | — | 3.200 | 25 | Produktion 150 · Selbstreparatur | Replikatoren | Material aus Energie. |
| 5 | **Autarke Nahrungsfabrik** | — | 3.200 | 25 | Nahrung 85 · klimaunabhängig | Vollterraforming | Ernährung wird Industrie. |
| 5 | **Nullpunktkraftwerk** | — | 3.200 | 25 | Energie 600 · kein Brennstoffbedarf | Nullpunktfeld-Generator | Die Stadt läuft aus dem Nichts. |
| 5 | **Hyperintelligenz-Labor** | — | 3.200 | 25 | Forschungspunkte 180 | Hyperintelligenz | Der Computer forscht mit. |
| 5 | **Kernbohrung** | — | 3.200 | 25 | Erz 90 · unerschöpflich | Kernbohrung | Der Planet wird angezapft. |
| 5 | **Kontinentalschild** | — | 3.200 | 25 | planetarer Schild +75 % | Planetarer Schild III | Vom Orbit sieht man nichts mehr. |
| 5 | **Habitat-Ring** | — | 3.200 | 25 | Wohnraum 45 · keine Umweltkosten | Klonbevölkerung | Der Ring dreht sich für die Schwerkraft. |
| 6 | **Materiedrucker** | — | 7.500 | 55 | Produktion 260 | Materiedruck | Teile erscheinen fertig. |
| 6 | **Molekularer Extraktor** | — | 7.500 | 55 | Erz 140 · kein Abraum | Molekularer Abbau | Bergbau ohne Loch. |
| 6 | **Planetarer Nullschild** | — | 7.500 | 55 | planetarer Schild +95 % · reflektiert Orbitalfeuer | Planetarer Nullschild | Belagerung wird sinnlos. |

## Orbitalgebäude – 36 Bauten

| Stufe | Gebäude | Rasse | Baukosten | Unterhalt | Wirkung | Tech-Voraussetzung | Beschreibung |
|---:|---|---|---:|---:|---|---|---|
| 1 | **Asteroiden-Extraktor** | — | 100 | 1 | Erz 30 | Asteroidenbergbau | Der Gürtel wird ausgebeutet. |
| 1 | **Reparaturdock** | — | 100 | 1 | Reparatur je Runde 20 | Modulbauweise | Zurück in den Kampf. |
| 1 | **Forschungssatellit** | — | 100 | 1 | Forschungspunkte 8 · Sichtweite 1 | Subraumsonde | Wissenschaft im Orbit. |
| 1 | **Orbitalhabitat** | — | 100 | 1 | Wohnraum 6 | Habitattechnik | Wohnraum im Nichts. |
| 1 | **Raumhafen** | — | 100 | 1 | Dockplätze 1 · Handel +10 % | Frachtraum | Der erste Kontakt zur Kolonie. |
| 1 | **Handelsstation** | — | 100 | 1 | Credits 20 | Währung | Umschlag ohne Schwerkraft. |
| 1 | **Verteidigungsplattform** | — | 100 | 1 | Orbitalabwehr 40 | Gaslaser | Ein Auge, das schießt. |
| 1 | **Schildsatellit** | — | 100 | 1 | Systemschild +15 % | Frequenzmodulation | Schutz, der sich verteilt. |
| 1 | **Sensorphalanx** | — | 100 | 1 | Sichtweite 2 | Tachyon-Scanner | Frühwarnung als Bauwerk. |
| 1 | **Raumstation** | — | 100 | 1 | Forschungspunkte 10 · Dockplätze 1 | Fregattenrumpf | Der erste Halt im Orbit. |
| 1 | **Treibstoffdepot** | — | 100 | 1 | Versorgungsreichweite 1 | Fusionsreaktor | Flotten tanken, nicht betteln. |
| 1 | **Orbitalwerft** | — | 100 | 1 | max. Rumpfgröße (Slots) 6 | Korvettenrumpf | Schwerelosigkeit hilft beim Rumpf. |
| 2 | **Schürfring** | — | 250 | 3 | Erz 80 | Plasma-Bohrer | Ein Ring um einen Stein. |
| 2 | **Wartungsring** | — | 250 | 3 | Reparatur je Runde 50 · Hüllenregeneration +3 % | Autonome Reparaturdrohnen | Stillstand ist teurer als Reparatur. |
| 2 | **Orbitalinstitut** | — | 250 | 3 | Forschungspunkte 30 · Projektkosten +5 % | Neuronale Netze | Labore ohne Grenzen. |
| 2 | **Wohnring** | — | 250 | 3 | Wohnraum 18 | Kryoschlaf | Schwerkraft durch Drehung. |
| 2 | **Umschlagstation** | — | 250 | 3 | Dockplätze 3 · Handel +20 % | Containersystem | Fracht wechselt die Richtung. |
| 2 | **Freihafen** | — | 250 | 3 | Credits 55 · Handelsrouten 1 | Interstellarer Handel | Hier gelten andere Regeln. |
| 2 | **Waffenplattform** | — | 250 | 3 | Orbitalabwehr 90 | Röntgenlaser | Der Orbit gehört jetzt jemandem. |
| 2 | **Schildgürtel** | — | 250 | 3 | Systemschild +35 % | Absorptionsschild | Ein Ring aus Feldern. |
| 2 | **Tiefraumscanner** | — | 250 | 3 | Sichtweite 4 · Sprungerkennung | Gravitationsdetektor | Man sieht sie kommen. |
| 2 | **Orbitalstation** | — | 250 | 3 | Forschungspunkte 25 · Dockplätze 2 | Kreuzerrumpf | Ein Ort, der nicht fällt. |
| 2 | **Antimaterietank** | — | 250 | 3 | Versorgungsreichweite 2 · Sprungladung +20 % | Antimaterie-Reaktor | Gefährlich, aber effektiv. |
| 2 | **Großwerft** | — | 250 | 3 | max. Rumpfgröße (Slots) 9 · Baukosten +10 % | Zerstörerrumpf | Mehr Platz, mehr Schiffe. |
| 3 | **O'Neill-Zylinder** | — | 600 | 6 | Wohnraum 40 · eigene Biosphäre | Klonbevölkerung | Eine Welt in einer Röhre. |
| 3 | **Massetreiber-Terminal** | — | 600 | 6 | Versorgungsreichweite 1 · Frachtkosten +15 % | Massetreiber-Katapult | Fracht ohne Treibstoff. |
| 3 | **Orbitalfort** | — | 600 | 6 | Orbitalabwehr 180 · Ziele je Schuss 3 | Fusionsplasmakanone | Eine Festung ohne Boden. |
| 3 | **Planetarer Schutzring** | — | 600 | 6 | Systemschild +60 % · planetarer Schild +20 % | Quantenschild | Zwei Ebenen, ein Schild. |
| 3 | **Omnisensor-Array** | — | 600 | 6 | Sichtweite 8 · ignoriert Tarnung | Präkognitiver Scanner | Nichts bleibt draußen. |
| 3 | **Sternenbasis** | — | 600 | 6 | Forschungspunkte 50 · Dockplätze 4 · Verteidigung +20 % | Schlachtschiffrumpf | Militär und Wissenschaft unter einem Dach. |
| 3 | **Titanwerft** | — | 600 | 6 | max. Rumpfgröße (Slots) 16 | Schwerer Kreuzer | Für Rümpfe mit eigenem Wetter. |
| 3 | **Resonanzhalle** | kristallin | 600 | 6 | Forschungspunkte 40 | Hyperfunk | Denken als Schwingung. |
| 4 | **Sternenfestung** | — | 1.400 | 12 | Orbitalabwehr 350 · Schilddurchdringung +100 % | Graviton-Impulsor | Der Zugang zum System ist bezahlt. |
| 4 | **Tiefraumbasis** | — | 1.400 | 12 | Forschungspunkte 90 · Dockplätze 6 · Versorgungsreichweite 1 | Leviathanrumpf | Ein Hafen weit draußen. |
| 4 | **Superschiff-Dock** | — | 1.400 | 12 | max. Rumpfgröße (Slots) 40 · Schiffe je Werftslot 1 | Dreadnought-Rumpf | Hier entstehen Flotten. |
| 4 | **Schilddom** | kristallin | 1.400 | 12 | planetarer Schild +50 % | Planetarer Schild I | Ein Dach aus einem einzigen Kristall. |

## Systemgebäude – 25 Bauten

| Stufe | Gebäude | Rasse | Baukosten | Unterhalt | Wirkung | Tech-Voraussetzung | Beschreibung |
|---:|---|---|---:|---:|---|---|---|
| 1 | **Asteroidengürtel-Minen** | — | 100 | 1 | Erz 50 | Asteroidenbergbau | Der ganze Gürtel als Lager. |
| 1 | **Sonnenkollektor-Array** | — | 100 | 1 | Energie 120 | Fusionsreaktor | Der Stern arbeitet für das System. |
| 1 | **Systemobservatorium** | — | 100 | 1 | Forschungspunkte 40 · Sichtweite 2 | Quantenradar | Wissenschaft mit Überblick. |
| 1 | **Handelsknoten** | — | 100 | 1 | Credits 40 | Interstellarer Handel | Hier kreuzt sich der Handel. |
| 1 | **Warp-Bojen-Kette** | — | 100 | 1 | Sichtweite 1 | Hyperfunk | Sensoren an Schnüren. |
| 1 | **Systemkommando** | — | 100 | 1 | Flottenkapazität 1 | Provinzverwaltung | Ein Stab für viele Schiffe. |
| 1 | **Nachschubdepot** | — | 100 | 1 | Versorgungsreichweite 1 | Nachschubkette | Der Nachschub beginnt hier. |
| 1 | **Aufklärungsnetz** | — | 100 | 1 | Sichtweite 1 · Agenten 1 | Spionagenetz | Augen in jedem Hafen. |
| 1 | **Systempatrouille** | — | 100 | 1 | Systemverteidigung 50 | Planetare Verteidigung | Wacht im Vorbeiflug. |
| 2 | **Gasriesen-Skimmer** | — | 250 | 3 | Treibstoff 60 | Automatisierter Abbau | Treibstoff aus der Atmosphäre. |
| 2 | **Sprunghafen** | — | 250 | 3 | Credits 100 · Handelsrouten 1 | Börse | Ein Hafen für Sternenschiffe. |
| 2 | **Subraumrelais-Netz** | — | 250 | 3 | Initiative +20 % · Echtzeitkommunikation | Quantenverschränkung | Kein Befehl kommt zu spät. |
| 2 | **Flottenhauptquartier** | — | 250 | 3 | Flottenkapazität 2 · Initiative +10 % | Hyperfunk | Befehle kommen vor dem Gefecht. |
| 2 | **Versorgungsring** | — | 250 | 3 | Versorgungsreichweite 2 · Reparatur im Feld | Orbitalaufzug | Die Flotte wird im Feld versorgt. |
| 2 | **Schwarzmarkt** | — | 250 | 3 | Credits 30 · Spionagekapazität 1 | Interstellarer Handel | Wo niemand fragt, wird viel verkauft. |
| 2 | **Verteidigungsnetz** | — | 250 | 3 | Systemverteidigung 150 · koordinierte Schiffe 4 | Subraumsonde | Aus Posten wird ein Netz. |
| 3 | **Kometenfänger** | — | 600 | 6 | Wasser 80 | Plasma-Bohrer | Wasser ist die wertvollste Fracht. |
| 3 | **Admiralität** | — | 600 | 6 | Flottenkapazität 3 · Initiative +20 % | Neuronale Netze | Der Krieg wird geplant, nicht geführt. |
| 3 | **Materietransmitter-Netz** | — | 600 | 6 | Materietransmitter | Materietransmitter | Entfernung als Altlast. |
| 3 | **Sternenfestungsring** | — | 600 | 6 | Systemverteidigung 400 · Verlangsamung 1 | Schlachtschiffrumpf | Ein System, das nicht betreten wird. |
| 5 | **Systemwerft** | — | 3.200 | 25 | Werftleistung +20 % | Schwerer Kreuzer | Eine Werft für alle. |
| 6 | **Sprungtor** | — | 7.500 | 55 | Sprungtore baubar | Sprungtor-Technik | Infrastruktur statt Flotte. |
| 6 | **Mobilwerft** | — | 7.500 | 55 | Werft im Feld · Reparatur je Runde 30 | Leviathanrumpf | Die Werft reist mit. |
| 7 | **Dyson-Ring** | — | 18.000 | 120 | Energie 1500 · versorgt alle Planeten | Nullpunktfeld-Generator | Ein Bauwerk um eine Sonne. |
| 7 | **Tor-Netzwerk** | — | 18.000 | 120 | Torvernetzung · Sprungweite 1 | Wurmloch-Navigation | Ein Reich aus Türen. |

