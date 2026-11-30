# Lokale Audiointegration

Diese Integration ergänzt ausschließlich lokale Bedienungs-, Befehls- und Kampagnenhinweise. Sie verändert keine Simulationsregeln, Spielstände, Rassenwerte oder Netzwerkberechtigungen. Es gibt keine Musik, Dauerschleifen oder aus Tick-/UI-Refresh-Funktionen gestarteten Effekte. Die tatsächliche Geräte-, Hör- und Shipping-Abnahme führt Root aus; die nachstehenden logischen Tests behaupten keine erfolgte Hörprüfung.

## Quellen und Importvertrag

Die Originalarchive wurden nur lesend geprüft. Beide enthalten eine `License.txt` mit der ausdrücklichen Lizenz Creative Commons Zero/CC0 und Kenney als Ersteller:

| Archiv in `C:/Users/HP/Downloads` | OGG-Dateien | SHA-256 |
|---|---:|---|
| `kenney_interface-sounds.zip` | 100 | `f2193d072726d6758a5f7871b2dcc54dcce0d5c35c6f0a62f92549b327c81232` |
| `kenney_sci-fi-sounds.zip` | 73 | `119340f351a5098ad814f78719438c0da355a9ce8a4c8a3af6a8d48aa3d49e04` |

Root besitzt die Ableitung, Assetaufnahme und deren Belege. Der gemeldete Ableitungsbeleg ist `Saved/QualityUpgrade/user-assets-20261117/audio-v1/audio-derivation.json`: 173 PCM16-WAV-Dateien mit 48 kHz; laut diesem separaten Produktionsschritt wurden 23 hohe Quellpegel statisch abgesenkt, keine Datei verstärkt. Der Audio-Subsystemcode schreibt weder WAV-Dateien noch kanonische SoundWave-Assets um.

Namensvertrag: `Audio/<original-stem>.ogg` wird zu `/Game/Pax/UserAssets/20261117/Audio/{Interface|SciFi}/S_<stem>.S_<stem>`. Groß-/Kleinschreibung bleibt erhalten. Nur Zeichen außerhalb `[A-Za-z0-9_]` würden zu `_`; alle tatsächlichen 173 Originalstämme sind bereits gültig. Beispielsweise heißt der SciFi-Pfad `S_computerNoise_000`, nicht `S_computernoise_000`.

## Cues und logische Mischgruppen

`UPaxGameAudioSubsystem` bildet `Master × {UI, SFX, Notifications, Musik}` als zentrale lokale Mischgruppen ab. Alle dB-Werte werden an derselben Wiedergabegrenze in lineare Amplitude umgerechnet; aktive, eigene AudioComponents werden bei einer ausdrücklichen Pegeländerung ebenfalls aktualisiert. Es werden keine pro Clip gespeicherten Lautstärken oder neuen SoundClass-/SoundMix-Assets angelegt.

| Cue | Gruppe | Originaldatei |
|---|---|---|
| Hover | UI | Interface `tick_001.ogg` |
| Klick | UI | Interface `click_001.ogg` |
| RTS-Auswahl | UI | Interface `select_001.ogg` |
| Befehl angenommen | SFX | Interface `confirmation_001.ogg` |
| Befehl abgewiesen | SFX | Interface `error_003.ogg` |
| Forschung abgeschlossen | Notifications | SciFi `computerNoise_000.ogg` |
| Gebäude abgeschlossen | Notifications | Interface `confirmation_002.ogg` |
| Schiff abgeschlossen | Notifications | SciFi `computerNoise_002.ogg` |
| Umrüstung abgeschlossen | Notifications | Interface `confirmation_002.ogg` |
| Kolonie gegründet | Notifications | Interface `confirmation_003.ogg` |
| Eigenes Gefecht beginnt | Notifications | SciFi `forceField_000.ogg` |
| Eigenes Gefecht endet | Notifications | Interface `confirmation_004.ogg` |

