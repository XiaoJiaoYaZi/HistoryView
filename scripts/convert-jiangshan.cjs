#!/usr/bin/env node
/**
 * Local research conversion pipeline for the Jiangshan Atlas (江山时序).
 *
 * Reads a checkout of https://github.com/DeanChensj/jiangshan-map and
 * produces the dataset expected by HistoryView:
 *
 *   history-data/historical/
 *     manifest.json
 *     dynasties.json
 *     snapshots/<snapshot-key>.geojson
 *     layers/{corridors,settlements,milestones,neighbors}.geojson
 *     layers/hydro_*.geojson
 *     ATTRIBUTION.md
 *
 * Geometry extraction delegates to the upstream repository's own
 * scripts/export_geojson.js (standard RFC 7946 output; the prefecture layer
 * is excluded by default and can be enabled for local academic use only).
 * None of the upstream files are copied into this
 * repository; the output stays under the gitignored history-data/ directory.
 */
'use strict';

const fs = require('fs');
const path = require('path');
const vm = require('vm');
const { execFileSync } = require('child_process');

const ROOT = path.resolve(__dirname, '..');

function readLocalMilestones() {
  const file = path.join(ROOT, 'history-data', 'history-modern-milestones.json');
  return fs.existsSync(file) ? JSON.parse(fs.readFileSync(file, 'utf8')) : {};
}

function parseArgs(argv) {
  let upstream = path.join(ROOT, 'history-data', 'upstream');
  let out;
  let withPrefectures = false;
  let withTerrain = false;
  let withAudio = false;
  let historicalOnly = true;
  let explicitHistorical = false;
  let modernEvents;
  for (let i = 0; i < argv.length; i++) {
    const arg = argv[i];
    if (arg === '--upstream' && argv[i + 1]) upstream = path.resolve(argv[++i]);
    else if (arg === '--out' && argv[i + 1]) out = path.resolve(argv[++i]);
    else if (arg === '--modern-events' && argv[i + 1]) modernEvents = path.resolve(argv[++i]);
    else if (arg === '--historical-only') explicitHistorical = true;
    else if (arg === '--extended-research') historicalOnly = false;
    else if (arg === '--with-prefectures') withPrefectures = true;
    else if (arg === '--with-terrain') withTerrain = true;
    else if (arg === '--with-audio') withAudio = true;
    else if (arg === '--help' || arg === '-h') {
      console.log('Usage: node scripts/convert-jiangshan.cjs [--upstream <dir>] [--out <dir>]');
      console.log('  --historical-only   default: 403 BCE to 1948, no prefectures or modern provinces');
      console.log('  --modern-events <json>  extend the timeline with events only, without modern boundaries');
      console.log('  --extended-research opt into the separate legacy dataset with modern layers');
      console.log('  --with-prefectures  include CHGIS/Hartwell prefectures for local academic use only');
      console.log('  --with-terrain      copy local terrain_relief.webp for the optional terrain layer');
      console.log('  --with-audio        copy local guqin recordings for research only');
      console.log('  Historical output requires a new directory. Legacy output retains a sibling backup.');
      process.exit(0);
    } else {
      throw new Error(`Unknown argument: ${arg}`);
    }
  }
  if (!historicalOnly && (explicitHistorical || modernEvents)) throw new Error('Conflicting dataset modes');
  if (historicalOnly && (withPrefectures || withAudio))
    throw new Error('--historical-only cannot be combined with prefectures or audio');
  out ??= path.join(ROOT, 'history-data', historicalOnly ? 'historical' : 'converted');
  return { upstream, out, withPrefectures, withTerrain, withAudio, historicalOnly, modernEvents };
}

function copyDirFiles(src, dst, filter = () => true) {
  fs.mkdirSync(dst, { recursive: true });
  for (const name of fs.readdirSync(src)) {
    const from = path.join(src, name);
    const to = path.join(dst, name);
    if (!fs.statSync(from).isFile() || !filter(name)) continue;
    fs.copyFileSync(from, to);
  }
}

function loadDynasties(upstream) {
  const mapDataPath = path.join(upstream, 'js', 'map_data.js');
  if (!fs.existsSync(mapDataPath)) throw new Error(`Missing ${mapDataPath}`);
  const sandbox = { window: {} };
  vm.createContext(sandbox);
  vm.runInContext(fs.readFileSync(mapDataPath, 'utf8'), sandbox, { filename: 'map_data.js' });
  const raw = sandbox.window.DYNASTY_DATA;
  if (!Array.isArray(raw) || raw.length === 0) throw new Error('DYNASTY_DATA not found in upstream js/map_data.js');
  return raw.map((d) => ({
    key: d.key,
    title: d.title,
    badge: d.badge,
    fromYear: d.fromYear,
    toYear: d.toYear,
    focusYear: d.focusYear,
    tint: d.tint,
    seat: d.seat,
    summary: d.summary,
    phases: Array.isArray(d.phases)
      ? d.phases.map((p) => ({ until: p.until, snap: p.snap, overview: p.overview || '' }))
      : [],
    milestoneCount: Array.isArray(d.milestones) ? d.milestones.length : 0,
    settlementCount: Array.isArray(d.settlements) ? d.settlements.length : 0,
  }));
}

