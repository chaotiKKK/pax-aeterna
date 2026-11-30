import { readFileSync, writeFileSync, mkdirSync } from 'node:fs';
import { dirname, resolve, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const root = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const readJson = (p) => JSON.parse(readFileSync(join(root, p), 'utf8'));
const CHECK = process.argv.includes('--check');
const geschrieben = new Map();
const writeText = (p, s) => {
  if (CHECK) {
    geschrieben.set(p, s);
    return;
  }
  mkdirSync(dirname(join(root, p)), { recursive: true });
  writeFileSync(join(root, p), s, 'utf8');
};
const de = (n) => n.toLocaleString('de-DE');
const generated = (source) =>
  `> Automatisch erzeugt aus \`${source}\`. Nicht direkt bearbeiten – \`node tools/generate-docs.mjs\` ausführen.\n\n`;


const balance = readJson('data/balance.json');
const meta = readJson('data/meta.json');
const research = readJson('data/research.json');
const buildings = readJson('data/buildings.json');
const ships = readJson('data/ships.json');
const races = readJson('data/races.json');
const modules = readJson('data/modules.json');
const statDefs = readJson('data/stats.json');
const budget = readJson('data/budget.json');

const errors = [];
const warnings = [];
const fail = (m) => errors.push(m);
const warn = (m) => warnings.push(m);
const statText = (stats) =>
  Object.entries(stats)
    .map(([key, value]) => {
      const def = statDefs[key];
      if (def.art === 'flag') return def.label;
      return def.art === 'pct'
        ? `${def.label} ${value > 0 ? '+' : ''}${value} %`
        : `${def.label} ${value}`;
    })
    .join(' · ');

const requireText = (o, fields, label) => {
  for (const f of fields) {
    if (typeof o[f] !== 'string' || !o[f].trim()) fail(`${label}: Feld "${f}" fehlt oder ist leer`);
  }
};
const requireInt = (o, field, min, max, label) => {
  const v = o[field];
  if (!Number.isInteger(v) || v < min || v > max) {
    fail(`${label}: "${field}" = ${JSON.stringify(v)}, erwartet ganze Zahl ${min}..${max}`);
  }
};
const requireNumber = (o, field, label) => {
  if (typeof o[field] !== 'number' || !Number.isFinite(o[field]) || o[field] < 0) {
    fail(`${label}: "${field}" muss eine Zahl ≥ 0 sein`);
  }
};

const usedStats = new Set();
const checkStats = (o, label) => {
  if (!o.stats || typeof o.stats !== 'object' || Array.isArray(o.stats)) {
    fail(`${label}: "stats" fehlt`);
    return;
  }
  const entries = Object.entries(o.stats);
  if (!entries.length) fail(`${label}: "stats" ist leer`);
  for (const [key, value] of entries) {
    usedStats.add(key);
    const def = statDefs[key];
    if (!def) {
      fail(`${label}: unbekannter Statistik-Schlüssel "${key}" (data/stats.json)`);
    } else if (def.art === 'flag') {
      if (value !== 0 && value !== 1) fail(`${label}: "${key}" ist ein Flag, erwartet 0 oder 1`);
    } else if (typeof value !== 'number' || !Number.isFinite(value)) {
      fail(`${label}: "${key}" muss eine Zahl sein`);
    }
  }
};

// "ueberLinien" sagt der Engine, wie Werte aus mehreren Linien zusammengehen – ohne dass sie die
// Aggregationsregel aus der Dokumentation lesen müsste. Innerhalb einer Linie gilt immer der Wert
// des höchsten Projekts; nur der Schritt über Linien hinweg unterscheidet sich.
for (const [key, def] of Object.entries(statDefs)) {
  if (!def.label || !['abs', 'pct', 'flag'].includes(def.art)) {
    fail(`stats.json: "${key}" braucht "label" und "art" (abs|pct|flag)`);
  }
  if (!['summe', 'maximum'].includes(def.ueberLinien)) {
    fail(`stats.json: "${key}" braucht "ueberLinien" (summe|maximum)`);
  } else if (def.art === 'flag' && def.ueberLinien !== 'maximum') {
    fail(`stats.json: "${key}" ist ein Flag und wird über Linien verodert – also "maximum", nicht "summe"`);
  } else if (def.art === 'pct' && def.ueberLinien !== 'summe' && research.some((n) => n.stats?.[key] !== undefined)) {
    warn(`stats.json: "${key}" ist pct, wird über Linien aber als Maximum geführt (Regel 8.1 Punkt 2 sagt Addition)`);
  }
}

/* ---------- Forschung ---------- */
const maxTier = balance.maxStufe;
const researchById = new Map();

for (const n of research) {
  const label = n.id ?? '(Forschung ohne id)';
  requireText(n, ['id', 'cat', 'line', 'name'], label);
  requireInt(n, 'tier', 1, maxTier, label);
  checkStats(n, label);
  if (n.req !== undefined && !Array.isArray(n.req)) fail(`${label}: "req" muss ein Array sein`);
  if (n.id === undefined) continue;
  if (researchById.has(n.id)) fail(`Doppelte Forschungs-ID: ${n.id}`);
  researchById.set(n.id, n);
}

const catIds = new Set(meta.kategorien.map((c) => c.id));
const lineById = new Map(meta.linien.map((l) => [l.id, l]));
const nodesByLine = new Map(meta.linien.map((l) => [l.id, []]));

// Familie → Rasse: einmal abgeleitet, damit Übersicht, Balance und Dokument dieselbe Zuordnung nutzen.
const raceOfLine = (line) => lineById.get(line)?.race;
const waffenProRasse = new Map(races.map((r) => [r.id, []]));
for (const fam of Object.keys(budget.familien)) {
  const owner = raceOfLine(fam);
  if (!owner) {
    fail(`budget.json: Familie "${fam}" hat keine Rassenlinie in data/meta.json`);
    continue;
  }
  if (!waffenProRasse.has(owner)) {
    fail(`Familie "${fam}" gehört zur unbekannten Rasse "${owner}"`);
    continue;
  }
  waffenProRasse.get(owner).push(fam);
}

for (const n of research) {
  if (!catIds.has(n.cat)) fail(`${n.id}: Bereich "${n.cat}" fehlt in meta.json`);
  const line = lineById.get(n.line);
  if (!line) {
    fail(`${n.id}: Linie "${n.line}" fehlt in meta.json`);
    continue;
  }
  if (line.cat !== n.cat) fail(`${n.id}: Linie "${n.line}" gehört zu ${line.cat}, nicht ${n.cat}`);
  nodesByLine.get(n.line).push(n);
}

/* ---------- Familienpräfix ---------- */
// Ein Schlüssel, der mit einem Familiennamen beginnt (laserSchaden, maserReichweite), gehört in
// genau eine Linie. Wird eine Zeile kopiert und der Präfix nicht mitgeändert, setzt ein
// Maser-Eintrag sonst still einen Laserwert: Die Zahlen stimmen, nur schießt das Schiff mit der
// falschen Waffe. Bomber und Jäger teilen sich die Linie jaeger.
const PRAEFIX_LINIE = {
  laser: 'laser',
  maser: 'maser',
  kinetik: 'kinetik',
  plasma: 'plasma',
  ion: 'ion',
  graviton: 'graviton',
  torpedo: 'torpedo',
  jaeger: 'jaeger',
  bomber: 'bomber',
};
// Schlüssel mit Familienpräfix, die bewusst außerhalb ihrer Linie stehen: Doktrin, nicht Hardware.
const PRAEFIX_FREMD = new Set(['jaegerKoordination']);

const praefixVon = (key) =>
  Object.keys(PRAEFIX_LINIE).find(
    (p) => key.startsWith(p) && key.length > p.length && key[p.length] === key[p.length].toUpperCase(),
  );

for (const fam of Object.keys(budget.familien)) {
  if (!PRAEFIX_LINIE[fam]) fail(`budget.json: Familie "${fam}" fehlt in der Präfix-Tabelle des Generators`);
}
for (const [praefix, line] of Object.entries(PRAEFIX_LINIE)) {
  if (!lineById.has(line)) fail(`Präfix "${praefix}": Linie "${line}" fehlt in meta.json`);
  if (!Object.keys(statDefs).some((k) => praefixVon(k) === praefix)) {
    warn(`Präfix "${praefix}": kein Schlüssel in data/stats.json`);
  }
}

for (const n of research) {
  if (!n.stats || !lineById.has(n.line)) continue;
  for (const key of Object.keys(n.stats)) {
    const praefix = praefixVon(key);
    if (!praefix || PRAEFIX_FREMD.has(key)) continue;
    if (n.line !== PRAEFIX_LINIE[praefix]) {
      fail(
        `${n.id} (Linie ${n.line}): "${key}" ist ein ${praefix}-Schlüssel und gehört in die Linie ${PRAEFIX_LINIE[praefix]}`,
      );
    }
  }
}

// Vorgänger ist das vorherige Projekt derselben Linie – nicht zwingend Stufe - 1,
// damit Linien mit Stufenlücken (3/5/7/9) trotzdem eine geschlossene Kette bilden.
const prevById = new Map();
for (const [lineId, nodes] of nodesByLine) {
  nodes.sort((a, b) => a.tier - b.tier);
  for (let i = 1; i < nodes.length; i++) {
    if (nodes[i].tier === nodes[i - 1].tier) {
      fail(`${lineId}: zwei Projekte auf Stufe ${nodes[i].tier} (${nodes[i - 1].id}, ${nodes[i].id})`);
    }
    prevById.set(nodes[i].id, nodes[i - 1]);
  }
}

const prereqIds = (n) => [
  ...(prevById.has(n.id) ? [prevById.get(n.id).id] : []),
  ...(n.req ?? []),
];

for (const n of research) {
  for (const r of n.req ?? []) {
    const p = researchById.get(r);
    if (!p) fail(`${n.id}: Voraussetzung "${r}" existiert nicht`);
    else if (p.tier > n.tier) warn(`${n.id} (Stufe ${n.tier}) setzt "${r}" mit höherer Stufe ${p.tier} voraus`);
  }
}

const cycleState = new Map();
const visit = (id, trail) => {
  const state = cycleState.get(id);
  if (state === 'done') return;
  if (state === 'open') {
    fail(`Zyklus in den Voraussetzungen: ${[...trail, id].join(' → ')}`);
    return;
  }
  cycleState.set(id, 'open');
  for (const next of prereqIds(researchById.get(id))) visit(next, [...trail, id]);
  cycleState.set(id, 'done');
};
for (const n of research) if (n.id !== undefined) visit(n.id, []);

/* ---------- Gebäude ---------- */
const BUILDING_CATS = ['planet', 'orbital', 'system'];
const buildingIds = new Set();

if (balance.gebaeudeKosten.length !== balance.gebaeudeUnterhalt.length) {
  fail('balance.json: gebaeudeKosten und gebaeudeUnterhalt sind unterschiedlich lang');
}

for (const b of buildings) {
  const label = b.id ?? '(Gebäude ohne id)';
  requireText(b, ['id', 'cat', 'name', 'req', 'desc'], label);
  requireInt(b, 'tier', 1, balance.gebaeudeKosten.length, label);
  checkStats(b, label);
  if (b.id !== undefined) {
    if (buildingIds.has(b.id)) fail(`Doppelte Gebäude-ID: ${b.id}`);
    buildingIds.add(b.id);
  }
  if (!BUILDING_CATS.includes(b.cat)) fail(`${label}: Kategorie "${b.cat}" ist nicht planet/orbital/system`);
  if (!researchById.has(b.req)) fail(`${label}: Tech "${b.req}" existiert nicht`);
}

/* ---------- Schiffe ---------- */
const rollen = new Set(meta.rollen ?? []);
if (!rollen.size) fail('meta.json: "rollen" fehlt oder ist leer');
const shipIds = new Set();
for (const s of ships) {
  const label = s.id ?? '(Schiff ohne id)';
  requireText(s, ['id', 'name', 'role', 'desc', 'req'], label);
  requireInt(s, 'tier', 1, maxTier, label);
  for (const f of ['slots', 'cost', 'speed', 'masse']) requireNumber(s, f, label);
  if (s.masse < s.slots) fail(`${label}: Traglast ${s.masse} reicht nicht für ${s.slots} Slots (leichtestes Modul wiegt 1)`);
  if (s.id !== undefined) {
    if (shipIds.has(s.id)) fail(`Doppelte Schiffs-ID: ${s.id}`);
    shipIds.add(s.id);
  }
  if (!researchById.has(s.req)) fail(`${label}: Tech "${s.req}" existiert nicht`);
  if (!rollen.has(s.role)) fail(`${label}: unbekannte Rolle "${s.role}" (data/meta.json)`);
}

/* ---------- Monotonie ---------- */
// Werte, die mit steigender Stufe einer Linie nicht fallen dürfen. Fängt Zahlendreher
// (35 statt 53) und vertauschte Tabellenzeilen. Kosten und Nachteile gehören nicht hierher –
// ein Wert wie Sprungladung oder Unruhe darf sehr wohl kleiner werden. torpedoSchaden fehlt
// absichtlich: er sinkt, weil die Trefferzahl steigt; geprüft wird der Schaden pro Runde.
const MONOTON = [
  // Schaden
  'laserSchaden', 'maserSchaden', 'kinetikSchaden',
  'plasmaSchaden', 'ionSchaden', 'gravitonSchaden', 'jaegerSchaden', 'bomberSchaden',
  'plasmaNachschaden', 'planetenschaden', 'gebaeudeschaden',
  'orbitalabwehr', 'systemverteidigung', 'truppen',
  // Waffen-Kenngrößen
  'laserReichweite', 'maserReichweite', 'kinetikReichweite', 'plasmaReichweite', 'gravitonReichweite',
  'torpedoSalven',
  'schildDurchdringung',
  // Schild
  'schildStaerke', 'schildSchichten', 'schildRegeneration', 'planetarSchild', 'systemSchild',
  // Hülle und Panzerung
  'huelle', 'panzerung', 'huelleRegeneration',
  // Erträge
  'erz', 'nahrung', 'produktion', 'forschung', 'credits', 'energie',
  'wohnraum', 'lager', 'wasser', 'treibstoff', 'maxSlots', 'dockplaetze',
];

for (const key of MONOTON) {
  if (!statDefs[key]) fail(`Monotonie-Liste nennt unbekannten Schlüssel "${key}" (data/stats.json)`);
}

const checkMonotonic = (gruppe, nodes) => {
  const sorted = [...nodes].sort((a, b) => a.tier - b.tier);
  for (const key of MONOTON) {
    let prev = null;
    for (const node of sorted) {
      // Fehlende stats sind oben schon als Fehler gemeldet – hier nur überspringen,
      // damit die Validierung alle Mängel sammeln kann, statt mit TypeError abzubrechen.
      if (!node.stats) continue;
      const value = node.stats[key];
      if (typeof value !== 'number') continue;
      if (prev && value < prev.value) {
        fail(`${gruppe}: "${key}" fällt von ${prev.value} (${prev.id}) auf ${value} (${node.id})`);
      }
      prev = { value, id: node.id };
    }
  }
};

for (const [lineId, nodes] of nodesByLine) checkMonotonic(`Linie ${lineId}`, nodes);

const buildingsByFamily = new Map();
for (const b of buildings) {
  const suffix = /^(.*)_(\d+)$/.exec(b.id ?? '');
  if (!suffix) continue;
  if (!buildingsByFamily.has(suffix[1])) buildingsByFamily.set(suffix[1], []);
  buildingsByFamily.get(suffix[1]).push(b);
}
for (const [family, nodes] of buildingsByFamily) checkMonotonic(`Gebäude ${family}`, nodes);

/* ---------- Budget ---------- */
const ladder = budget.schadenProRunde;
for (let t = 1; t <= maxTier; t++) {
  if (typeof ladder[t] !== 'number') fail(`budget.json: Stufe ${t} fehlt in schadenProRunde`);
}

// Alle Bänder der Rassen stehen in budget.json (rassenBalance), keine Schwelle im Code; was jedes
// bedeutet, steht in design/04_budget.md.
const rassenBalance = budget.rassenBalance ?? {};
const balanceBand = (name) => {
  const v = rassenBalance[name];
  if (typeof v !== 'number' || !(v > 0)) {
    fail(`budget.json: "rassenBalance.${name}" fehlt oder ist keine Zahl > 0 – ohne sie ist das Band nicht ableitbar`);
  }
  return v;
};
const schlagkraftBand = balanceBand('schlagkraft');
const luft = balanceBand('luft');
const wegeBand = balanceBand('wege');
const ttkToleranz = balanceBand('ttkToleranz');

// Auch die Plausibilitäts-Schwellen der Daten stehen in budget.json (pruefungen), nicht im Code.
// Eine geänderte Schwelle ist damit eine Datenänderung mit Namen statt einer Zeile im Generator.
const pruefungen = budget.pruefungen ?? {};
const pruefZahl = (name) => {
  const v = pruefungen[name];
  if (typeof v !== 'number' || !(v > 0)) {
    fail(`budget.json: "pruefungen.${name}" fehlt oder ist keine Zahl > 0`);
    return 0;
  }
  return v;
};
const pruefPaar = (name) => {
  const v = pruefungen[name];
  if (!Array.isArray(v) || v.length !== 2 || !(v[0] > 0) || !(v[1] > v[0])) {
    fail(`budget.json: "pruefungen.${name}" muss [min, max] mit 0 < min < max sein`);
    return [0, 0];
  }
  return v;
};
const schadenToleranz = pruefZahl('schadenToleranz');
const schildToleranz = pruefZahl('schildToleranz');
const modulpreisToleranz = pruefZahl('modulpreisToleranz');
const modulMedianToleranz = pruefZahl('modulMedianToleranz');
const [modulMin, modulMax] = pruefPaar('modulJeSlot');
const [rumpfMin, rumpfMax] = pruefPaar('rumpfJeSlot');
const rumpfAbfallWarn = pruefZahl('rumpfPreisAbfallWarn');
const rumpfAbfallFehler = pruefZahl('rumpfPreisAbfallFehler');
const unterhaltVielfaches = pruefZahl('unterhaltVielfaches');
const deckelAbstand = pruefZahl('deckelAbstand');
const preisAusnahmeToleranz = pruefZahl('preisAusnahmeToleranz');

const waffenFamilien = Object.entries(budget.familien).map(([line, f]) => ({ line, ...f }));

for (const n of research) {
  for (const fam of waffenFamilien) {
    const value = n.stats?.[fam.schadensSchluessel];
    if (typeof value !== 'number') continue;
    const salven = n.stats[fam.schadensSchluessel.replace('Schaden', 'Salven')] ?? 1;
    const ist = value * salven;
    const soll = ladder[n.tier] * fam.faktor;
    if (Math.abs(ist / soll - 1) > schadenToleranz) {
      fail(
        `${n.id}: ${fam.schadensSchluessel} ergibt ${Math.round(ist)} SP/Runde, Budget für Stufe ${n.tier} sind ${Math.round(soll)} (±${(schadenToleranz * 100).toFixed(0)} %, pruefungen.schadenToleranz)`,
      );
    }
  }
  if (n.id.startsWith('sch_deflektor_')) {
    const hull = research.find((h) => h.line === 'huelle' && h.tier === n.tier);
    if (!hull) continue;
    const soll = hull.stats.huelle * budget.kampf.schildAnteilDerHuelle;
    if (Math.abs(n.stats?.schildStaerke / soll - 1) > schildToleranz) {
      fail(
        `${n.id}: Schildstärke ${n.stats?.schildStaerke} weicht vom Budget ${Math.round(soll)} ab (±${(schildToleranz * 100).toFixed(0)} %, pruefungen.schildToleranz)`,
      );
    }
  }
}

/* ---------- Kostentabelle im Überblick ---------- */
// Die Kostentabelle in design/00_ueberblick.md wird erzeugt, damit sie nicht von Hand gepflegt
// werden muss und nicht von balance.json abweichen kann. Der Prosetext drumherum bleibt Handarbeit.
const kostenFormel = (tier, faktor) =>
  Math.round((balance.kostenBasis * Math.pow(balance.kostenWachstum, tier - 1) * faktor) / balance.kostenRundung) *
  balance.kostenRundung;
const researchCost = (n) => kostenFormel(n.tier, balance.kategorieFaktor[n.cat]);
for (const f of ['kostenBasis', 'kostenWachstum', 'kostenRundung']) {
  if (typeof balance[f] !== 'number' || !(balance[f] > 0)) fail(`balance.json: "${f}" muss eine Zahl > 0 sein`);
}
// Die Bereichsfaktoren-Zeile braucht ausgeschriebene Namen; die Kürzel aus meta.json (WAF, ANT …)
// taugen dafür nicht.
const bereichsName = {
  waffen: 'Waffen',
  schilde: 'Schilde',
  konstruktion: 'Konstruktion',
  antrieb: 'Antrieb',
  energie: 'Energie',
  elektronik: 'Elektronik',
  industrie: 'Industrie',
  biologie: 'Biologie',
  sozial: 'Sozial',
  rassen: 'Rassenwege',
};
for (const cat of Object.keys(balance.kategorieFaktor)) {
  if (!bereichsName[cat]) fail(`balance.json: Bereich "${cat}" fehlt in der Namensliste der Bereichsfaktoren`);
}
const stufen = Array.from({ length: maxTier }, (_, i) => i + 1);
const faktorText = (v) =>
  Number.isInteger(v) ? String(v) : v < 100 ? v.toFixed(1).replace('.', ',') : String(Math.round(v));


if (!balance.forschungEinheit?.trim()) {
  fail('balance.json: "forschungEinheit" fehlt – ohne sie ist "forschung" in den Gebäudedaten mehrdeutig');
}

// Formel, Kostenleiter, Einheit und Bereichsfaktoren sind alle aus balance.json abgeleitet – im
// Überblick steht davon keine Zahl mehr von Hand.
const faktoren = Object.entries(balance.kategorieFaktor)
  .map(([cat, f]) => `${bereichsName[cat]} ${f.toFixed(2).replace('.', ',')}`)
  .join(' · ');

const kostenBlock = [
  '```',
  `Kosten(Stufe, Bereich) = ${balance.kostenBasis} × ${String(balance.kostenWachstum).replace('.', ',')}^(Stufe-1) × Bereichsfaktor   (gerundet auf ${balance.kostenRundung})`,
  '```',
  '',
  `| Stufe | ${stufen.join(' | ')} |`,
  `|${['---', ...stufen.map(() => '---')].join('|')}|`,
  `| Faktor | ${stufen.map((t) => faktorText(Math.pow(balance.kostenWachstum, t - 1))).join(' | ')} |`,
  `| Kosten (Faktor 1,0) | ${stufen.map((t) => de(kostenFormel(t, 1))).join(' | ')} |`,
  '',
  `\`forschung\` der Gebäude ist in **${balance.forschungEinheit}** angegeben (\`forschungEinheit\` in \`data/balance.json\`).`,
  '',
  `Bereichsfaktoren: ${faktoren}.`,
  '',
  generated('data/balance.json').trimEnd(),
];

// Generierter Block in einem handgeschriebenen Dokument: Alles zwischen den beiden Marken wird bei
// jedem Lauf ersetzt, alles außerhalb bleibt Handarbeit.
// Die Zeitrechnung rechnet bis zur Referenzstufe – keine eigene Zahl dafür.
const referenzTier = budget.referenz.tier;
const linieFp = stufen.filter((t) => t <= referenzTier).reduce((s, t) => s + kostenFormel(t, 1), 0);
const zweigFp = research
  .filter((n) => n.cat === 'waffen' && n.tier <= referenzTier)
  .reduce((s, n) => s + researchCost(n), 0);
const baumFp = research.reduce((s, n) => s + researchCost(n), 0);
const laborFp = (id) => {
  const v = buildings.find((x) => x.id === id)?.stats?.forschung;
  if (typeof v !== 'number') fail(`buildings.json: "${id}" liefert keine "forschung"`);
  return v;
};
const labor = laborFp('pb_labor_1');
const zentrum = laborFp('pb_labor_2');
const klein = labor * 10;
const gross = zentrum * 10;
const dauert = (kosten, proMinute) =>
  kosten / proMinute < 60
    ? `${Math.round(kosten / proMinute)} Minuten`
    : `${(kosten / proMinute / 60).toFixed(1).replace('.', ',')} Stunden`;

const zeitBlock = [
  `**Zeitgefühl:** Das Spiel läuft in Echtzeit, Zeiten stehen deshalb in Minuten und Stunden. Alle Zahlen hier sind **kumuliert**: die Summe der Projekte von Stufe 1 bis zur genannten Stufe, nicht der Preis des teuersten Einzelprojekts. Eine Waffenlinie bis Stufe ${referenzTier} kostet so ${de(linieFp)} FP – mit einem Startlabor (${labor} FP/min) ${dauert(linieFp, labor)}, mit zehn Laboren (${klein} FP/min) ${dauert(linieFp, klein)}, mit zehn Forschungszentren (${gross} FP/min) ${dauert(linieFp, gross)}.`,
  '',
  `Eine Linie taugt deshalb nicht als Maßstab für das Endgame: Der ganze Waffenzweig – alle Linien der Waffentechnik bis Stufe ${referenzTier} – kostet kumuliert **${de(zweigFp)} FP**, also ${dauert(zweigFp, klein)} bei ${klein} FP/min und ${dauert(zweigFp, gross)} bei ${gross} FP/min. Wer oben ankommen will, forscht quer durch die Bereiche; der komplette Baum kostet ${de(baumFp)} FP.`,
  '',
  `Die Spanne ist so groß, weil die Kosten je Stufe um ${String(balance.kostenWachstum).replace('.', ',')} wachsen, die Laborproduktion aber nur linear: Wer seine Labore aufrüstet, verkürzt die Forschungszeit im selben Verhältnis.`,
  '',
  generated('data/balance.json, data/research.json und data/buildings.json').trimEnd(),
];

// Beide Blöcke in design/00_ueberblick.md: Alles zwischen den Marken wird bei jedem Lauf ersetzt,
// alles außerhalb bleibt Handarbeit.
const rassenBlock = [
  `Jede Schiffsklasse gehört einer von drei Bauweisen. Die Listen sind Alternativen, keine Addition: Ein Reich spielt eine Rasse, und jede deckt dieselben Rollen ab (${meta.rollen.join(', ')}).`,
  '',
  '| Bauweise | Klassen | Waffenlinien | Rassenwerte |',
  '|---|---:|---|---|',
  ...races.map((r) => {
    const n = ships.filter((s) => (s.race ?? 'terran') === r.id).length;
    const werte = Object.keys(r.stats ?? {}).length ? statText(r.stats) : '— die Basis';
    const fams = waffenProRasse.get(r.id) ?? [];
    return `| **${r.name}** (${r.kurz}) | ${n} | ${fams.join(', ')} | ${werte} |`;
  }),
  '',
  generated('data/races.json und data/ships.json').trimEnd(),
];

const ziel = 'design/00_ueberblick.md';
const vorher = readFileSync(join(root, ziel), 'utf8');
let ueberblick = vorher;
for (const [name, zeilen] of Object.entries({ kosten: kostenBlock, zeit: zeitBlock, rassen: rassenBlock })) {
  const auf = `<!-- generiert:${name} -->`;
  const zu = `<!-- /generiert:${name} -->`;
  const von = ueberblick.indexOf(auf);
  const bis = ueberblick.indexOf(zu);
  if (von < 0 || bis < von || ueberblick.indexOf(zu, bis + 1) >= 0) {
    fail(`${ziel}: Marken ${auf} … ${zu} fehlen, stehen falsch oder doppelt`);
    continue;
  }
  ueberblick = ueberblick.slice(0, von + auf.length) + '\n' + zeilen.join('\n') + '\n\n' + ueberblick.slice(bis);
}
if (ueberblick !== vorher) writeText(ziel, ueberblick);

/* ---------- Rassen ---------- */
const raceById = new Map();
for (const r of races) {
  const label = r.id ?? '(Rasse ohne id)';
  requireText(r, ['id', 'name', 'kurz', 'beschreibung'], label);
  if (raceById.has(r.id)) fail(`Doppelte Rassen-ID: ${r.id}`);
  if (!r.stats || typeof r.stats !== 'object' || Array.isArray(r.stats)) {
    fail(`${label}: "stats" fehlt (leeres Objekt erlaubt)`);
  } else if (Object.keys(r.stats).length) {
    checkStats(r, label);
  }
  raceById.set(r.id, r);
}
for (const s of ships) {
  if (!raceById.has(s.race ?? 'terran')) fail(`${s.id}: Rasse "${s.race}" fehlt in data/races.json`);
}
for (const r of races) {
  if (!ships.some((s) => (s.race ?? 'terran') === r.id)) fail(`Rasse "${r.id}" hat keine Schiffsklasse`);
}

/* ---------- Module ---------- */
const modulArten = ['waffe', 'schild', 'modul'];
const modulIds = new Set();
for (const m of modules) {
  const label = m.id ?? '(Modul ohne id)';
  requireText(m, ['id', 'name', 'art', 'familie', 'desc'], label);
  requireInt(m, 'slots', 1, 8, label);
  requireInt(m, 'masse', 1, 8, label);
  requireNumber(m, 'kosten', label);
  if (!modulArten.includes(m.art)) fail(`${label}: "art" muss waffe, schild oder modul sein`);
  if (m.art === 'waffe' && !budget.familien[m.familie]) fail(`${label}: Familie "${m.familie}" fehlt in budget.json`);
  if (modulIds.has(m.id)) fail(`Doppelte Modul-ID: ${m.id}`);
  modulIds.add(m.id);
  const jeSlot = m.kosten / m.slots;
  if (jeSlot < modulMin || jeSlot > modulMax) {
    fail(`${label}: ${jeSlot.toFixed(0)} FP je Slot liegt außerhalb ${modulMin}..${modulMax} (pruefungen.modulJeSlot)`);
  }
}
// Preisregel: Waffen kosten, was ihr Schaden wert ist, plus Aufschlag für Reichweite. Die Zahlen
// werden nicht frei gewählt, sondern hier nachgerechnet – die Toleranz für die Preisrundung steht
// als pruefungen.modulpreisToleranz in budget.json.
const regel = balance.modulRegel;
if (!regel || typeof regel.schadenProCredit !== 'number' || typeof regel.reichweiteGewicht !== 'number') {
  fail('balance.json: "modulRegel" mit schadenProCredit und reichweiteGewicht fehlt');
} else {
  for (const m of modules.filter((x) => x.art === 'waffe')) {
    const f = budget.familien[m.familie];
    if (!f) continue;
    const salven =
      m.familie === 'torpedo'
        ? research.find((n) => n.line === 'torpedo' && n.tier === 1)?.stats?.torpedoSalven ?? 1
        : 1;
    const schaden = budget.schadenProRunde[1] * f.faktor * salven;
    const soll = (schaden / regel.schadenProCredit) * (1 + regel.reichweiteGewicht * (Math.min(f.reichweite, 4) - 1));
    if (Math.abs(m.kosten / soll - 1) > modulpreisToleranz) {
      fail(
        `${m.id}: ${m.kosten} FP weicht von der Preisregel (${Math.round(soll)} FP) um mehr als ${(modulpreisToleranz * 100).toFixed(0)} % ab (pruefungen.modulpreisToleranz)`,
      );
    }
  }
}
if (typeof balance.masseGewicht !== 'number' || balance.masseGewicht <= 0 || balance.masseGewicht >= 1) {
  fail('balance.json: "masseGewicht" muss zwischen 0 und 1 liegen');
}

// Median-Prüfung nur für Schilde und Module: Waffenpreise folgen der Preisregel, ihre Streuung
// je Slot ist gewollt.
for (const art of modulArten.filter((a) => a !== 'waffe')) {
  const gruppe = modules.filter((m) => m.art === art);
  if (!gruppe.length) continue;
  const preise = gruppe.map((m) => m.kosten / m.slots).sort((a, b) => a - b);
  const med = preise[Math.floor(preise.length / 2)];
  for (const m of gruppe) {
    const jeSlot = m.kosten / m.slots;
    if (Math.abs(jeSlot / med - 1) > modulMedianToleranz) {
      warn(
        `Modul "${m.id}": ${jeSlot.toFixed(0)} FP je Slot weicht stark vom Median ${med.toFixed(0)} ab (pruefungen.modulMedianToleranz)`,
      );
    }
  }
}

/* ---------- Preis je Slot ---------- */
// Nur innerhalb einer Rolle vergleichen: Ein Spezialschiff ist je Slot teuer, ein Transporter billig.
// Die Prüfung sucht Schiffchen derselben Rolle, bei denen der größere Rumpf je Slot billiger wird.
const fpJeSlot = (s) => s.cost / s.slots;
for (const s of ships) {
  if (s.slots === 0) continue;
  const p = fpJeSlot(s);
  if (p < rumpfMin || p > rumpfMax) {
    fail(`${s.id}: ${p.toFixed(0)} FP je Slot liegt außerhalb ${rumpfMin}..${rumpfMax} (pruefungen.rumpfJeSlot)`);
  }
}
for (const race of races) {
  for (const role of new Set(ships.map((s) => s.role))) {
    const list = ships
      .filter((s) => (s.race ?? 'terran') === race.id && s.role === role && s.slots > 0)
      .sort((a, b) => a.slots - b.slots);
    let vorher = null;
    for (const s of list) {
      const p = fpJeSlot(s);
      const verhaeltnis = vorher ? p / vorher.p : 1;
      // Eine begründete Ausnahme ersetzt das Schweigen, nicht die Prüfung: Der deklarierte Abfall muss
      // zur Messung passen, sonst meldet der Lauf eine auseinanderlaufende Absicht.
      const ausnahme = s.preisAusnahme;
      if (ausnahme && (typeof ausnahme.abfall !== 'number' || !ausnahme.grund?.trim())) {
        fail(`${s.id}: "preisAusnahme" braucht "abfall" (Zahl) und "grund" (Text), sonst ist sie nicht prüfbar`);
      }
      if (vorher && verhaeltnis < rumpfAbfallFehler) {
        fail(
          `${s.id}: ${p.toFixed(0)} FP je Slot liegt unter ${(rumpfAbfallFehler * 100).toFixed(0)} % von ${vorher.id} (${vorher.p.toFixed(0)}), obwohl der Rumpf größer ist (pruefungen.rumpfPreisAbfallFehler)`,
        );
      } else if (vorher && verhaeltnis < rumpfAbfallWarn) {
        if (!ausnahme?.grund?.trim()) {
          warn(`${s.id}: ${p.toFixed(0)} FP je Slot liegt deutlich unter ${vorher.id} (${vorher.p.toFixed(0)})`);
        } else if (Math.abs(verhaeltnis - ausnahme.abfall) > preisAusnahmeToleranz) {
          warn(
            `${s.id}: deklarierter Preisabfall ${(ausnahme.abfall * 100).toFixed(0)} %, gemessen ${(verhaeltnis * 100).toFixed(0)} % – Absicht und Daten laufen auseinander`,
          );
        }
      }
      vorher = { id: s.id, p };
    }
  }
}

/* ---------- Deckel ---------- */
for (const [key, def] of Object.entries(statDefs)) {
  if (typeof def.deckel !== 'number') continue;
  const proLinie = {};
  for (const n of research) {
    const v = n.stats?.[key];
    if (typeof v !== 'number') continue;
    proLinie[n.line] = Math.max(proLinie[n.line] ?? 0, v);
  }
  if (def.deckelGrund?.trim() && typeof def.deckelStand !== 'number') {
    fail(`stats.json: "${key}" hat "deckelGrund", aber keinen numerischen "deckelStand" – die Ausnahme wäre nicht prüfbar`);
  }
  const summe = Object.values(proLinie).reduce((a, c) => a + c, 0);
  if (summe > def.deckel) {
    fail(`${key}: Summe über Linien ${summe} % überschreitet den Deckel ${def.deckel} %`);
  } else if (summe > def.deckel - deckelAbstand) {
    if (!def.deckelGrund?.trim()) {
      warn(`${key}: Summe ${summe} % liegt dicht am Deckel ${def.deckel} %`);
    } else if (def.deckelStand !== summe) {
      warn(
        `${key}: dokumentierter Stand ${def.deckelStand} %, gemessen ${summe} % – Absicht und Daten laufen auseinander`,
      );
    }
  }
}

/* ---------- Rassen-TTK ---------- */
const ref = budget.referenz;
const refKnoten = {
  huelle: research.find((n) => n.line === 'huelle' && n.tier === ref.tier),
  panzerung: research.find((n) => n.line === 'panzerung' && n.tier === ref.tier),
  schild: research.find((n) => n.line === 'deflektor' && n.tier === ref.tier),
};
const rassenWerte = (r) => {
  if (!refKnoten.huelle || !refKnoten.panzerung || !refKnoten.schild) return null;
  const s = r.stats ?? {};
  const panzerung = refKnoten.panzerung.stats.panzerung * (1 + (s.panzerungBonus ?? 0) / 100);
  return {
    huelle: refKnoten.huelle.stats.huelle * (1 + (s.huelleBonus ?? 0) / 100),
    schild: refKnoten.schild.stats.schildStaerke * (1 + (s.schildBonus ?? 0) / 100),
    dr: panzerung / (panzerung + budget.kampf.panzerungKonstante),
  };
};
const refSchaden =
  Math.round(ref.slots * ref.waffenAnteil) * budget.schadenProRunde[ref.tier] * (ref.trefferquote / 100);
const rassenTtk = (r) => {
  const w = rassenWerte(r);
  if (!w) return null;
  let huelle = w.huelle;
  let schild = w.schild;
  let runden = 0;
  while (huelle > 0 && runden < 60) {
    runden++;
    let rest = refSchaden;
    const amSchild = Math.min(schild, rest);
    schild -= amSchild;
    rest -= amSchild;
    huelle -= rest * (1 - w.dr);
  }
  return runden;
};

if (!refKnoten.huelle || !refKnoten.panzerung || !refKnoten.schild) {
  fail(`budget.json: Referenzstufe ${ref.tier} braucht Hülle, Panzerung und Deflektor auf dieser Stufe`);
} else {
  for (const r of races) {
    const ziel = budget.rassenZielTtk?.[r.id];
    if (typeof ziel !== 'number') {
      fail(`budget.json: keine Ziel-TTK für Rasse "${r.id}"`);
      continue;
    }
    const ist = rassenTtk(r);
    if (Math.abs(ist - ziel) > ttkToleranz) {
      fail(
        `Rasse "${r.id}": TTK ${ist} weicht vom Ziel ${ziel} ab (Toleranz ${String(ttkToleranz).replace('.', ',')} Runden, rassenBalance.ttkToleranz)`,
      );
    }
  }
}

/* ---------- Rassenprofile: Abgrenzung und Balance ---------- */
// Jede Rasse besitzt drei Waffenlinien, einen eigenen Forschungsweg und drei Gebäude. Gemeinsam
// bleibt das Fundament. Die Prüfungen hier halten das Gleichgewicht messbar, statt es zu behaupten.
const raceOfTech = (id) => raceOfLine(researchById.get(id)?.line);
const verfuegbar = (race, id) => {
  const owner = raceOfTech(id);
  return !owner || owner === race;
};
for (const [race, fams] of waffenProRasse) {
  if (fams.length !== 3) fail(`Rasse "${race}" hat ${fams.length} Waffenlinien, erwartet 3`);
  if (!fams.some((fam) => research.some((n) => n.line === fam && n.tier === ref.tier))) {
    fail(`Rasse "${race}": keine Waffenlinie erreicht die Referenzstufe ${ref.tier}`);
  }
}
for (const r of races) {
  const fehlen = [...rollen].filter((role) => !ships.some((s) => (s.race ?? 'terran') === r.id && s.role === role));
  if (fehlen.length) fail(`Rasse "${r.id}" deckt diese Rollen nicht ab: ${fehlen.join(', ')}`);
  const eigen = buildings.filter((b) => b.race === r.id);
  if (eigen.length !== 3) fail(`Rasse "${r.id}" hat ${eigen.length} Rassengebäude, erwartet 3`);
  for (const b of eigen) {
    if (!verfuegbar(r.id, b.req)) fail(`${b.id}: Tech "${b.req}" kann ${r.id} nicht erforschen`);
  }
}
for (const b of buildings) if (b.race && !raceById.has(b.race)) fail(`${b.id}: unbekannte Rasse "${b.race}"`);
for (const s of ships) {
  if (!verfuegbar(s.race ?? 'terran', s.req)) {
    fail(`${s.id}: Tech "${s.req}" gehört ${raceOfTech(s.req)}, die Klasse ist ${s.race ?? 'terran'}`);
  }
}
// Eine Voraussetzung darf nie in eine fremde Rassenlinie zeigen: Sie wäre für den Forschungszweig
// unerreichbar. Gilt für gemeinsame Projekte wie für Rassenknoten.
for (const n of research) {
  const own = raceOfLine(n.line);
  for (const r of n.req ?? []) {
    const owner = raceOfTech(r);
    if (!owner || owner === own) continue;
    fail(
      own
        ? `${n.id} (${own}) setzt "${r}" voraus, das nur ${owner} erforschen kann`
        : `${n.id}: gemeinsames Projekt setzt "${r}" voraus, das nur ${owner} erforschen kann`,
    );
  }
}

const wegFp = new Map();
for (const r of races) {
  if (!r.zweig) {
    fail(`races.json: "${r.id}" braucht "zweig" (Linie des Rassenwegs)`);
    continue;
  }
  const line = lineById.get(r.zweig);
  if (!line) {
    fail(`races.json: Zweig "${r.zweig}" fehlt in data/meta.json`);
    continue;
  }
  if (line.race !== r.id) fail(`races.json: Zweig "${r.zweig}" gehört zu ${line.race ?? 'niemandem'}, nicht ${r.id}`);
  const nodes = research.filter((n) => n.line === r.zweig);
  if (nodes.length < 4) fail(`Rassenweg "${r.zweig}" hat nur ${nodes.length} Projekte (mindestens 4)`);
  wegFp.set(r.id, nodes.reduce((a, n) => a + researchCost(n), 0));
}
if (wegFp.size === races.length) {
  const werte = [...wegFp.values()];
  const mittel = werte.reduce((a, c) => a + c, 0) / werte.length;
  for (const [id, fp] of wegFp) {
    if (Math.abs(fp / mittel - 1) > wegeBand) {
      fail(
        `Rassenweg "${id}": ${fp} FP weichen ${(Math.abs(fp / mittel - 1) * 100).toFixed(1).replace('.', ',')} % vom Mittel ${Math.round(mittel)} ab – erlaubt sind ${(wegeBand * 100).toFixed(0)} % (rassenBalance.wege)`,
      );
    }
  }
}

// Kampfwert je 1.000 Credits: bestes Modul der Rasse auf Referenzstufe (Schaden je Slot) mal der
// Slots, die ein Credit im Median kauft. Das ist die Größe, die über Sieg oder Niederlage entscheidet –
// Härte (TTK) und Forschungspreis sind die bewusst ungleichen Achsen daneben.
const rassenKampf = new Map();
for (const r of races) {
  let jeSlot = 0;
  for (const fam of waffenProRasse.get(r.id) ?? []) {
    const f = budget.familien[fam];
    const modul = modules.find((m) => m.familie === fam);
    if (!modul) {
      fail(`modules.json: kein Waffenmodul für Familie "${fam}"`);
      continue;
    }
    jeSlot = Math.max(jeSlot, (budget.schadenProRunde[ref.tier] * f.faktor) / modul.slots);
  }
  const hulls = ships.filter((s) => (s.race ?? 'terran') === r.id && s.slots > 0);
  const slotsJeCredit = hulls
    .map((s) => s.slots / s.cost)
    .sort((a, b) => a - b)[Math.floor(hulls.length / 2)];
  rassenKampf.set(r.id, { jeCredit: jeSlot * slotsJeCredit * 1000 });
}
{
  const pct = (x) => `${x > 0 ? '+' : ''}${(x * 100).toFixed(1).replace('.', ',').replace(',0', '')} %`;
  const mittel = [...rassenKampf.values()].reduce((a, v) => a + v.jeCredit, 0) / rassenKampf.size;
  const mittelTtk = races.reduce((a, r) => a + rassenTtk(r), 0) / races.length;
  for (const [id, v] of rassenKampf) {
    if (Math.abs(v.jeCredit / mittel - 1) > schlagkraftBand) {
      fail(
        `Rasse "${id}": ${Math.round(v.jeCredit)} Schaden je 1.000 Credits weichen ${pct(v.jeCredit / mittel - 1)} vom Mittel ${Math.round(mittel)} ab – erlaubt sind ${(schlagkraftBand * 100).toFixed(0)} % (rassenBalance.schlagkraft)`,
      );
    }
    // Härte ist die bewusst ungleiche Achse – aber nicht unbegrenzt: Schlagkraft mal TTK muss in
    // derselben Größenordnung landen, sonst ist eine Rasse schlicht besser statt anders. Wie weit
    // daneben, sagt die Rasse selbst (races.json → balance); erlaubt ist genau diese Abweichung
    // ± luft, in beide Richtungen. Regel und Begründung: design/07_rassen.md.
    v.abweichung = (v.jeCredit * rassenTtk(raceById.get(id))) / (mittel * mittelTtk) - 1;
    const gewollt = raceById.get(id).balance;
    if (!gewollt || typeof gewollt.abweichung !== 'number' || !gewollt.grund?.trim()) {
      fail(`races.json: Rasse "${id}" braucht "balance" mit abweichung und grund – sonst ist unklar, ob die Abweichung gewollt ist`);
      continue;
    }
    if (Math.abs(v.abweichung - gewollt.abweichung) > luft) {
      fail(
        `Rasse "${id}": gemessen ${pct(v.abweichung)}, deklariert ${pct(gewollt.abweichung)} – mehr als ${(luft * 100).toFixed(0)} Punkte Abstand (rassenBalance.luft). Daten oder Begründung in races.json sind veraltet`,
      );
    }
  }
}

/* ---------- Unterhalt ---------- */
for (let i = 0; i < balance.gebaeudeKosten.length; i++) {
  const anteil = balance.gebaeudeUnterhalt[i] / balance.gebaeudeKosten[i];
  if (anteil > balance.unterhaltAnteil * unterhaltVielfaches) {
    warn(
      `Gebäudestufe ${i + 1}: Unterhalt ist ${(anteil * 100).toFixed(2)} % der Baukosten, über dem ${String(unterhaltVielfaches).replace('.', ',')}-Fachen des Richtwerts (pruefungen.unterhaltVielfaches)`,
    );
  }
}

/* ---------- ID-Stabilität ---------- */
const lock = {
  research: research.map((n) => n.id),
  buildings: buildings.map((b) => b.id),
  ships: ships.map((s) => s.id),
  modules: modules.map((m) => m.id),
};
const lockPfad = 'data/ids.lock.json';
let altLock = null;
try {
  altLock = readJson(lockPfad);
} catch {
  altLock = null;
}
if (altLock) {
  for (const [art, ids] of Object.entries(lock)) {
    const jetzt = new Set(ids);
    for (const id of altLock[art] ?? []) {
      if (!jetzt.has(id)) fail(`ID "${id}" (${art}) steht in data/ids.lock.json, fehlt aber – Umbenennung bricht Spielstände`);
    }
  }
}
if (!CHECK && (!altLock || JSON.stringify(altLock) !== JSON.stringify(lock))) {
  writeFileSync(join(root, lockPfad), JSON.stringify(lock, null, 2) + '\n');
}

/* ---------- Abbruch ---------- */
for (const key of Object.keys(statDefs)) {
  if (!usedStats.has(key)) warn(`stats.json: "${key}" wird von keinem Projekt und keinem Gebäude verwendet`);
}
for (const w of warnings) console.warn('Hinweis: ' + w);
if (errors.length) {
  console.error(`VALIDIERUNG FEHLGESCHLAGEN (${errors.length} Fehler):`);
  for (const e of errors) console.error(' - ' + e);
  process.exit(1);
}

/* ---------- Kosten ---------- */
const buildingCost = (b) => balance.gebaeudeKosten[b.tier - 1];
const buildingUpkeep = (b) => balance.gebaeudeUnterhalt[b.tier - 1];


const prereqLabel = (n) => {
  const parts = prereqIds(n).map((id) => {
    const p = researchById.get(id);
    return `${lineById.get(p.line).titel} ${p.tier}`;
  });
  return parts.length ? parts.join(', ') : '—';
};

const table = (head, rows, align = []) =>
  [
    `| ${head.join(' | ')} |`,
    `|${head.map((_, i) => (align[i] === 'r' ? '---:' : '---')).join('|')}|`,
    ...rows.map((r) => `| ${r.join(' | ')} |`),
  ].join('\n');


/* ---------- Forschungsbaum ---------- */
const totalResearchCost = research.reduce((sum, n) => sum + researchCost(n), 0);
let md = `# Forschungsbaum\n\n${generated('data/research.json')}`;
md += `**${research.length} Forschungsprojekte** in ${meta.kategorien.length} Bereichen und ${meta.linien.length} Linien, Stufen 1–${maxTier}.\n\n`;
md += `Kosten: \`${balance.kostenBasis} × ${String(balance.kostenWachstum).replace('.', ',')}^(Stufe−1) × Bereichsfaktor\`, gerundet auf ${balance.kostenRundung} FP. Jedes Projekt setzt das vorherige Projekt derselben Linie voraus. Wirkungen stehen als Zahlen in \`stats\`; die Spalte *Wirkung* ist daraus mit \`data/stats.json\` gerendert. Prozentwerte ersetzen sich innerhalb einer Linie (es gilt der höchste erforschte Wert je Schlüssel) und addieren sich zwischen Linien – Einzelheiten in \`00_ueberblick.md\`, Abschnitt 8.1.\n\n`;

for (const cat of meta.kategorien) {
  const nodes = research.filter((n) => n.cat === cat.id);
  const sum = nodes.reduce((a, n) => a + researchCost(n), 0);
  md += `## ${cat.titel} (${cat.kurz}) – ${nodes.length} Projekte, ${de(sum)} FP\n\n`;
  for (const line of meta.linien.filter((l) => l.cat === cat.id)) {
    const ln = nodes.filter((n) => n.line === line.id).sort((a, b) => a.tier - b.tier);
    if (!ln.length) continue;
    const besitzer = raceOfLine(line.id);
    md += `### ${line.titel}${besitzer ? ` – ${raceById.get(besitzer).name}` : ''}\n\n`;
    md += table(
      ['Stufe', 'Projekt', 'Kosten', 'Wirkung', 'Voraussetzung'],
      ln.map((n) => [n.tier, `**${n.name}**`, researchCost(n), statText(n.stats), prereqLabel(n)]),
      ['r', '', 'r', '', ''],
    );
    md += '\n\n';
  }
}
writeText('design/01_forschungsbaum.md', md);

/* ---------- Gebäude ---------- */
const buildingTitles = { planet: 'Planetengebäude', orbital: 'Orbitalgebäude', system: 'Systemgebäude' };
let md2 = `# Gebäude\n\n${generated('data/buildings.json')}`;
md2 += `Die Stufe ist reiner Preisfaktor (Raster aus \`data/balance.json\`) und sagt nichts über die Stufe der benötigten Forschung aus. Die Wirkung \`forschung\` ist in **${balance.forschungEinheit}** angegeben. Wirkungen stehen als Zahlen in \`stats\`; jedes Gebäude trägt seine Werte einmal bei, verschiedene Gebäude addieren sich.\n\n`;
for (const cat of BUILDING_CATS) {
  const list = buildings
    .filter((b) => b.cat === cat)
    .sort((a, b) => a.tier - b.tier || a.id.localeCompare(b.id));
  md2 += `## ${buildingTitles[cat]} – ${list.length} Bauten\n\n`;
  md2 += table(
    ['Stufe', 'Gebäude', 'Rasse', 'Baukosten', 'Unterhalt', 'Wirkung', 'Tech-Voraussetzung', 'Beschreibung'],
    list.map((b) => [
      b.tier,
      `**${b.name}**`,
      b.race ?? '—',
      de(buildingCost(b)),
      de(buildingUpkeep(b)),
      statText(b.stats),
      researchById.get(b.req).name,
      b.desc,
    ]),
    ['r', '', '', 'r', 'r', '', '', ''],
  );
  md2 += '\n\n';
}
writeText('design/02_gebaeude.md', md2);

/* ---------- Schiffe ---------- */
let md3 = `# Schiffsklassen\n\n${generated('data/ships.json und data/races.json')}`;
md3 += `Die Listen sind Alternativen, keine Addition: Ein Reich spielt eine Rasse. Rollen und Slots entsprechen einander, die Bauweisen unterscheiden sich in Hülle, Panzerung, Schild und Preis.\n\n`;
for (const race of races) {
  const list = ships
    .filter((s) => (s.race ?? 'terran') === race.id)
    .sort((a, b) => a.tier - b.tier || a.cost - b.cost);
  md3 += `## ${race.name} (${race.kurz}) – ${list.length} Klassen\n\n${race.beschreibung}\n\n`;
  if (Object.keys(race.stats ?? {}).length) md3 += `Rassenwerte: ${statText(race.stats)}\n\n`;
  md3 += table(
    ['Klasse', 'Rolle', 'Stufe', 'Slots', 'Baukosten', 'Speed', 'Tech-Voraussetzung', 'Beschreibung'],
    list.map((s) => [`**${s.name}**`, s.role, s.tier, s.slots, de(s.cost), s.speed, researchById.get(s.req).name, s.desc]),
    ['', '', 'r', 'r', 'r', 'r', '', ''],
  );
  md3 += '\n\n';
}
writeText('design/03_schiffe.md', md3);
/* ---------- Module, Preise, Rassen-TTK ---------- */
const modulKosten = (m, tier) =>
  Math.round((m.kosten * Math.pow(balance.modulKostenWachstum, tier - 1)) / balance.kostenRundung) * balance.kostenRundung;

let md5 = `# Module, Preise und Rassen-TTK\n\n${generated('data/modules.json, data/balance.json und data/budget.json')}`;
md5 += `Module liegen zwischen Forschung und Rumpf: Die Forschung liefert den Stufenwert, das Modul kostet Slots, Credits und Masse. Der Modulpreis wächst mit der Stufe um ${String(balance.modulKostenWachstum).replace('.', ',')}. Masse zählt gegen die Traglast des Rumpfs (\`masse\` in \`data/ships.json\`, Richtwert 2,5 je Slot) – schwere Module kosten Platz, nicht nur Geld.\n\n`;
md5 += `## Katalog\n\n`;
md5 += table(
  ['Modul', 'Art', 'Rasse', 'Familie', 'Slots', 'Masse', 'Kosten (Stufe 1)', 'FP je Slot', 'Beschreibung'],
  modules.map((m) => [
    `**${m.name}**`,
    m.art,
    raceOfLine(m.familie) ? raceById.get(raceOfLine(m.familie)).kurz : '—',
    m.familie,
    m.slots,
    m.masse,
    de(m.kosten),
    Math.round(m.kosten / m.slots),
    m.desc,
  ]),
  ['', '', '', '', 'r', 'r', 'r', 'r', ''],
);
md5 += `\n\n## Preisregel\n\nDer Modulpreis ist gerechnet, nicht gewählt: \`kosten = Schaden(Stufe 1) / ${String(regel.schadenProCredit).replace('.', ',')} × (1 + ${String(regel.reichweiteGewicht).replace('.', ',')} × (Reichweite − 1))\`. Der Aufschlag bezahlt Reichweite, der Familienfaktor geht über den Schaden ein. Damit liegt jede Familie bei rund ${Math.round(regel.schadenProCredit * 1000)} Schaden je 1.000 FP, abzüglich des Reichweitenaufschlags – Laser zahlt für vier Bänder, Kinetik für eines. Der Generator prüft jedes Waffenmodul gegen diese Formel.`;
md5 += '\n\n## Schaden je 1.000 FP\n\n';
md5 += `Schaden pro Runde geteilt durch Modulkosten der Stufe, ohne Salven und Nachschaden. Hohe Stufen sind je Credit teurer: Sie sparen Slots, nicht Geld.\n\n`;
md5 += table(
  ['Familie', ...stufen.map((t) => `St. ${t}`)],
  Object.entries(budget.familien).map(([line, f]) => {
    const m = modules.find((x) => x.familie === line);
    return [
      `**${line}**`,
      ...stufen.map((t) => (m ? Math.round(((budget.schadenProRunde[t] * f.faktor) / modulKosten(m, t)) * 1000) : '—')),
    ];
  }),
  ['', ...stufen.map(() => 'r')],
);
md5 += '\n\n## Preis je Slot der Rümpfe\n\n';
md5 += table(
  ['Rasse', 'billigster je Slot', 'teuerster je Slot'],
  races.map((r) => {
    const list = ships.filter((s) => (s.race ?? 'terran') === r.id && s.slots > 0);
    const preise = list.map((s) => s.cost / s.slots);
    return [`**${r.name}**`, Math.round(Math.min(...preise)), Math.round(Math.max(...preise))];
  }),
  ['', 'r', 'r'],
);
md5 += `\n\n## Masse und Geschwindigkeit\n\nMasse ist keine Deko: Die effektive Geschwindigkeit sinkt mit der Beladung, \`speed_eff = speed × (1 − ${String(balance.masseGewicht).replace('.', ',')} × Masse / Traglast)\`. Voll beladen bleiben also ${Math.round((1 - balance.masseGewicht) * 100)} % der Nenngeschwindigkeit, halb beladen ${Math.round((1 - balance.masseGewicht / 2) * 100)} %. Schwere Module wie Kinetik (3) und Graviton (4) kosten damit Tempo, leichte wie Laser und Ion (1) nicht.\n\n`;
md5 += table(
  ['Rumpf', 'Slots', 'Speed', 'Traglast', 'Speed voll', 'Speed halb'],
  ships
    .filter((s) => s.slots >= 12)
    .sort((a, b) => b.slots - a.slots)
    .map((s) => [
      `**${s.name}**`,
      s.slots,
      s.speed,
      s.masse,
      (s.speed * (1 - balance.masseGewicht)).toFixed(1).replace('.', ','),
      (s.speed * (1 - balance.masseGewicht / 2)).toFixed(1).replace('.', ','),
    ]),
  ['', 'r', 'r', 'r', 'r', 'r'],
);
md5 += '\n\n## Rassen-TTK\n\n';
md5 += `Referenz: Stufe ${budget.referenz.tier}, ${Math.round(budget.referenz.slots * budget.referenz.waffenAnteil)} Waffenmodule, Trefferquote ${budget.referenz.trefferquote} %. Die Ziel-TTK steht in \`data/budget.json\` (\`rassenZielTtk\`); gerechnet wird mit Hülle, Panzerung und Schild der Referenzstufe und den Rassenwerten aus \`data/races.json\`. Die Schildregeneration ist nicht enthalten – echte Gefechte dauern bei Kristallin etwas länger.\n\n`;
md5 += table(
  ['Rasse', 'Hülle', 'Schild', 'Panzerung reduziert', 'TTK', 'Ziel'],
  races.map((r) => {
    const w = rassenWerte(r);
    return [
      `**${r.name}**`,
      Math.round(w.huelle),
      Math.round(w.schild),
      `${(w.dr * 100).toFixed(0)} %`,
      rassenTtk(r),
      budget.rassenZielTtk?.[r.id],
    ];
  }),
  ['', 'r', 'r', 'r', 'r', 'r'],
);
md5 += '\n';
writeText('design/05_module.md', md5);

/* ---------- Wirtschaft ---------- */
let md6 = `# Wirtschaftliche Plausibilität\n\n${generated('data/balance.json und data/buildings.json')}`;
md6 += `Kein Modell, sondern eine Rechnung: Unterhalt je Gebäudestufe gegen die Baukosten, dazu die Summe der Wirkungen je Stufe. Zeigt, ob große Gebäude billiger zu halten sind als kleine und wo die Erträge springen.\n\n`;
md6 += table(
  ['Stufe', 'Baukosten', 'Unterhalt', 'Unterhalt je 100 Baukosten'],
  balance.gebaeudeKosten.map((k, i) => [i + 1, de(k), de(balance.gebaeudeUnterhalt[i]), ((balance.gebaeudeUnterhalt[i] / k) * 100).toFixed(2)]),
  ['r', 'r', 'r', 'r'],
);
md6 += '\n\n';
const ertrag = {};
for (const b of buildings) {
  for (const [key, v] of Object.entries(b.stats ?? {})) {
    const def = statDefs[key];
    if (!def || def.art !== 'abs' || v <= 0) continue;
    ertrag[key] = ertrag[key] ?? [];
    ertrag[key].push(v);
  }
}
md6 += table(
  ['Ertragsschlüssel', 'Gebäude mit Wert', 'Summe', 'Höchstwert'],
  Object.entries(ertrag)
    .sort((a, b) => b[1].length - a[1].length)
    .map(([key, werte]) => [`**${statDefs[key].label}**`, werte.length, de(werte.reduce((a, c) => a + c, 0)), Math.max(...werte)]),
  ['', 'r', 'r', 'r'],
);
md6 += '\n';
writeText('design/06_wirtschaft.md', md6);

/* ---------- Rassen ---------- */
const modulFuer = (fam) => modules.find((m) => m.familie === fam);
const waffenFp = new Map(races.map((r) => [r.id, 0]));
for (const n of research) {
  const owner = raceOfLine(n.line);
  if (owner && owner !== 'rassen') waffenFp.set(owner, (waffenFp.get(owner) ?? 0) + researchCost(n));
}
const reichweiteText = (race) => {
  const werte = (waffenProRasse.get(race) ?? []).map((fam) => Math.min(budget.familien[fam].reichweite, 4));
  if (!werte.length) return '—';
  const min = Math.min(...werte);
  const max = Math.max(...werte);
  return min === max ? String(min) : `${min}–${max}`;
};

let md7 = `# Rassen\n\n${generated('data/races.json, data/meta.json, data/budget.json und data/research.json')}`;
md7 += `Drei Bauweisen, drei Doktrinen. Gemeinsam ist allen das Fundament – Hülle, Panzerung, Antrieb, Schilde, Wirtschaft. Getrennt ist alles, was schießt: Jede Rasse besitzt drei Waffenlinien, die keine andere erforschen kann, dazu einen Rassenweg und drei eigene Gebäude. Die Tabelle prüft, ob das aufgeht: **Schlagkraft** und **Forschungsinvestition** sind vergleichbar, die **Härte** ist bewusst nicht gleich.\n\n`;
md7 += `Schlagkraft heißt: bestes Modul der Rasse auf Stufe ${ref.tier} je Slot, multipliziert mit den Slots, die 1.000 Credits im Median an Rumpf kaufen. Das ist der Wert, der im Gefecht zählt – er lässt sich nicht durch teure Forschung erkaufen.\n\n`;
md7 += table(
  ['Rasse', 'Waffenlinien', 'Reichweite', 'Schaden je 1.000 Cr', 'TTK', 'Speed (Median)', 'Waffen-FP', 'Weg-FP', 'Abweichung'],
  races.map((r) => {
    const hulls = ships.filter((s) => (s.race ?? 'terran') === r.id);
    const speeds = hulls.map((s) => s.speed + (r.stats?.geschwindigkeit ?? 0)).sort((a, b) => a - b);
    const abw = rassenKampf.get(r.id).abweichung;
    return [
      `**${r.name}** (${r.kurz})`,
      (waffenProRasse.get(r.id) ?? []).join(', '),
      reichweiteText(r.id),
      Math.round(rassenKampf.get(r.id).jeCredit),
      rassenTtk(r),
      speeds[Math.floor(speeds.length / 2)],
      de(waffenFp.get(r.id) ?? 0),
      de(wegFp.get(r.id) ?? 0),
      `${abw > 0 ? '+' : ''}${(abw * 100).toFixed(1).replace('.', ',')} %`,
    ];
  }),
  ['', '', '', 'r', 'r', 'r', 'r', 'r', 'r'],
);
md7 += '\n';

for (const r of races) {
  const fams = waffenProRasse.get(r.id) ?? [];
  const eigen = buildings.filter((b) => b.race === r.id).sort((a, b) => a.tier - b.tier);
  const weg = research.filter((n) => n.line === r.zweig).sort((a, b) => a.tier - b.tier);
  const hulls = ships.filter((s) => (s.race ?? 'terran') === r.id);
  md7 += `\n## ${r.name} (${r.kurz}) – ${hulls.length} Klassen\n\n`;
  if (r.profil) md7 += `${r.profil}\n\n`;
  md7 += `Rassenwerte: ${Object.keys(r.stats ?? {}).length ? statText(r.stats) : '— die Basis'}\n\n`;
  md7 += `### Waffen\n\n`;
  md7 += table(
    ['Familie', 'Profil', 'Reichweite', 'Modul', 'Slots', `Schaden St. ${ref.tier}`, 'je Slot'],
    fams.map((fam) => {
      const f = budget.familien[fam];
      const m = modulFuer(fam);
      const schaden = budget.schadenProRunde[ref.tier] * f.faktor;
      return [
        `**${fam}**`,
        f.profil,
        f.reichweite === 99 ? 'unbegrenzt' : f.reichweite,
        m ? m.name : '—',
        m ? m.slots : '—',
        Math.round(schaden),
        m ? Math.round(schaden / m.slots) : '—',
      ];
    }),
    ['', '', 'r', '', 'r', 'r', 'r'],
  );
  md7 += `\n\n### Rassenweg: ${lineById.get(r.zweig)?.titel ?? r.zweig}\n\n`;
  md7 += table(
    ['Stufe', 'Projekt', 'Kosten', 'Wirkung'],
    weg.map((n) => [n.tier, `**${n.name}**`, de(researchCost(n)), statText(n.stats)]),
    ['r', '', 'r', ''],
  );
  md7 += `\n\n### Gebäude\n\n`;
  md7 += table(
    ['Gebäude', 'Stufe', 'Baukosten', 'Unterhalt', 'Wirkung', 'Tech'],
    eigen.map((b) => [`**${b.name}**`, b.tier, de(buildingCost(b)), de(buildingUpkeep(b)), statText(b.stats), researchById.get(b.req).name]),
    ['', 'r', 'r', 'r', '', ''],
  );
  const eigeneRollen = [...new Set(hulls.map((s) => s.role))];
  md7 += `\n\n${hulls.length} Schiffsklassen in ${eigeneRollen.length} Rollen (${eigeneRollen.join(', ')}). Die vollständigen Listen stehen in \`03_schiffe.md\`.\n`;
}

md7 += `## Die dokumentierte Asymmetrie\n\n`;
md7 += `Die Spalte *Abweichung* ist die einzige Zahl hier, die kein Gleichstand sein soll: Sie vergleicht Schlagkraft × TTK mit dem Mittel aller drei Rassen. Dass sie nicht null ist, ist entschieden, nicht übersehen – sie steht als Zahl samt Begründung in \`data/races.json\` (\`balance\`), und der Lauf prüft die Messung dagegen: erlaubt ist genau die deklarierte Abweichung ± \`budget.json → rassenBalance.luft\` (${Math.round(luft * 100)} Punkte) – ${races.map((r) => `${r.name} ${(r.balance?.abweichung ?? 0) >= 0 ? '+' : ''}${((r.balance?.abweichung ?? 0) * 100).toFixed(0)} %`).join(', ')}. Das gilt in beide Richtungen: Auch eine Messung, die näher an die Mitte rutscht als deklariert, bricht den Lauf ab – dann beschreibt die Begründung eine Asymmetrie, die es nicht mehr gibt. Eine stille Verschiebung ist damit ausgeschlossen.\n\n`;
for (const r of races) {
  const k = rassenKampf.get(r.id);
  md7 += `**${r.name}:** ${(k.abweichung * 100).toFixed(1).replace('.', ',')} % – ${r.balance?.grund ?? '—'}\n\n`;
}
const orgWerte = rassenWerte(raceById.get('organisch'));
const orgBedarf = Math.round(refSchaden * (1 - orgWerte.dr));
const orgAnteil = Math.round((orgBedarf / orgWerte.huelle) * 100);
const orgAbw = Math.abs(rassenKampf.get('organisch').abweichung) * 100;
md7 += `Zwei Dinge wurden bewusst **nicht** nachjustiert. Erstens Organisch: Die ${orgAbw.toFixed(1).replace('.', ',')} % kommen allein aus der Härte, die Schlagkraft je Credit ist die höchste von allen dreien (${Math.round(rassenKampf.get('organisch').jeCredit)}). Die Heilung deckt die Lücke nicht – für TTK ${budget.rassenZielTtk.organisch + 1} bräuchte die Rasse rund ${de(orgBedarf)} Hüllenpunkte Reparatur je Runde, ${orgAnteil} % ihrer Hülle. Zweitens Kristallin: Der Aufpreis ist der Preis für die Härte, und ein Eingriff an den Familienfaktoren würde die Preisregel aushebeln – Plasma mit Laser-Faktor wäre bei kürzerer Reichweite gleich stark und zusätzlich mit Nachschaden. Wer die Abweichung wirklich verkleinern will, dreht an \`budget.json → rassenZielTtk\` (Härte) oder an den Rumpfpreisen (Slots je Credit) und zieht \`balance\` in \`races.json\` nach.\n`;
writeText('design/07_rassen.md', md7);



/* ---------- Bericht ---------- */
console.log(`OK: ${research.length} Forschungen, ${buildings.length} Gebäude, ${ships.length} Schiffsklassen, ${modules.length} Module.`);
console.log(`Forschungsbaum gesamt: ${de(totalResearchCost)} FP.`);
for (const cat of meta.kategorien) {
  const n = research.filter((x) => x.cat === cat.id).length;
  console.log(`  ${cat.titel.padEnd(28)} ${String(n).padStart(3)}`);
}
console.log(
  `  Gebäude                      ${String(buildings.length).padStart(3)} (${BUILDING_CATS.map((c) => `${c} ${buildings.filter((b) => b.cat === c).length}`).join(', ')})`,
);
// Die Balance-Zeile nennt Messung und Absicht je Rasse – beides aus Daten – und die Toleranz dazwischen.
const balanceZeile = races
  .map((r) => {
    const abw = rassenKampf.get(r.id)?.abweichung ?? 0;
    const dok = r.balance?.abweichung ?? 0;
    return `${r.kurz} ${abw >= 0 ? '+' : ''}${(abw * 100).toFixed(1).replace('.', ',').replace(',0', '')} % (dok. ${dok >= 0 ? '+' : ''}${(dok * 100).toFixed(0)} %)`;
  })
  .join(' · ');
console.log(`  Rassenbalance                ${balanceZeile} · Toleranz ±${(luft * 100).toFixed(0)} Punkte`);
if (warnings.length) console.log(`${warnings.length} Hinweis(e) – siehe oben.`);
else console.log('Keine Hinweise.');
if (CHECK) {
  const abweichend = [];
  for (const [datei, inhalt] of geschrieben) {
    let alt = null;
    try {
      alt = readFileSync(join(root, datei), 'utf8');
    } catch {
      alt = null;
    }
    if (alt !== inhalt) abweichend.push(datei);
  }
  if (abweichend.length) {
    console.error(`Dokumente veraltet (${abweichend.length}): ${abweichend.join(', ')}`);
    process.exit(1);
  }
  console.log('Dokumente aktuell.');
}