Das Titel-/Menübett (`S_TitleSpace`) liegt seit der Musikgruppe auf `Musik`; die beiden Umgebungsbetten (`QuietSpace`, `CombatSpace`) bleiben bei `SFX`. Jedes Bett wird auf der Gruppe seines Cue gemischt, sodass ein Musikregler die Kampf- und Bedienungseffekte nie berührt und ein stummer Effektregler das Musikbett stehen lässt. Beim Start eines Betts meldet dasselbe Cue-Sink dieselbe Gruppe, die im Gerätepfad gemischt wird.

Das aktive Bett wird kurz geduckt, wenn ein Notification-Cue oder ein schwerer Einschlag läuft: Notifications auf 0,42 für ihre eigene Cliplänge, `ShipExplosion` auf 0,45 für 0,50 s und `JumpTransit` auf 0,55 für 0,70 s. Bei gleichzeitigen Cues gilt der tiefste Wert; danach läuft das Bett mit 2/s zurück. Die Werte stehen als `DuckTo`/`DuckSeconds` in derselben Cue-Tabelle wie Dauer, Gruppe und Trim, sodass kein Aufrufer die Mischregel duplizieren muss. Die Entscheidung liegt in der seiteneffektfreien Funktion `DecideBedDuck`: Sie erhält die laufenden Cue-Zeilen mit `DuckTo`/`DuckSeconds` und den aktuellen Zeitpunkt und liefert Zielwert plus Fensterende; bei fehlendem Duck bleibt der Zielwert 1. `RefreshAtmosphere` und `Pax.Campaign.Audio.MusicDuck` rufen dieselbe Funktion mit demselben Snapshot `GetRunningDuckCues` auf. Der Test spielt Explosion allein, Sprung-Transit allein, deren Überlagerung mit tiefstem Wert, eine parallele Notification, den Fensterablauf zurück auf 1 sowie nicht duckende UI-/Feuer-/Impact-Cues durch; eine Hörprobe ist dafür nicht erforderlich.

Es gibt höchstens acht eigene gleichzeitige Stimmen: drei UI-, drei SFX- und zwei Notification-Stimmen. Weitere Cues im selben vollen Budget werden ausgelassen, nicht nachträglich als Warteschlange abgespielt. Wiederholte Hover-Cues auf derselben Aktion/ID sind mindestens 80 ms getrennt. Ein unter einem unveränderten Cursor neu aufgebautes Widget erzeugt keinen neuen Hoverton. RTS-Auswahl ruft den Cue einmal nach dem vollständigen Gruppenresultat auf, nicht je Schiff. Klicks stammen nur aus `PaxShellActionButton`-Aktionen; bloße Textänderungen oder Bildschirmaktualisierungen spielen keinen Klick.

## Lautstärke und Persistenz

Die fünf lokalen `UPaxGameUserSettings`-Werte sind endlich und auf −60 bis 0 dB begrenzt; nicht endliche Werte werden stumm. −60 dB ist je Regler eine ausdrückliche Stummschaltgrenze mit linearer Amplitude 0. Andere Werte verwenden `10^(dB/20)`. Die getrennt umgerechneten Master- und Gruppenverstärkungen werden multipliziert. Ohne Stummschaltung entspricht das der Addition in dB; beispielsweise bleiben Master −36 und UI −24 dB als 0,001 lineare Amplitude hörbar leise, statt versehentlich wegen ihrer Summe stumm zu werden. Die Anfangswerte lassen Headroom: Master −6 dB, UI/SFX/Notifications/Musik jeweils −12 dB (Musik damit unverändert so laut wie das bisherige Bett auf dem SFX-Regler). Das ist keine gemessene LUFS- oder Spitzenpegelabnahme der tatsächlichen Hardware.

