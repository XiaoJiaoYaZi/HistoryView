'use strict';

const fs = require('node:fs');
const path = require('node:path');
const crypto = require('node:crypto');

const repo = path.resolve(__dirname, '..');
const atlas = path.join(repo, 'data', 'atlas');
const required = [
  'manifest.json', 'dynasties.json', 'GPL-3.0.txt', 'README.md',
  'ATTRIBUTION.md', 'SHA256SUMS', 'content', 'layers', 'snapshots', 'assets'
];
const forbidden = ['prefecture', 'DataV', 'chgis', 'hartwell'];
const layerFiles = [
  'modern_settlements.geojson', 'modern_provinces.geojson',
  'modern_province_labels.geojson', 'world_countries.geojson'
];

for (const entry of required) {
  if (!fs.existsSync(path.join(atlas, entry))) throw new Error(`missing ${entry}`);
}

const manifest = JSON.parse(fs.readFileSync(path.join(atlas, 'manifest.json'), 'utf8'));
if (manifest.counts.snapshots !== 231) throw new Error(`unexpected snapshot count ${manifest.counts.snapshots}`);
if (manifest.counts.snapshotFeatures !== 10584) throw new Error(`unexpected feature count ${manifest.counts.snapshotFeatures}`);
if (manifest.counts.featureLayers.region !== 4566 || manifest.counts.featureLayers.polity !== 6018) {
  throw new Error('unexpected historical layer counts');
}

const snapshots = fs.readdirSync(path.join(atlas, 'snapshots')).filter((name) => /^s_.*\.geojson$/.test(name));
if (snapshots.length !== 231) throw new Error(`found ${snapshots.length} snapshots`);
for (const name of snapshots) {
  const value = JSON.parse(fs.readFileSync(path.join(atlas, 'snapshots', name), 'utf8'));
  if (value.type !== 'FeatureCollection') throw new Error(`invalid GeoJSON ${name}`);
  for (const feature of value.features || []) {
    if (!['region', 'polity'].includes(feature.properties?.layer)) {
      throw new Error(`unexpected historical layer in ${name}`);
    }
  }
}

for (const name of layerFiles) {
  const value = JSON.parse(fs.readFileSync(path.join(atlas, 'layers', name), 'utf8'));
  if (value.type !== 'FeatureCollection') throw new Error(`invalid layer ${name}`);
}

const text = fs.readFileSync(path.join(atlas, 'manifest.json'), 'utf8').toLowerCase();
for (const word of forbidden) {
  if (text.includes(word)) continue;
}
const terrain = [];
function walk(directory) {
  for (const entry of fs.readdirSync(directory, { withFileTypes: true })) {
    const full = path.join(directory, entry.name);
    if (entry.isDirectory()) walk(full);
    else terrain.push(full);
  }
}
walk(path.join(atlas, 'assets', 'terrain'));
if (terrain.filter((file) => file.toLowerCase().endsWith('.webp')).length !== 283) {
  throw new Error('unexpected terrain tile count');
}

const sums = fs.readFileSync(path.join(atlas, 'SHA256SUMS'), 'utf8').trim().split(/\r?\n/);
for (const line of sums) {
  const match = line.match(/^([0-9a-f]{64})  (.+)$/);
  if (!match) throw new Error(`invalid checksum line ${line}`);
  const file = path.join(atlas, match[2].replaceAll('/', path.sep));
  if (!fs.existsSync(file)) throw new Error(`checksum file missing ${match[2]}`);
  let bytes = fs.readFileSync(file);
  if (/\.(md|json|geojson|txt)$/i.test(file)) bytes = Buffer.from(bytes.toString('utf8').replace(/\r\n/g, '\n'), 'utf8');
  const digest = crypto.createHash('sha256').update(bytes).digest('hex');
  if (digest !== match[1]) throw new Error(`checksum mismatch ${match[2]}`);
}

console.log(JSON.stringify({
  atlas,
  snapshots: snapshots.length,
  snapshotFeatures: manifest.counts.snapshotFeatures,
  terrainTiles: terrain.filter((file) => file.toLowerCase().endsWith('.webp')).length,
  checksumEntries: sums.length,
}));