function extendPrcMilestones(upstream, layerOut, supplement) {
  const sandbox = { window: {} };
  vm.createContext(sandbox);
  vm.runInContext(fs.readFileSync(path.join(upstream, 'js', 'map_data.js'), 'utf8'), sandbox, {
    filename: 'map_data.js',
  });
  const prc = (sandbox.window.DYNASTY_DATA || []).find((d) => d.key === 'prc');
  const modern = supplement ? JSON.parse(fs.readFileSync(supplement, 'utf8')) : readLocalMilestones();
  if (supplement && (!prc?.milestones?.length || !Number.isInteger(modern.coverageEndYear) ||
      !Array.isArray(modern.events) || !modern.events.length)) throw new Error('Invalid modern chronology');
  const milestonesPath = path.join(layerOut, 'milestones.geojson');
  if (!fs.existsSync(milestonesPath)) throw new Error(`Missing ${milestonesPath}`);
  const collection = JSON.parse(fs.readFileSync(milestonesPath, 'utf8'));
  const seenYears = new Set(
    collection.features
      .filter((feature) => feature.properties && feature.properties.dynasty === 'prc')
      .map((feature) => feature.properties.year)
  );
  const add = (year, headline, headlineEn, site, siteEn, coord, source) => {
    if (supplement && (!Number.isInteger(year) || year < 1949 || year > modern.coverageEndYear ||
        seenYears.has(year) || !headline || !site || !Array.isArray(coord) || coord.length !== 2 ||
        !coord.every(Number.isFinite) || Math.abs(coord[0]) > 180 || Math.abs(coord[1]) > 90))
      throw new Error(`Invalid or duplicate modern milestone: ${year}`);
    if (!Array.isArray(coord) || coord.length !== 2 || seenYears.has(year)) return;
    seenYears.add(year);
    const properties = {
      dynasty: 'prc',
      year,
      headline,
      headline_en: headlineEn || '',
      site,
      site_en: siteEn || '',
    };
    if (source) properties.source = source;
    collection.features.push({
      type: 'Feature',
      properties,
      geometry: { type: 'Point', coordinates: coord },
    });
  };
  for (const m of (prc && prc.milestones) || [])
    add(m.year, m.headline, '', m.site, '', m.coord, supplement ? '江山时序 Jiangshan Atlas · js/map_data.js' : '');
  for (const m of modern.events || []) {
    if (supplement && (!m.source || !m.headlineEn || !m.siteEn)) throw new Error(`Incomplete modern milestone: ${m.year}`);
    add(m.year, m.headline, m.headlineEn, m.site, m.siteEn, m.coord, m.source);
  }
  fs.writeFileSync(milestonesPath, JSON.stringify(collection), 'utf8');
  return {
    count: collection.features.filter((feature) => feature.properties.dynasty === 'prc').length,
    coverageEndYear: modern.coverageEndYear || (prc ? prc.toYear : 1948),
  };
}

function enrichMilestoneSiteCoords(upstream, layerOut) {
  const sandbox = { window: {} };
  vm.createContext(sandbox);
  vm.runInContext(fs.readFileSync(path.join(upstream, 'js', 'map_data.js'), 'utf8'), sandbox, {
    filename: 'map_data.js',
  });
  const multiSite = new Map();
  for (const dynasty of sandbox.window.DYNASTY_DATA || []) {
    for (const milestone of dynasty.milestones || []) {
      if (Array.isArray(milestone.siteCoords) && milestone.siteCoords.length > 1) {
        multiSite.set(`${dynasty.key}|${milestone.year}|${milestone.headline}`, milestone.siteCoords);
      }
    }
  }
  const milestonesPath = path.join(layerOut, 'milestones.geojson');
  if (!fs.existsSync(milestonesPath)) return 0;
  const collection = JSON.parse(fs.readFileSync(milestonesPath, 'utf8'));
  let enriched = 0;
  for (const feature of collection.features) {
    const properties = feature.properties || {};
    const coords = multiSite.get(`${properties.dynasty}|${properties.year}|${properties.headline}`);
    if (coords) {
      properties.siteCoords = coords;
      feature.properties = properties;
      ++enriched;
    }
  }
  fs.writeFileSync(milestonesPath, JSON.stringify(collection), 'utf8');
  return enriched;
}

function extendPrcSettlements(upstream, layerOut) {
  const sandbox = { window: {} };
  vm.createContext(sandbox);
  vm.runInContext(fs.readFileSync(path.join(upstream, 'js', 'map_data.js'), 'utf8'), sandbox, {
    filename: 'map_data.js',
  });
  const prc = (sandbox.window.DYNASTY_DATA || []).find((d) => d.key === 'prc');
  const modern = readLocalMilestones();
  const settlementsPath = path.join(layerOut, 'settlements.geojson');
  if (!fs.existsSync(settlementsPath)) throw new Error(`Missing ${settlementsPath}`);
  const collection = JSON.parse(fs.readFileSync(settlementsPath, 'utf8'));
  const seen = new Set(
    collection.features
      .filter((feature) => feature.properties && feature.properties.dynasty === 'prc')
      .map((feature) => `${feature.properties.ancient}|${feature.geometry.coordinates.join(',')}`)
  );
  const from = prc ? prc.fromYear : 1949;
  const to = modern.coverageEndYear || (prc ? prc.toYear : 1949);
  for (const s of (prc && prc.settlements) || []) {
    if (!Array.isArray(s.coord) || s.coord.length !== 2) continue;
    const key = `${s.ancient}|${s.coord.join(',')}`;
    if (seen.has(key)) continue;
    seen.add(key);
    const properties = {
      dynasty: 'prc',
      from,
      to,
      ancient: s.ancient || s.modern || '',
      modern: s.modern || s.ancient || '',
      capital: Boolean(s.isCapital),
      remark: s.remark || '',
    };
    if (s.tier !== undefined) properties.tier = s.tier;
    if (s.appear !== undefined) properties.appear = s.appear;
    if (s.vanish !== undefined) properties.vanish = s.vanish;
    collection.features.push({
      type: 'Feature',
      properties,
      geometry: { type: 'Point', coordinates: s.coord },
    });
  }
  fs.writeFileSync(settlementsPath, JSON.stringify(collection), 'utf8');
  return collection.features.filter((feature) => feature.properties.dynasty === 'prc').length;
}

function hanOnly(text) {
  return Array.from(String(text || '')).filter((ch) => /\p{Script=Han}/u.test(ch)).join('');
}

function writeFeatureCollection(file, features) {
  fs.mkdirSync(path.dirname(file), { recursive: true });
  fs.writeFileSync(file, JSON.stringify({ type: 'FeatureCollection', features }), 'utf8');
}

function closeLakeRing(ring) {
  if (!Array.isArray(ring) || ring.length < 3 ||
      !ring.every(p => Array.isArray(p) && p.length === 2 && p.every(Number.isFinite))) {
    throw new Error('Invalid lake ring');
  }
  const [x, y] = ring[0];
  const last = ring[ring.length - 1];
  const closed = x === last[0] && y === last[1] ? ring : [...ring, ring[0]];
  if (closed.length < 4) throw new Error('Degenerate lake ring');
  return closed;
}

