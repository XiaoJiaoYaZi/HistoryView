/**
 * Build the static Chinese-name -> pinyin index used by the history search.
 * Requires pinyin-pro (MIT), e.g.:
 *   npm install --prefix build-qt6/pinyin-tools pinyin-pro@3.29.5
 *   node scripts/build-history-pinyin.cjs
 */
const fs = require('node:fs');
const path = require('node:path');

const root = path.resolve(__dirname, '..');
const converted = path.join(root, 'history-data', 'converted');
const tools = process.argv[2] || path.join(root, 'build-qt6', 'pinyin-tools', 'node_modules', 'pinyin-pro');
let pinyin;
try {
  ({ pinyin } = require(tools));
} catch (error) {
  console.error('pinyin-pro is not available; install it under build-qt6/pinyin-tools first.');
  throw error;
}

const names = new Set();
function add(value) {
  if (typeof value !== 'string') return;
  const text = value.trim();
  if (text && /\p{Script=Han}/u.test(text)) names.add(text);
}
function readJson(file) {
  return JSON.parse(fs.readFileSync(file, 'utf8'));
}
function addFeatures(collection) {
  for (const feature of collection.features || []) {
    const p = feature.properties || {};
    // CHGIS/Hartwell prefecture titles are local-only and must not be copied
    // into the local search index.
    if (p.layer === 'prefecture') continue;
    for (const key of ['title', 'label', 'ancient', 'modern', 'name']) add(p[key]);
  }
}

for (const dynasty of readJson(path.join(converted, 'dynasties.json'))) add(dynasty.title);
for (const directory of ['snapshots', 'layers']) {
  const full = path.join(converted, directory);
  if (!fs.existsSync(full)) continue;
  for (const name of fs.readdirSync(full).filter((file) => file.endsWith('.geojson'))) {
    addFeatures(readJson(path.join(full, name)));
  }
}
for (const name of ['settlements.geojson', 'passes.geojson', 'hydro_labels.geojson']) {
  const file = path.join(converted, 'layers', name);
  if (fs.existsSync(file)) addFeatures(readJson(file));
}
for (const profile of readJson(path.join(converted, 'content', 'polity_profiles.json'))) {
  add(profile.zh);
  for (const value of [...(profile.titles || []), ...(profile.aliases || [])]) add(value);
}
for (const person of readJson(path.join(converted, 'content', 'person_profiles.json'))) {
  add(person.zh);
  add(person.courtesyZh);
  for (const value of person.aliases || []) add(value);
}
for (const topic of readJson(path.join(converted, 'content', 'featured_topics.json'))) {
  add(topic.titleZh);
  add(topic.categoryZh);
  add(topic.shortZh);
  for (const value of topic.keywords || []) add(value);
}
for (const place of readJson(path.join(converted, 'content', 'place_gazetteer.json'))) {
  add(place.name);
  add(place.modern);
  for (const value of place.aliases || []) add(value);
}
for (const city of readJson(path.join(converted, 'content', 'city_lore.json'))) {
  add(city.modern);
}

const entries = {};
for (const name of [...names].sort()) {
  const value = pinyin(name, {toneType: 'none', type: 'string', v: true})
    .toLowerCase()
    .replace(/[^a-z0-9]/g, '');
  if (value) entries[name] = value;
}
const target = path.join(root, 'history-data', 'history-name-pinyin.json');
fs.writeFileSync(target, JSON.stringify(entries, null, 0) + '\n', 'utf8');
console.log(`Wrote ${Object.keys(entries).length} pinyin entries to ${target}`);
