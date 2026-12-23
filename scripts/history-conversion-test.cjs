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
    const result = spawnSync(process.execPath, [converter, '--upstream', source, '--out', destination, '--extended-research', ...options],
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

test('historical preview rejects optional research layers before opening any inputs', () => {
  for (const option of ['--with-prefectures', '--with-audio']) {
    const result = spawnSync(process.execPath, [converter, option], { encoding: 'utf8' });
    assert.equal(result.status, 1);
    assert.match(result.stderr, /cannot be combined/);
  }
});

const researchSource = process.env.HISTORYVIEW_JIANGSHAN_SOURCE;
test('historical preview excludes modern and prefecture layers and preserves all phases', {
  skip: !researchSource && 'set HISTORYVIEW_JIANGSHAN_SOURCE to a trusted local research checkout',
}, t => {
  const temp = fs.mkdtempSync(path.join(os.tmpdir(), 'history-periods-'));
  t.after(() => fs.rmSync(temp, { recursive: true, force: true }));
  const out = path.join(temp, 'preview');
  const run = (...flags) => spawnSync(process.execPath,
    [converter, '--upstream', researchSource, '--out', out, ...flags], { encoding: 'utf8' });
  const terrain = fs.existsSync(path.join(researchSource, 'assets', 'terrain_relief.webp'));
  const result = run(...(terrain ? ['--with-terrain'] : []));
  assert.equal(result.status, 0, result.stderr);
  const manifest = read(path.join(out, 'manifest.json'));
  assert.deepEqual(manifest.coverage.years, [-403, 1948]);
  assert.deepEqual(Object.keys(manifest.counts.featureLayers).sort(), ['polity', 'region']);
  assert.equal(manifest.counts.snapshots, 230);
  assert.equal(manifest.counts.terrain, terrain);
  assert.equal(manifest.localOnly.chgisPrefectures, false);
  assert.equal(manifest.counts.modernReference.hydroPaleoSea, 9);
  assert.equal(manifest.counts.modernReference.hydroRivers, 198);
  assert.equal(manifest.counts.dynasties, 17);
  assert.equal(manifest.counts.emptySnapshots, 0);
  assert.equal(fs.existsSync(path.join(out, 'snapshots', 's_prc.geojson')), false);
  for (const key of ['modern_provinces', 'modern_province_areas', 'modern_province_labels', 'neighbors'])
    assert.deepEqual(read(path.join(out, 'layers', key + '.geojson')).features, []);
  const dynasties = read(path.join(out, 'dynasties.json'));
  assert.equal(dynasties.find(d => d.key === 'xijin').phases.at(-1).until, 317);
  assert.equal(dynasties.at(-1).phases.at(-1).until, 1949);
  for (const file of ['person_profiles.json', 'person_details.json']) {
    const entries = Object.values(read(path.join(out, 'content', file)));
    assert.ok(entries.every(p => p.dynastyKey !== 'prc' && (p.stops || []).every(s => s.year <= 1948)));
  }
  assert.match(run('--extended-research', '--modern-events', 'events.json').stderr, /Conflicting dataset modes/);
  assert.match(run('--historical-only').stderr, /unrelated directory|new output directory/);
  assert.match(run().stderr, /unrelated directory/);
  assert.match(run('--extended-research').stderr, /unrelated directory/);
  assert.match(run('--extended-research', '--historical-only').stderr, /Conflicting dataset modes/);
  assert.deepEqual(read(path.join(out, 'manifest.json')), manifest);
});