// The reference exporter covers historical snapshots but leaves the modern
// hydro/province reference layers without the year fields the native style
// needs. Extract them from the reference's own china_geo_data.js.
function buildModernReferenceLayers(upstream, layerOut, historicalOnly) {
  const geoDataPath = path.join(upstream, 'js', 'china_geo_data.js');
  if (!fs.existsSync(geoDataPath)) throw new Error(`Missing ${geoDataPath}`);
  const sandbox = { window: {} };
  vm.createContext(sandbox);
  vm.runInContext(fs.readFileSync(geoDataPath, 'utf8'), sandbox, { filename: 'china_geo_data.js' });
  const data = sandbox.window.HYDRO_DATA;
  const provinces = historicalOnly ? [] : sandbox.window.PROVINCE_OUTLINES;
  if (!data || !Array.isArray(data.rivers) || !Array.isArray(provinces)) {
    throw new Error('HYDRO_DATA / PROVINCE_OUTLINES not found in upstream js/china_geo_data.js');
  }

  const rivers = data.rivers
    .filter((river) => Array.isArray(river.lines) && river.lines.length)
    .map((river) => {
      const properties = { name: river.name || '', rank: river.rank || 0 };
      if (river.appear !== undefined) properties.appear = river.appear;
      if (river.vanish !== undefined) properties.vanish = river.vanish;
      return {
        type: 'Feature',
        properties,
        geometry: { type: 'MultiLineString', coordinates: river.lines },
      };
    });
  writeFeatureCollection(path.join(layerOut, 'hydro_rivers.geojson'), rivers);

  const lakes = data.lakes
    .filter((lake) => Array.isArray(lake.rings) && lake.rings.length)
    .map((lake) => {
      const properties = { name: lake.name || '', rank: lake.rank || 0 };
      if (lake.appear !== undefined) properties.appear = lake.appear;
      if (lake.vanish !== undefined) properties.vanish = lake.vanish;
      return {
        type: 'Feature',
        properties,
        geometry: { type: 'MultiPolygon', coordinates: lake.rings.map((ring) => [closeLakeRing(ring)]) },
      };
    });
  writeFeatureCollection(path.join(layerOut, 'hydro_lakes.geojson'), lakes);

  const paleo = (data.paleoSea || []).map((sea) => {
    const properties = { name: sea.name || '' };
    if (sea.appear !== undefined) properties.appear = sea.appear;
    if (sea.vanish !== undefined) properties.vanish = sea.vanish;
    return {
      type: 'Feature',
      properties,
      geometry: { type: 'MultiPolygon', coordinates: sea.polys || [] },
    };
  });
  writeFeatureCollection(path.join(layerOut, 'hydro_paleo_sea.geojson'), paleo);

  const hydroLabels = (data.labels || [])
    .filter((label) => Array.isArray(label.coord) && label.coord.length === 2)
    .map((label) => {
      const properties = {
        title: label.zh || '',
        label: hanOnly(label.zh || label.en || ''),
        title_en: label.en || '',
        kind: label.kind || '',
      };
      if (label.rot !== undefined) properties.rot = label.rot;
      if (label.tier !== undefined) properties.tier = label.tier;
      if (label.appear !== undefined) properties.appear = label.appear;
      if (label.vanish !== undefined) properties.vanish = label.vanish;
      if (label.eraNames) properties.eraNames = label.eraNames;
      return {
        type: 'Feature',
        properties,
        geometry: { type: 'Point', coordinates: label.coord },
      };
    });
  writeFeatureCollection(path.join(layerOut, 'hydro_labels.geojson'), hydroLabels);

  // The maritime outline has an unnamed [0, 0] placeholder, not a label in the Atlantic.
  const hasHub = p => Array.isArray(p.hub) && p.hub.length === 2 &&
    !(p.code === '100000_JD' && !p.title && p.hub[0] === 0 && p.hub[1] === 0);
  const provinceLines = provinces.map((province) => ({
    type: 'Feature',
    properties: {
      title: province.title,
      code: province.code,
      anchor: hasHub(province) ? province.hub : null,
      maritime: String(province.code).includes('_JD'),
    },
    geometry: { type: 'MultiLineString', coordinates: province.rings.flat() },
  }));
  writeFeatureCollection(path.join(layerOut, 'modern_provinces.geojson'), provinceLines);

  const provinceAreas = provinces.map((province) => ({
    type: 'Feature',
    properties: {
      title: province.title,
      code: province.code,
      maritime: String(province.code).includes('_JD'),
    },
    geometry: { type: 'MultiPolygon', coordinates: province.rings },
  }));
  writeFeatureCollection(path.join(layerOut, 'modern_province_areas.geojson'), provinceAreas);

  const provinceLabels = provinces
    .filter(hasHub)
    .map((province) => ({
      type: 'Feature',
      properties: {
        title: province.title,
        label: hanOnly(String(province.title).replace(/(维吾尔自治区|壮族自治区|回族自治区|特别行政区|自治区|省|市)$/u, '')),
        code: province.code,
      },
      geometry: { type: 'Point', coordinates: province.hub },
    }));
  writeFeatureCollection(path.join(layerOut, 'modern_province_labels.geojson'), provinceLabels);

  return {
    hydroRivers: rivers.length,
    hydroLakes: lakes.length,
    hydroPaleoSea: paleo.length,
    hydroLabels: hydroLabels.length,
    modernProvinces: provinceLines.length,
    modernProvinceAreas: provinceAreas.length,
    modernProvinceLabels: provinceLabels.length,
  };
}

function addStaticLabels(layerOut) {
  const settlementPath = path.join(layerOut, 'settlements.geojson');
  if (fs.existsSync(settlementPath)) {
    const data = JSON.parse(fs.readFileSync(settlementPath, 'utf8'));
    for (const feature of data.features) {
      const p = feature.properties || {};
      if (typeof p.ancient === 'string') p.label = hanOnly(p.ancient) || p.ancient;
      feature.properties = p;
    }
    fs.writeFileSync(settlementPath, JSON.stringify(data), 'utf8');
  }
  const neighborsPath = path.join(layerOut, 'neighbors.geojson');
  if (fs.existsSync(neighborsPath)) {
    const data = JSON.parse(fs.readFileSync(neighborsPath, 'utf8'));
    for (const feature of data.features) {
      const p = feature.properties || {};
      if (typeof p.title === 'string') p.label = hanOnly(p.title) || p.title;
      feature.properties = p;
    }
    fs.writeFileSync(neighborsPath, JSON.stringify(data), 'utf8');
  }
}

const inHistoricalRange = y => Number.isInteger(y) && y !== 0 && y >= -403 && y <= 1948;

