// Compare the history atlas OpenGL and Vulkan captures for the same snapshot.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const {spawnSync} = require('node:child_process');
const {PNG} = require('pngjs');

const build = path.resolve(process.argv[2] || 'build-qt6');
const historical = path.join(__dirname, '..', 'history-data', 'historical');
const dataDir = path.resolve(process.argv[3] || (fs.existsSync(path.join(historical, 'manifest.json'))
    ? historical : path.join(__dirname, '..', '..', 'HistoryView-DataBuilder', 'jiangshan', 'preview')));
if (!fs.existsSync(path.join(dataDir, 'manifest.json'))) {
    console.log('skip: run node scripts/convert-jiangshan.cjs first');
    process.exit(0);
}

const year = process.argv[4] || '1415';
const exe = path.join(build, 'mapnative-history.exe');
const out = fs.mkdtempSync(path.join(build, 'history-parity-'));
const baseEnv = Object.fromEntries(Object.entries(process.env).filter(([key]) => !/^(?:MAPNATIVE|MAPBOX)_/i.test(key)));
const captures = {};
for (const backend of ['opengl', 'vulkan']) {
    const capture = path.join(out, `${backend}.png`);
    const env = {...baseEnv,
        MAPNATIVE_RENDER_BACKEND: backend === 'vulkan' ? 'vulkan' : '',
        MAPNATIVE_HISTORY_DATA: dataDir,
        MAPNATIVE_CACHE_DB: ':memory:',
        QT_FORCE_STDERR_LOGGING: '1'
    };
    const result = spawnSync(exe, ['--year', year, '--font-mode', 'historical', '--size', '1280x800', '--capture', capture,
                                   '--delay', '2200'], {env, encoding: 'utf8', timeout: 60000});
    if (result.error) throw result.error;
    const log = result.stdout + result.stderr;
    assert.equal(result.status, 0, `${backend}\n${log}`);
    assert.doesNotMatch(log, /Timed out|Map loading failed|Failed to load glyph/i);
    captures[backend] = PNG.sync.read(fs.readFileSync(capture));
}

assert.equal(captures.opengl.width, captures.vulkan.width);
assert.equal(captures.opengl.height, captures.vulkan.height);
const pixels = captures.opengl.width * captures.opengl.height;
let sum = 0;
let different = 0;
// Check the exposed QML background as well as the central map content.
const left = Math.floor(captures.opengl.width * 0.25);
const right = Math.ceil(captures.opengl.width * 0.75);
const top = Math.floor(captures.opengl.height * 0.15);
const bottom = Math.ceil(captures.opengl.height * 0.85);
let centerSum = 0;
let centerDifferent = 0;
let centerPixels = 0;
for (let i = 0; i < pixels * 4; i += 4) {
    let maxDiff = 0;
    let pixelSum = 0;
    for (let channel = 0; channel < 3; ++channel) {
        const diff = Math.abs(captures.opengl.data[i + channel] - captures.vulkan.data[i + channel]);
        sum += diff;
        pixelSum += diff;
        if (diff > maxDiff) maxDiff = diff;
    }
    if (maxDiff > 8) different++;
    const pixel = i / 4;
    const x = pixel % captures.opengl.width;
    const y = Math.floor(pixel / captures.opengl.width);
    if (x >= left && x < right && y >= top && y < bottom) {
        centerSum += pixelSum;
        centerPixels++;
        if (maxDiff > 8) centerDifferent++;
    }
}
const mean = sum / (pixels * 3);
const fraction = different / pixels;
const centerMean = centerSum / (centerPixels * 3);
const centerFraction = centerDifferent / centerPixels;
console.log(JSON.stringify({out, size: [captures.opengl.width, captures.opengl.height],
                            meanAbsDiff: Number(mean.toFixed(4)), fractionOver8: Number(fraction.toFixed(6)),
                            centerMeanAbsDiff: Number(centerMean.toFixed(4)),
                            centerFractionOver8: Number(centerFraction.toFixed(6))}));
assert.ok(mean < 1.0, `full frame channel difference too large: ${mean}`);
// The docked map viewport can end at a fractional device boundary on 125% Windows displays.
// This exposes backend-specific edge antialiasing around labels and coastlines.
assert.ok(fraction < 0.03, `too many differing full frame pixels: ${fraction}`);
assert.ok(centerMean < 1.5, `central globe channel difference too large: ${centerMean}`);
assert.ok(centerFraction < 0.08, `too many differing central globe pixels: ${centerFraction}`);