Die Optionen bieten nach den Grafikschaltflächen fünf Audioaktionen. Jede schaltet ihren gewählten Pegel in der Folge `aus, −36, −24, −18, −12, −6, 0 dB` weiter und speichert dabei ausdrücklich nur die lokalen Benutzerpräferenzen. Setter, Validierung, Spielstart, Kampagnenuhr und UI-Refresh speichern diese Werte nicht. Ein leiser Vorschauklick verwendet den neu gesetzten Pegel; beim stummen Ergebnis bleibt er stumm. Die Musikgruppe spielt keinen Vorschauklick: Ihr laufendes Bett ist die Hörprobe und folgt dem neuen Pegel im nächsten Mischschritt.

## Autorität, Ereignisse und Lebensdauer

Lokale erfolgreiche/abgewiesene Kontextbefehle melden genau ihr Ergebnis. Ein Client spielt keinen vorweggenommenen Annahmeton beim bloßen Senden. Die tatsächliche RPC-Sendestelle markiert einen ausstehenden gültigen Befehl; erst die spätere Client-RPC-Antwort verbraucht diese Markierung. Eine zusätzliche Antwort ohne ausstehenden Befehl ist still. Dies verändert weder das bestehende RPC-Format noch die Befehlsprüfung des Hosts.

Kampagnenhinweise besitzen einen eigenen konsumierten Sequenzcursor, unabhängig vom Autopause-Cursor der Fassade. Forschung, Gebäude, Schiffe, Umrüstung und Kolonien werden nach lokalem Reich gefiltert; Gefechtsmeldungen berücksichtigen die tatsächlich beteiligten eigenen Schiffe. Bereits konsumierte Sequenzen werden nicht wiederholt. Bei Kampagnenersetzung oder Laden stoppt das Subsystem seine Stimmen, leert Debounce-/Ack-Zustand und setzt den Cursor ans Ende der übernommenen Historie. Es spielt keine alten Meldungen nach.

Normale Wiedergabe benötigt `FApp::CanEverRenderAudio`, einen lokalen World-Kontext und ein gültiges Audiogerät, bevor ein Paket oder eine SoundWave angefordert wird. `-nosound`, Dedicated Server und fehlendes Gerät führen still zum Abbruch ohne Assetload. Der Soundcache ist eine begrenzte `UPROPERTY`-Map starker SoundWave-Referenzen; fehlgeschlagene Loads werden nicht als dauerhafte Nulltreffer gespeichert. AudioComponents zerstören sich nach Wiedergabe selbst; das Subsystem hält nur begrenzte schwache Komponentenreferenzen und stoppt sie bei Ersetzung/Deinitialisierung.

## Native Nachweise

Die drei neuen Fälle heißen `Pax.Campaign.Audio.Budget`, `SequenceReload` und `SettingsBounds`. `Pax.Campaign.Audio.MusicDuck` ergänzt die Prüfung der Duck-Ziele und -Fenster von Schiffsexplosion, Sprung-Transit und Notifications, ohne ein Audiogerät zu öffnen. Root beobachtete sie zunächst gegen die linkbaren Noop-Stubs als erwartete REDs. Die GREEN-Implementierung muss anschließend von Root nativ gebaut und geprüft werden.

Der ausdrücklich injizierte Cue-Sink ist ein logischer Testausgang: Er erzeugt keine Audiogeräte, lädt keine SoundWaves und ist kein Nachweis hörbarer Wiedergabe. Die Tests prüfen Debounce/Stimmgrenzen, Auswahlfrequenz, fehlendes Gerät ohne Assetload, echte importierte Pfadnamen, dB-Grenzen, eigene Ereignisse/Sequenzen, tatsächliche Fassadenersetzung und doppelte Ack-Unterdrückung. Die fünf Pegel werden über eine isolierte INI gespeichert/gelesen; echte Audio-Optionsaktionen prüfen explizites Speichern. Root übernimmt Importvalidierung, tatsächliches Gerät/Playback, Hörabnahme und finalen Cook-/Shipping-Beleg.

## Opt-in Runtime- und Geräteprüfung