function buildStrategicPasses(upstream, layerOut, historicalOnly) {
  const lorePath = path.join(upstream, 'js', 'lore_core.js');
  if (!fs.existsSync(lorePath)) return 0;
  const sandbox = { window: {} };
  vm.createContext(sandbox);
  vm.runInContext(fs.readFileSync(lorePath, 'utf8'), sandbox, { filename: 'lore_core.js' });
  const passes = sandbox.window.ATLAS_LORE_DATA && sandbox.window.ATLAS_LORE_DATA.STRATEGIC_PASSES;
  if (!Array.isArray(passes)) return 0;
  const features = passes
    .filter((pass) => Array.isArray(pass.coord) && pass.coord.length === 2)
    .map((pass) => {
      const properties = {
        key: pass.key || '',
        title: pass.ancientZh || '',
        label: hanOnly(pass.ancientZh || ''),
        title_en: pass.ancientEn || '',
        modern: pass.modernZh || '',
        modern_en: pass.modernEn || '',
        range_zh: pass.rangeZh || '',
        range_en: pass.rangeEn || '',
      };
      if (pass.appear !== undefined) properties.appear = pass.appear;
      if (pass.vanish !== undefined) properties.vanish = pass.vanish;
      if (pass.focusYear !== undefined && (!historicalOnly || inHistoricalRange(pass.focusYear)))
        properties.focusYear = pass.focusYear;
      return {
        type: 'Feature',
        properties,
        geometry: { type: 'Point', coordinates: pass.coord },
      };
    });
  writeFeatureCollection(path.join(layerOut, 'passes.geojson'), features);
  return features.length;
}

function buildContent(upstream, out, historicalOnly, modernEvents) {
  const sandbox = { window: {} };
  vm.createContext(sandbox);
  for (const file of ['map_data.js', 'lore_core.js', 'lore_detail.js', 'milestone_sources.js', 'event_pinyin.js', 'i18n_dict.js']) {
    const filePath = path.join(upstream, 'js', file);
    if (fs.existsSync(filePath))
      vm.runInContext(fs.readFileSync(filePath, 'utf8'), sandbox, { filename: file });
  }
  const lore = sandbox.window.ATLAS_LORE_DATA || {};
  const englishLocale = sandbox.window.EN_LOCALE || {};
  let featuredTopics = [];
  const featuredTopicsPath = path.join(upstream, 'data', 'topics', 'featured_topics.json');
  if (fs.existsSync(featuredTopicsPath))
    featuredTopics = JSON.parse(fs.readFileSync(featuredTopicsPath, 'utf8'));
  let namePinyin = {};
  const namePinyinPath = path.join(ROOT, 'history-data', 'history-name-pinyin.json');
  if (!historicalOnly && fs.existsSync(namePinyinPath))
    namePinyin = JSON.parse(fs.readFileSync(namePinyinPath, 'utf8'));
  let eraPinyin = [];
  const appPath = path.join(upstream, 'js', 'app.js');
  const eraPinyinMatch = fs.existsSync(appPath)
    ? fs.readFileSync(appPath, 'utf8').match(/const ERA_CHAR_PINYIN = \{([\s\S]*?)\};/)
    : null;
  if (eraPinyinMatch) {
    const eraCharPinyin = vm.runInNewContext(`({${eraPinyinMatch[1]}})`, {});
    const extraPinyin = {
      周: 'zhou', 秦: 'qin', 哀: 'ai', 孺: 'ru', 子: 'zi', 婴: 'ying', 东: 'dong',
      殇: 'shang', 冲: 'chong', 质: 'zhi', 桓: 'huan', 灵: 'ling', 献: 'xian',
      魏: 'wei', 贵: 'gui', 乡: 'xiang', 公: 'gong', 晋: 'jin', 怀: 'huai',
      愍: 'min', 穆: 'mu', 简: 'jian', 少: 'shao', 郁: 'yu', 林: 'lin', 陵: 'ling',
      昏: 'hun', 侯: 'hou', 敬: 'jing', 隋: 'sui', 炀: 'yang', 唐: 'tang', 则: 'ze',
      玄: 'xuan', 肃: 'su', 代: 'dai', 懿: 'yi', 僖: 'xi', 末: 'mo', 出: 'chu',
      隐: 'yin', 北: 'bei', 英: 'ying', 哲: 'zhe', 钦: 'qin', 理: 'li', 度: 'du',
      思: 'si', 逊: 'xun', 华: 'hua',
    };
    const syllables = (text) =>
      Array.from(String(text || ''))
        .map((ch) => eraCharPinyin[ch] || extraPinyin[ch] || ch.toLowerCase())
        .join('');
    for (const span of lore.CHINESE_ERA_SPANS || [])
      eraPinyin.push({ era: syllables(span[1]), ruler: syllables(span[3]) });
  }
  const contentDir = path.join(out, 'content');
  fs.mkdirSync(contentDir, { recursive: true });
  const files = {
    'era_spans.json': lore.CHINESE_ERA_SPANS || [],
    'polity_profiles.json': lore.POLITY_PROFILES || [],
    'polity_summaries.json': lore.POLITY_SUMMARIES || {},
    'person_profiles.json': lore.PERSON_PROFILES || [],
    'person_details.json': lore.PERSON_DETAILS || {},
    'historical_journeys.json': lore.HISTORICAL_JOURNEYS || [],
    'place_landmark_events.json': lore.PLACE_LANDMARK_EVENTS || [],
    'place_gazetteer.json': lore.PLACE_GAZETTEER || [],
    'city_lore.json': lore.CITY_LORE || [],
    'pass_details.json': lore.PASS_DETAILS || {},
    'corridor_nodes.json': lore.CORRIDOR_NODES || {},
    'regional_era_tracks.json': lore.REGIONAL_ERA_TRACKS || [],
    'monarch_personal_names.json': lore.MONARCH_PERSONAL_NAMES || {},
    'milestone_sources.json': sandbox.window.ATLAS_MILESTONE_SOURCES || {},
    'featured_topics.json': featuredTopics,
    'era_pinyin.json': eraPinyin,
    'en_locale.json': sandbox.window.EN_LOCALE || {},
    'name_pinyin.json': namePinyin,
    'guqin_tracks.json': (lore.GUQIN_TRACKS || []).map((track) => ({
      zh: track.zh || '',
      en: track.en || '',
      file: path.basename(track.mp3 || ''),
    })),
  };
  if (historicalOnly) {
    files['guqin_tracks.json'] = [];
    files['place_landmark_events.json'] = files['place_landmark_events.json'].filter(e => inHistoricalRange(e.year));
    files['person_profiles.json'] = files['person_profiles.json'].filter(p => p.dynastyKey !== 'prc');
    const people = new Set(files['person_profiles.json'].map(p => p.key));
    files['person_details.json'] = Object.fromEntries(Object.entries(files['person_details.json']).filter(([k]) => people.has(k)));
    for (const profile of files['person_profiles.json']) {
      const detail = files['person_details.json'][profile.key];
      for (const entry of [profile, detail]) {
        if (Array.isArray(entry?.stops)) entry.stops = entry.stops.filter(stop => inHistoricalRange(stop.year));
      }
      const stops = detail?.stops ?? profile.stops;
      if (stops && profile.evCount !== undefined) profile.evCount = stops.length;
    }
    if (!modernEvents) delete englishLocale.dynasties?.prc;
    for (const k of Object.keys(englishLocale.milestones || {})) {
      if (k.startsWith('prc:') ? !modernEvents : Number(k.split(':')[1]) > 1948) delete englishLocale.milestones[k];
    }
  }
  for (const [name, value] of Object.entries(files)) {
    fs.writeFileSync(path.join(contentDir, name), JSON.stringify(value) + '\n', 'utf8');
  }
  let milestonePinyin = 0;
  const dynasties = sandbox.window.DYNASTY_DATA || [];
  const pinyin = sandbox.window.ATLAS_EVENT_PINYIN || {};
  const milestonePinyinMap = new Map();
  for (const dynasty of dynasties) {
    const keysByIndex = pinyin.milestones && pinyin.milestones[dynasty.key];
    if (!Array.isArray(keysByIndex)) continue;
    (dynasty.milestones || []).forEach((milestone, index) => {
      const keys = keysByIndex[index];
      if (Array.isArray(keys) && keys.length)
        milestonePinyinMap.set(`${dynasty.key}|${milestone.year}|${milestone.headline}`, keys);
    });
  }
  const milestonesPath = path.join(out, 'layers', 'milestones.geojson');
  if (milestonePinyinMap.size && fs.existsSync(milestonesPath)) {
    const collection = JSON.parse(fs.readFileSync(milestonesPath, 'utf8'));
    for (const feature of collection.features) {
      const p = feature.properties || {};
      const keys = milestonePinyinMap.get(`${p.dynasty}|${p.year}|${p.headline}`);
      if (keys) {
        p.pinyinKeys = keys;
        milestonePinyin++;
      }
      feature.properties = p;
    }
    fs.writeFileSync(milestonesPath, JSON.stringify(collection), 'utf8');
  }
  const englishLabels = addEnglishLabels(out, englishLocale.dict || {});
  return {
    eraSpans: files['era_spans.json'].length,
    polityProfiles: files['polity_profiles.json'].length,
    personProfiles: files['person_profiles.json'].length,
    milestoneSources: Object.keys(files['milestone_sources.json']).length,
    journeys: files['historical_journeys.json'].length,
    landmarkEvents: files['place_landmark_events.json'].length,
    placeGazetteer: files['place_gazetteer.json'].length,
    milestonePinyin,
    topics: files['featured_topics.json'].length,
    eraPinyin: files['era_pinyin.json'].length,
    enLocale: files['en_locale.json'].strings ? Object.keys(files['en_locale.json'].strings).length : 0,
    namePinyin: files['name_pinyin.json'] ? Object.keys(files['name_pinyin.json']).length : 0,
    englishLabels,
  };
}

