// Integration test with the local research checkout. All writes stay in a fresh temp tree.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const { spawnSync } = require('node:child_process');
const { test } = require('node:test');
const root = path.resolve(__dirname, '..');
const upstream = path.join(root, 'history-data', 'upstream');
const converter = path.join(__dirname, 'convert-jiangshan.cjs');
const read = file => JSON.parse(fs.readFileSync(file, 'utf8'));

test('research conversion preserves geometry, isolates optional layers and protects previous output', {
  skip: !fs.existsSync(path.join(upstream, 'assets', 'audio')) && 'requires the complete local upstream checkout',
}, t => {
  const temp = fs.mkdtempSync(path.join(os.tmpdir(), 'history-conversion-'));
  t.after(() => fs.rmSync(temp, { recursive: true, force: true }));
  const out = path.join(temp, 'atlas data');
  const run = (source, destination, ...options) => {
    const result = spawnSync(process.execPath, [converter, '--upstream', source, '--out', destination, ...options],
      { cwd: temp, encoding: 'utf8' });
    if (result.error) throw result.error;
    return result;
  };
  const layer = name => read(path.join(out, 'layers', `${name}.geojson`)).features;
  const full = run(upstream, out, '--with-prefectures', '--with-terrain', '--with-audio');
  assert.equal(full.status, 0, full.stderr);
  const manifest = read(path.join(out, 'manifest.json'));
  assert.ok(manifest.counts.featureLayers.prefecture > 0);
  assert.ok(fs.existsSync(path.join(out, 'assets', 'terrain_relief.webp')));
  assert.ok(fs.existsSync(path.join(out, 'assets', 'audio', 'liu_shui.mp3')));
  const areas = layer('modern_province_areas');
  const lines = layer('modern_provinces');
  assert.equal(lines.length, areas.length);
  assert.ok(lines.some(f => f.properties.maritime && f.geometry.coordinates.length));
  for (const [i, line] of lines.entries()) {
    assert.equal(line.properties.code, areas[i].properties.code);
    assert.equal(line.geometry.type, 'MultiLineString');
    assert.deepEqual(line.geometry.coordinates, areas[i].geometry.coordinates.flat());
    for (const ring of line.geometry.coordinates) assert.ok(ring.every(p => p.length === 2 && p.every(Number.isFinite)));
  }
  assert.ok(!layer('modern_province_labels').some(f => f.properties.code === '100000_JD'));
  for (const lake of layer('hydro_lakes')) {
    for (const [ring] of lake.geometry.coordinates) {
      assert.ok(ring.length >= 4);
      assert.deepEqual(ring[0], ring.at(-1));
    }
  }
  const broken = path.join(temp, 'broken');
  fs.mkdirSync(path.join(broken, 'data', 'atlas'), { recursive: true });
  fs.writeFileSync(path.join(broken, 'data', 'atlas', 'index.json'), '{}');
  assert.match(run(broken, out).stderr, /Missing reference exporter/);
  assert.deepEqual(read(path.join(out, 'manifest.json')), manifest);
  assert.match(run(upstream, broken).stderr, /unrelated directory/);
  assert.match(run(broken, path.join(broken, 'subdir')).stderr, /overlaps/);
  const reduced = run(upstream, out);
  assert.equal(reduced.status, 0, reduced.stderr);
  const next = read(path.join(out, 'manifest.json'));
  assert.equal(next.counts.snapshots, manifest.counts.snapshots);
  assert.equal(next.localOnly.chgisPrefectures, false);
  assert.equal(next.counts.featureLayers.prefecture, undefined);
  assert.equal(fs.existsSync(path.join(out, 'assets')), false);
  assert.match(next.licences.modernProvinces, /^Included/);
  const backups = fs.readdirSync(temp).filter(n => n.startsWith('atlas data.previous-'));
  assert.equal(backups.length, 1);
  assert.deepEqual(read(path.join(temp, backups[0], 'dataset', 'manifest.json')), manifest);
  assert.ok(!fs.readdirSync(temp).some(n => n.includes('.stage-')));
  t.diagnostic(JSON.stringify({ snapshots: manifest.counts.snapshots, prefectures: manifest.counts.featureLayers.prefecture,
    rings: lines.flatMap(f => f.geometry.coordinates).length, lakes: layer('hydro_lakes').length }));
});