Der bestehende `PaxRuntimeAssetAudit` unterstützt zusätzlich `EAuditKind::SoundWave`. Die konkrete generierte Assetliste bleibt bei Root und wird erst nach dem tatsächlichen Import ergänzt. Jeder SoundWave-Eintrag muss seinen tatsächlichen Pfad und die geladene Klasse, eine endliche Dauer größer 0 bis höchstens 30 s, ein oder zwei Kanäle und eine tatsächliche Plattform-Samplerate von 48.000 Hz erfüllen. Packagepfad und Cook-Flag werden im JSON festgehalten. Dies ist ein Lade-/Metadatenbeleg für das Paket, keine Hörprüfung.

`-PaxAudioDeviceAudit=<neuer-absoluter-Pfad.json>` aktiviert ausschließlich eine getrennte echte Geräteprobe. Ein ausdrückliches absolutes `-UserDir=<neuer-isolierter-Auditordner>` ist erforderlich; Root stellt dafür einen frischen eigenen Ordner bereit. Die Probe läuft getrennt von LAN, Captures, Assetaudit und Benchmarks. Ohne dieses Flag registriert sie keinen Ticker und fordert keine Wiedergabe an. Sie verwendet keinen Test-Sink; `-nosound`, Dedicated Server, fehlendes Gerät, stumme Benutzerpegel oder fehlende zugelassene Cues führen zu einem eindeutigen negativen Ergebnis.

Sie fordert acht festgelegte echte Cues des normalen Subsystems an, jeweils getrennt durch Stop und kurze Abstände. Nach mindestens zwei Engine-Frames und einer abgeschlossenen Audio-Command-Fence erfasst sie tatsächliche AudioComponents, Aktiv-/Playing-Zustand, geladene Wavepfade/Dauern/Kanäle/Sampleraten, Geräte-ID und Gerätesamplerate. Ein vorhandenes AudioMixer-Gerät wird als solches benannt; ein nicht öffentlich ermittelter Plattformbackendname wird nicht erfunden. Für Erfolg müssen alle acht Cues angenommen und ihre Waves gültig sein sowie mindestens eine echte passende Stimme nach Fence/Frames aktiv und spielend beobachtet werden. Eine kurze UI-Stimme darf bis zur Beobachtung bereits beendet sein; der Status jedes Cues bleibt sichtbar.

Die Probe deckt bewusst nur die vier klangtragenden Gruppen Master, UI, SFX und Notifications ab: Ihr JSON (`gainBusOrder`, `usedGainDb`) führt weiterhin genau diese vier Einträge, und die Musikgruppe bleibt während der Probe auf dem Benutzerwert. Das ist eine festgeschriebene Grenze des Probeformats, keine Aussage über das Mischsystem; der Musikregler wird über `Pax.Campaign.Audio.MusicBus` und die Optionszeile abgedeckt. Die Probe senkt Master höchstens auf −12 dB und jede Gruppe höchstens auf −18 dB ab. Bereits leisere oder stumme Benutzerwerte werden nie angehoben. Alle Änderungen sind nur im Speicher und werden beim Ende wiederhergestellt; die Probe ruft weder SaveSettings noch eine OS-Geräteauswahl auf. Ihr JSON enthält ausdrücklich `humanHearingVerified:false`: Weder Mikrofon, OS-Loopback noch ein Mensch bestätigen dadurch die hörbare Ausgabe.

Interne Grenzen: höchstens 60 s ab erstem Engine-Tick und höchstens 30 s ab bereitem Game-World-Kontext; kalte Editor-Initialisierung vor dem ersten Tick wird dadurch nicht als Probelaufzeit fehlgezählt. Eine Audio-Fence besitzt in der Engine einen wartenden Destruktor. Bei einem festhängenden Audiothread garantiert der interne Timeout daher allein kein begrenztes Engine-Shutdown. Roots Runner muss zusätzlich eine harte äußere Prozessdeadline durchsetzen und den eigenen PID-/EXE-Hash-Beleg aufbewahren. Die tatsächliche Ausführung dieser Geräteprobe steht bis zu Roots Lauf offen.