function addEnglishLabels(out, dictionary) {
  const directories = [path.join(out, 'snapshots'), path.join(out, 'layers')];
  let updated = 0;
  for (const directory of directories) {
    if (!fs.existsSync(directory)) continue;
    for (const name of fs.readdirSync(directory).filter((file) => file.endsWith('.geojson'))) {
      const filePath = path.join(directory, name);
      const collection = JSON.parse(fs.readFileSync(filePath, 'utf8'));
      let changed = false;
      for (const feature of collection.features || []) {
        const p = feature.properties || {};
        if (!p.label || p.label_en) continue;
        const candidates = [p.title_en, p.ancient_en, p.modern_en];
        let english = candidates.find((value) => typeof value === 'string' && value.length > 0);
        if (!english) {
          for (const key of [p.label, p.title, p.ancient, p.modern]) {
            if (key && dictionary[key]) {
              english = dictionary[key];
              break;
            }
          }
        }
        if (!english) {
          const compact = String(p.label).replace(/\s+/g, '');
          english = dictionary[compact];
        }
        if (!english) continue;
        p.label_en = english;
        feature.properties = p;
        updated++;
        changed = true;
      }
      if (changed) fs.writeFileSync(filePath, JSON.stringify(collection), 'utf8');
    }
  }
  return updated;
}

function runReferenceExport(upstream, exportDir, withPrefectures) {
  const exporter = path.join(upstream, 'scripts', 'export_geojson.js');
  if (!fs.existsSync(exporter)) throw new Error(`Missing reference exporter: ${exporter}`);
  // The reference exporter resolves relative paths against its own repo root,
  // so always pass an absolute output directory.
  const args = [exporter, exportDir];
  if (withPrefectures) args.push('--with-prefectures');
  execFileSync(process.execPath, args, { cwd: upstream, stdio: 'inherit' });
}

function summarizeSnapshots(snapshotDir) {
  const stats = {
    files: 0,
    features: 0,
    layers: {},
    geometryTypes: {},
    emptySnapshots: [],
    missingBbox: 0,
  };
  for (const name of fs.readdirSync(snapshotDir).filter((n) => n.endsWith('.geojson')).sort()) {
    const data = JSON.parse(fs.readFileSync(path.join(snapshotDir, name), 'utf8'));
    stats.files++;
    if (!data.bbox) stats.missingBbox++;
    if (data.type !== 'FeatureCollection' || !Array.isArray(data.features)) {
      throw new Error(`Invalid FeatureCollection: ${name}`);
    }
    if (data.features.length === 0) stats.emptySnapshots.push(name);
    stats.features += data.features.length;
    for (const feature of data.features) {
      const layer = feature.properties && feature.properties.layer;
      if (!layer) throw new Error(`${name}: feature without properties.layer`);
      stats.layers[layer] = (stats.layers[layer] || 0) + 1;
      const geom = feature.geometry && feature.geometry.type;
      if (!geom) throw new Error(`${name}: feature without geometry`);
      stats.geometryTypes[geom] = (stats.geometryTypes[geom] || 0) + 1;
    }
  }
  return stats;
}

// M0 label path: the local Qt ideograph rasterizer covers Han characters, but
// not the full-width punctuation some polity names contain. Keep the full
// title for data/interaction and add a CJK-only label for map text.
function normalizeSnapshots(snapshotDir) {
  let labels = 0;
  let fallbackTints = 0;
  for (const name of fs.readdirSync(snapshotDir).filter((n) => n.endsWith('.geojson')).sort()) {
    const file = path.join(snapshotDir, name);
    const data = JSON.parse(fs.readFileSync(file, 'utf8'));
    for (const feature of data.features) {
      const p = feature.properties || {};
      if (p.layer === 'polity' && !p.tint) {
        p.tint = '#8b7a63';
        fallbackTints++;
      }
      if (typeof p.title === 'string') {
        const label = Array.from(p.title).filter((ch) => /\p{Script=Han}/u.test(ch)).join('');
        if (label) {
          p.label = label;
          labels++;
        }
      }
      feature.properties = p;
    }
    fs.writeFileSync(file, JSON.stringify(data), 'utf8');
  }
  return { labels, fallbackTints };
}

