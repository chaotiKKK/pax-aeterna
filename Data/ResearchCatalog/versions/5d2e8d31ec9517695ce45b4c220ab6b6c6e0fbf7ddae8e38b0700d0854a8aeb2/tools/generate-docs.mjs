import { readFileSync, writeFileSync, mkdirSync } from 'node:fs';
import { dirname, resolve, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const root = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const readJson = (p) => JSON.parse(readFileSync(join(root, p), 'utf8'));
const writeText = (p, s) => {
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
const statDefs = readJson('data/stats.json');
const budget = readJson('data/budget.json');

const errors = [];
const warnings = [];
const fail = (m) => errors.push(m);
const warn = (m) => warnings.push(m);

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
  } else if (def.art === 'pct' && def.ueberLinien !== 'summe') {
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
  bomber: 'jaeger',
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
  requireText(b, ['id', 'cat', 'name', 'req'], label);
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
const shipIds = new Set();
for (const s of ships) {
  const label = s.id ?? '(Schiff ohne id)';
  requireText(s, ['id', 'name', 'role', 'desc', 'req'], label);
  requireInt(s, 'tier', 1, maxTier, label);
  for (const f of ['slots', 'cost', 'speed']) requireNumber(s, f, label);
  if (s.id !== undefined) {
    if (shipIds.has(s.id)) fail(`Doppelte Schiffs-ID: ${s.id}`);
    shipIds.add(s.id);
  }
  if (!researchById.has(s.req)) fail(`${label}: Tech "${s.req}" existiert nicht`);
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

const waffenFamilien = Object.entries(budget.familien).map(([line, f]) => ({ line, ...f }));

for (const n of research) {
  for (const fam of waffenFamilien) {
    const value = n.stats?.[fam.schadensSchluessel];
    if (typeof value !== 'number') continue;
    const salven = n.stats[fam.schadensSchluessel.replace('Schaden', 'Salven')] ?? 1;
    const ist = value * salven;
    const soll = ladder[n.tier] * fam.faktor;
    if (Math.abs(ist / soll - 1) > 0.2) {
      fail(
        `${n.id}: ${fam.schadensSchluessel} ergibt ${Math.round(ist)} SP/Runde, Budget für Stufe ${n.tier} sind ${Math.round(soll)} (±20 %)`,
      );
    }
  }
  if (n.id.startsWith('sch_deflektor_')) {
    const hull = research.find((h) => h.line === 'huelle' && h.tier === n.tier);
    if (!hull) continue;
    const soll = hull.stats.huelle * budget.kampf.schildAnteilDerHuelle;
    if (Math.abs(n.stats?.schildStaerke / soll - 1) > 0.1) {
      fail(`${n.id}: Schildstärke ${n.stats?.schildStaerke} weicht vom Budget ${Math.round(soll)} ab (±10 %)`);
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
const stufe8 = 8;
const linieFp = stufen.filter((t) => t <= stufe8).reduce((s, t) => s + kostenFormel(t, 1), 0);
const zweigFp = research
  .filter((n) => n.cat === 'waffen' && n.tier <= stufe8)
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
  `**Zeitgefühl:** Das Spiel läuft in Echtzeit, Zeiten stehen deshalb in Minuten und Stunden. Alle Zahlen hier sind **kumuliert**: die Summe der Projekte von Stufe 1 bis zur genannten Stufe, nicht der Preis des teuersten Einzelprojekts. Eine Waffenlinie bis Stufe ${stufe8} kostet so ${de(linieFp)} FP – mit einem Startlabor (${labor} FP/min) ${dauert(linieFp, labor)}, mit zehn Laboren (${klein} FP/min) ${dauert(linieFp, klein)}, mit zehn Forschungszentren (${gross} FP/min) ${dauert(linieFp, gross)}.`,
  '',
  `Eine Linie taugt deshalb nicht als Maßstab für das Endgame: Der ganze Waffenzweig – alle Linien der Waffentechnik bis Stufe ${stufe8} – kostet kumuliert **${de(zweigFp)} FP**, also ${dauert(zweigFp, klein)} bei ${klein} FP/min und ${dauert(zweigFp, gross)} bei ${gross} FP/min. Wer oben ankommen will, forscht quer durch die Bereiche; der komplette Baum kostet ${de(baumFp)} FP.`,
  '',
  `Die Spanne ist so groß, weil die Kosten je Stufe um ${String(balance.kostenWachstum).replace('.', ',')} wachsen, die Laborproduktion aber nur linear: Wer seine Labore aufrüstet, verkürzt die Forschungszeit im selben Verhältnis.`,
  '',
  generated('data/balance.json, data/research.json und data/buildings.json').trimEnd(),
];

// Beide Blöcke in design/00_ueberblick.md: Alles zwischen den Marken wird bei jedem Lauf ersetzt,
// alles außerhalb bleibt Handarbeit.
const ziel = 'design/00_ueberblick.md';
const vorher = readFileSync(join(root, ziel), 'utf8');
let ueberblick = vorher;
for (const [name, zeilen] of Object.entries({ kosten: kostenBlock, zeit: zeitBlock })) {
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
    md += `### ${line.titel}\n\n`;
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
    ['Stufe', 'Gebäude', 'Baukosten', 'Unterhalt', 'Wirkung', 'Tech-Voraussetzung'],
    list.map((b) => [b.tier, `**${b.name}**`, de(buildingCost(b)), de(buildingUpkeep(b)), statText(b.stats), researchById.get(b.req).name]),
    ['r', '', 'r', 'r', '', ''],
  );
  md2 += '\n\n';
}
writeText('design/02_gebaeude.md', md2);

/* ---------- Schiffe ---------- */
let md3 = `# Schiffsklassen\n\n${generated('data/ships.json')}`;
md3 += table(
  ['Klasse', 'Rolle', 'Stufe', 'Slots', 'Baukosten', 'Speed', 'Tech-Voraussetzung', 'Beschreibung'],
  [...ships]
    .sort((a, b) => a.tier - b.tier || a.cost - b.cost)
    .map((s) => [`**${s.name}**`, s.role, s.tier, s.slots, de(s.cost), s.speed, researchById.get(s.req).name, s.desc]),
  ['', '', 'r', 'r', 'r', 'r', '', ''],
);
md3 += '\n';
writeText('design/03_schiffe.md', md3);

/* ---------- Bericht ---------- */
console.log(`OK: ${research.length} Forschungen, ${buildings.length} Gebäude, ${ships.length} Schiffsklassen.`);
console.log(`Forschungsbaum gesamt: ${de(totalResearchCost)} FP.`);
for (const cat of meta.kategorien) {
  const n = research.filter((x) => x.cat === cat.id).length;
  console.log(`  ${cat.titel.padEnd(28)} ${String(n).padStart(3)}`);
}
console.log(
  `  Gebäude                      ${String(buildings.length).padStart(3)} (${BUILDING_CATS.map((c) => `${c} ${buildings.filter((b) => b.cat === c).length}`).join(', ')})`,
);
if (warnings.length) console.log(`${warnings.length} Hinweis(e) – siehe oben.`);