function gitCommit(dir) {
  try {
    return execFileSync('git', ['-C', dir, 'rev-parse', 'HEAD'], { encoding: 'utf8' }).trim();
  } catch {
    return null;
  }
}

const datasetName = 'Jiangshan Atlas local converted dataset (M0)';
const upstreamRepo = 'https://github.com/DeanChensj/jiangshan-map';

function contains(parent, child) {
  const relative = path.relative(parent, child);
  return !path.isAbsolute(relative) && relative !== '..' && !relative.startsWith('..' + path.sep);
}

function checkDestination(out, upstream) {
  // Resolve existing ancestors before creating anything, including through junctions.
  let ancestor = out;
  while (!fs.lstatSync(ancestor, { throwIfNoEntry: false })) {
    if (ancestor === path.dirname(ancestor)) throw new Error('Missing output volume');
    ancestor = path.dirname(ancestor);
  }
  const target = path.resolve(fs.realpathSync(ancestor), path.relative(ancestor, out));
  const source = fs.realpathSync(upstream);
  if (contains(source, target) || contains(target, source) || contains(target, fs.realpathSync(ROOT))) {
    throw new Error('Output overlaps the upstream or project root');
  }
  if (ancestor !== out) return false;
  if (!fs.lstatSync(out).isDirectory()) throw new Error('Expected an output directory, not a link or file');
  if (fs.readdirSync(out).length) {
    const marker = path.join(out, 'manifest.json');
    const manifest = fs.lstatSync(marker, { throwIfNoEntry: false })?.isFile() &&
      JSON.parse(fs.readFileSync(marker, 'utf8'));
    if (!manifest || manifest.name !== datasetName || manifest.upstream?.repo !== upstreamRepo || manifest.format !== 1) {
      throw new Error('Refusing to replace an unrelated directory: ' + out);
    }
  }
  return true;
}

function main() {
  const options = parseArgs(process.argv.slice(2));
  const { upstream, out } = options;
  if (!fs.existsSync(upstream)) {
    throw new Error(`Upstream checkout not found: ${upstream}\n` +
      'Run: git clone --depth 1 --filter=blob:none --sparse https://github.com/DeanChensj/jiangshan-map.git history-data/upstream\n' +
      '     git -C history-data/upstream sparse-checkout set data js scripts');
  }
  if (!fs.existsSync(path.join(upstream, 'data', 'atlas', 'index.json'))) {
    throw new Error(`Upstream data/atlas not present in ${upstream}; enable the data/ and js/ sparse-checkout paths`);
  }

  const previous = checkDestination(out, upstream);
  if (previous && options.historicalOnly) throw new Error('Use a new output directory for the historical preview');
  fs.mkdirSync(path.dirname(out), { recursive: true });
  const stage = fs.mkdtempSync(out + '.stage-');
  try {
    buildDataset({ ...options, out: stage });
    if (checkDestination(out, upstream) !== previous) throw new Error('Output changed during conversion');
    // Same-volume renames. Keep the old tree outside the dataset, including any local additions.
    const backup = previous && fs.mkdtempSync(out + '.previous-');
    const saved = backup && path.join(backup, 'dataset');
    if (saved) {
      fs.renameSync(out, saved);
      console.log('Previous directory saved at ' + saved);
    }
    try {
      fs.renameSync(stage, out);
    } catch (error) {
      if (saved && !fs.existsSync(out)) fs.renameSync(saved, out);
      throw error;
    }
    console.log('Dataset ready at ' + out);
  } finally {
    if (fs.existsSync(stage)) fs.rmSync(stage, { recursive: true, force: true });
  }
}

function buildDataset({ upstream, out, withPrefectures, withTerrain, withAudio, historicalOnly, modernEvents }) {
  const exportDir = path.join(out, '.reference-export');
  fs.mkdirSync(exportDir, { recursive: true });

  console.log(`[1/5] Exporting upstream geometry -> ${exportDir}`);
  runReferenceExport(upstream, exportDir, withPrefectures);

  const exportedSnapshots = path.join(exportDir, 'snapshots');
  if (!fs.existsSync(exportedSnapshots)) throw new Error('Reference exporter produced no snapshots directory');

  console.log('[2/5] Copying snapshots and static layers');
  const snapshotOut = path.join(out, 'snapshots');
  const layerOut = path.join(out, 'layers');
  copyDirFiles(exportedSnapshots, snapshotOut, (n) => n.endsWith('.geojson'));
  const prcSnapshot = path.join(upstream, 'data', 'atlas', 'prc', 's_prc.geojson');
  if (!historicalOnly && fs.existsSync(prcSnapshot)) fs.copyFileSync(prcSnapshot, path.join(snapshotOut, 's_prc.geojson'));
  for (const name of ['corridors.geojson', 'settlements.geojson', 'milestones.geojson', 'neighbors.geojson']) {
    if (historicalOnly && name === 'neighbors.geojson') {
      fs.mkdirSync(layerOut, { recursive: true });
      writeFeatureCollection(path.join(layerOut, name), []);
      continue;
    }
    const src = path.join(exportDir, name);
    if (fs.existsSync(src)) {
      fs.mkdirSync(layerOut, { recursive: true });
      fs.copyFileSync(src, path.join(layerOut, name));
    }
  }
  const modernDir = path.join(exportDir, 'modern');
  if (!historicalOnly && fs.existsSync(modernDir)) {
    for (const name of fs.readdirSync(modernDir)) {
      const src = path.join(modernDir, name);
      if (fs.statSync(src).isFile()) {
        fs.mkdirSync(path.join(layerOut, 'modern'), { recursive: true });
        fs.copyFileSync(src, path.join(layerOut, 'modern', name));
      }
    }
  }
  let prcMilestones = historicalOnly ? null : extendPrcMilestones(upstream, layerOut);
  const prcSettlements = historicalOnly ? null : extendPrcSettlements(upstream, layerOut);
  if (withTerrain) {
    const terrainSource = path.join(upstream, 'assets', 'terrain_relief.webp');
    if (!fs.existsSync(terrainSource))
      throw new Error(`Missing terrain asset for --with-terrain: ${terrainSource}`);
    fs.mkdirSync(path.join(out, 'assets'), { recursive: true });
    fs.copyFileSync(terrainSource, path.join(out, 'assets', 'terrain_relief.webp'));
    const terrainTilesSource = path.join(upstream, 'assets', 'terrain');
    if (fs.existsSync(terrainTilesSource)) {
      fs.cpSync(terrainTilesSource, path.join(out, 'assets', 'terrain'), { recursive: true });
    }
  }
  if (withAudio) {
    const audioSource = path.join(upstream, 'assets', 'audio');
    if (!fs.existsSync(audioSource))
      throw new Error(`Missing audio assets for --with-audio: ${audioSource}`);
    fs.mkdirSync(path.join(out, 'assets', 'audio'), { recursive: true });
    for (const name of fs.readdirSync(audioSource).filter((n) => n.endsWith('.mp3')))
      fs.copyFileSync(path.join(audioSource, name), path.join(out, 'assets', 'audio', name));
  }

  console.log('[3/5] Extracting dynasty metadata');
  let dynasties = loadDynasties(upstream);
  if (historicalOnly) {
    const index = JSON.parse(fs.readFileSync(path.join(exportDir, 'index.json'), 'utf8'));
    const byKey = new Map(dynasties.map(d => [d.key, d]));
    const events = JSON.parse(fs.readFileSync(path.join(layerOut, 'milestones.geojson'), 'utf8')).features;
    const seen = new Set();
    if (events.some(f => !inHistoricalRange(f.properties.year) || f.properties.dynasty === 'prc'))
      throw new Error('Unexpected modern milestone');
    let next = -403;
    dynasties = index.dynasties.map(d => {
      if (!byKey.has(d.key) || d.key === 'prc' || d.from !== next || !d.phases.length) throw new Error(`Bad period: ${d.key}`);
      const phases = d.phases.map(p => {
        if (p.from !== next || p.to < p.from || !inHistoricalRange(p.from) || !inHistoricalRange(p.to)
            || !/^s_[a-z0-9_]+$/i.test(p.snapshot) || seen.has(p.snapshot))
          throw new Error(`Bad phase: ${p.snapshot}`);
        seen.add(p.snapshot);
        next = p.to === -1 ? 1 : p.to + 1;
        return { snap: p.snapshot, until: next, overview: p.overview || '' };
      });
      if (next !== (d.to === -1 ? 1 : d.to + 1)) throw new Error(`Bad end year: ${d.key}`);
      return { ...byKey.get(d.key), fromYear: d.from, toYear: d.to, phases,
        milestoneCount: events.filter(f => f.properties.dynasty === d.key).length };
    });
    if (next !== 1949 || seen.size !== 230 || dynasties.length !== 17) throw new Error('Expected 17 periods and 230 snapshots through 1948');
    // Add a blank phase only after validating the unmodified historical export.
    if (modernEvents) {
      prcMilestones = extendPrcMilestones(upstream, layerOut, modernEvents);
      const end = prcMilestones.coverageEndYear;
      dynasties.push({ ...byKey.get('prc'), fromYear: next, toYear: end, focusYear: end,
        phases: [{ snap: 's_prc', until: end + 1, overview: '' }] });
      fs.writeFileSync(path.join(snapshotOut, 's_prc.geojson'), JSON.stringify({
        type: 'FeatureCollection', features: [], bbox: [73.5, 18, 135.5, 53.8],
      }));
    }
  }
  const milestoneSiteCoords = enrichMilestoneSiteCoords(upstream, layerOut);
  const prcDynasty = dynasties.find((d) => d.key === 'prc');
  if (prcDynasty) {
    prcDynasty.milestoneCount = prcMilestones.count;
    prcDynasty.settlementCount = prcSettlements ?? 0;
  }
  fs.writeFileSync(path.join(out, 'dynasties.json'), JSON.stringify(dynasties, null, 2) + '\n', 'utf8');

  console.log('[3.5/5] Building modern hydro/province reference layers');
  const modernStats = buildModernReferenceLayers(upstream, layerOut, historicalOnly);
  modernStats.passes = buildStrategicPasses(upstream, layerOut, historicalOnly);
  addStaticLabels(layerOut);
  const contentStats = buildContent(upstream, out, historicalOnly, modernEvents);

  const snapshotNames = new Set(
    fs.readdirSync(snapshotOut).filter((n) => n.endsWith('.geojson')).map((n) => n.replace(/\.geojson$/, ''))
  );
  const referenced = new Set();
  const periodsWithoutExportedSnapshots = [];
  for (const d of dynasties) {
    if (d.phases.length === 0) {
      if (d.key === 'prc') referenced.add('s_prc');
      else periodsWithoutExportedSnapshots.push(d.key);
      continue;
    }
    for (const p of d.phases) referenced.add(p.snap);
  }
  const missing = [...referenced].filter((key) => !snapshotNames.has(key));

  console.log('[4/5] Validating');
  const normalized = normalizeSnapshots(snapshotOut);
  const englishLocale = JSON.parse(
    fs.readFileSync(path.join(out, 'content', 'en_locale.json'), 'utf8')
  );
  const englishLabelsAfter = addEnglishLabels(out, englishLocale.dict || {});
  contentStats.englishLabels = (contentStats.englishLabels || 0) + englishLabelsAfter;
  const stats = summarizeSnapshots(snapshotOut);
  if (missing.length) throw new Error(`Snapshots referenced by dynasties.json are missing: ${missing.join(', ')}`);
  if (!stats.files || (withPrefectures && !stats.layers.prefecture)) {
    throw new Error('Missing snapshots or requested prefectures');
  }
  if (withAudio) {
    const tracks = JSON.parse(fs.readFileSync(path.join(out, 'content', 'guqin_tracks.json'), 'utf8'));
    if (!tracks.length || tracks.some(track => !track.file || !fs.existsSync(path.join(out, 'assets', 'audio', track.file)))) {
      throw new Error('Missing guqin recording');
    }
  }
  if (stats.layers.prefecture && !withPrefectures) {
    throw new Error('Unexpected prefecture features in default export');
  }

  if (historicalOnly) {
    for (const key of ['modern_provinces', 'modern_province_areas', 'modern_province_labels', 'neighbors']) {
      const layer = JSON.parse(fs.readFileSync(path.join(layerOut, key + '.geojson'), 'utf8'));
      if (layer.features.length !== 0) throw new Error(`Unexpected modern layer: ${key}`);
    }
  }
  if (historicalOnly && (stats.files !== referenced.size || stats.missingBbox ||
      (modernEvents ? stats.emptySnapshots.length !== 1 || stats.emptySnapshots[0] !== 's_prc.geojson' : stats.emptySnapshots.length) ||
      Object.keys(stats.layers).some(k => !['polity', 'region'].includes(k))))
    throw new Error('Unexpected historical snapshot or layer');
  console.log('[5/5] Writing manifest and attribution');
  const upstreamCommit = historicalOnly && !fs.existsSync(path.join(upstream, '.git')) ? null : gitCommit(upstream);
  const referenceExporter = path.join(upstream, 'scripts', 'export_geojson.js');
  const manifest = {
    format: 1,
    name: historicalOnly ? 'Jiangshan Atlas historical preview' : datasetName,
    generatedAt: historicalOnly ? undefined : new Date().toISOString(),
    attribution: historicalOnly ? '江山时序 Jiangshan Atlas · GPL-3.0 · 历史疆域示意 · 来源待核 · 见 ATTRIBUTION.md' : undefined,
    upstream: {
      repo: upstreamRepo,
      commit: upstreamCommit,
      exporter: fs.existsSync(referenceExporter) ? 'scripts/export_geojson.js' : null,
    },
    coverage: modernEvents ? {
      years: [-403, prcMilestones.coverageEndYear],
      note: 'Historical geometry through 1948. From 1949 only events, terrain and hydrography, no administrative boundaries.',
    } : historicalOnly ? { years: [-403, 1948], note: 'Historical preview only. No modern provinces.' } : {
      years: [-403, prcMilestones.coverageEndYear],
      note: 'Historical geometry covers 403 BCE through 1948. PRC years use the local empty PRC reference snapshot, modern reference layers and available events.',
    },
    licences: {
      codeAndSelfDrawnData: 'GPL-3.0',
      chgisPrefectureLayer: withPrefectures
        ? 'Included for local academic, non-commercial use only (CHGIS V6 / Hartwell). Do not redistribute.'
        : 'Explicit layer omitted. Other layers may still derive from restricted sources.',
      modernProvinces: historicalOnly ? 'Excluded' : 'Included via DataV GeoAtlas. Offline redistribution rights unverified.',
      guqinAudio: withAudio ? 'Wikimedia Commons. Check per-recording attribution and share-alike terms.' : null,
      historicalBoundaries: 'Schematic approximations; not survey-grade.',
    },
    counts: {
      dynasties: dynasties.length,
      snapshots: stats.files,
      snapshotFeatures: stats.features,
      featureLayers: stats.layers,
      geometryTypes: stats.geometryTypes,
      milestoneRecordsInMetadata: dynasties.reduce((n, d) => n + d.milestoneCount, 0),
      settlementRecordsInMetadata: dynasties.reduce((n, d) => n + d.settlementCount, 0),
      emptySnapshots: stats.emptySnapshots.length,
      snapshotsWithoutBbox: stats.missingBbox,
      labels: normalized.labels,
      fallbackPolityTints: normalized.fallbackTints,
      modernReference: modernStats,
      content: contentStats,
      terrain: withTerrain,
      guqinAudio: withAudio,
    },
    localOnly: {
      chgisPrefectures: withPrefectures,
      terrainRelief: withTerrain ? 'assets/terrain_relief.webp' : null,
      terrainTiles: withTerrain && fs.existsSync(path.join(out, 'assets', 'terrain', 'index.json')),
      guqinAudio: withAudio,
      note: 'Local research only. Never commit or redistribute this export.',
    },
    periodsWithoutExportedSnapshots,
    notes: [
      'Generated data is untracked and must not be committed or redistributed.',
      'Attribution: 江山时序 / Jiangshan Atlas (https://github.com/DeanChensj/jiangshan-map).',
    ],
  };
  fs.writeFileSync(path.join(out, 'manifest.json'), JSON.stringify(manifest, null, 2) + '\n', 'utf8');

  const attribution = [
    '# 数据来源与授权',
    '',
    '- 数据来自开源项目 **江山时序 / Jiangshan Atlas**：https://github.com/DeanChensj/jiangshan-map',
    `- 上游提交：\`${upstreamCommit || 'unknown'}\``,
    '- 代码与项目自绘数据：GPL-3.0。',
    withPrefectures
      ? '- 郡/州/府 CHGIS/Hartwell 图层仅用于本地学术、非商业研究，不得再分发。'
      : '- 本次未导出 prefecture 层。上层边界仍可能引用受限数据，不可据此再分发。',
    withTerrain
      ? '- 地形晕渲 `assets/terrain_relief.webp` 来自参考项目公开资源，按参考项目说明用于本地展示；发布包不得携带。'
      : '- 地形晕渲未包含在本次导出中。',
    withAudio
      ? '- 古琴雅乐录音来自 Wikimedia Commons（逐曲核对 CC BY 或 CC BY-SA 及转码署名）；本地 `assets/audio/` 不随发布包分发。'
      : '- 古琴雅乐录音未包含在本次导出中。',
    modernEvents ? '- 1949 年起使用江山时序事件与本地补录，出处见事件记录。无现代行政边界和邻国面。' :
    historicalOnly ? '- 已排除现代省界、省名、现代邻国面和 1949 年起的地图阶段。' : '- 已包含 DataV GeoAtlas 来源的省界、面和注记，离线发行权待核实。',
    '- 历史疆域与政区边界为示意性近似，不是测绘成果。',
    '',
    '本目录由 `scripts/convert-jiangshan.cjs` 生成，仅用于本地研究，不要提交到版本库或对外分发。',
    '',
  ].join('\n');
  fs.writeFileSync(path.join(out, 'ATTRIBUTION.md'), attribution, 'utf8');
  if (historicalOnly) {
    fs.copyFileSync(path.join(upstream, 'LICENSE'), path.join(out, 'GPL-3.0.txt'));
    fs.appendFileSync(path.join(out, 'ATTRIBUTION.md'),
      '\n政权轮廓上游 [historical-basemaps](https://github.com/aourednik/historical-basemaps)。' +
      '江山时序 Jiangshan Atlas / DeanChensj。HistoryView 转换了时段、标签与数据结构。\n');
  }

  fs.rmSync(exportDir, { recursive: true, force: true });
  console.log(`Validated: ${stats.files} snapshots, ${stats.features} features, ${dynasties.length} dynasties -> ${out}`);
  console.log(`Referenced snapshots: ${referenced.size}; missing: ${missing.length}; periods without exported snapshots: ${periodsWithoutExportedSnapshots.join(', ') || 'none'}`);
}

try {
  main();
} catch (error) {
  console.error(error && error.message ? error.message : error);
  process.exit(1);
}
