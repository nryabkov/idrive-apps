// SPDX-License-Identifier: GPL-3.0-or-later
'use strict';
/* The public synthetic head unit only. No vendor files, services or phone. */
require('./head_unit_env.js');
var fs = require('fs'), path = require('path'), assert = require('assert');
var cp = require('child_process'), dir = require('./tmp.js').dir();
var sample = require('./synthetic_carplay.js'), scenes = require('../cluster_scene.js');
var patcher = require('../carplay_patch.js'), locator = require('../carplay_locate.js');
var target = path.join(dir, 'fixture'), plan = path.join(dir, 'plan');
var src = sample.build({}), original = src.buf, loc = locator.locate(original);
var base = 'maps:/car/instrumentcluster/map';
var query = ['showSpeedLimit=yes', 'showCompass=yes', 'showETA=yes', 'maneuverLayout=topAligned'];
function run(args, reject) {
    var r = cp.spawnSync(process.execPath, [path.join(__dirname, '../carplay_patch.js'), args[0],
        '--target', target].concat(args.slice(1)), { encoding: 'utf8', timeout: 10000 });
    if (r.error) throw r.error;
    assert.strictEqual(r.status === 0, !reject, r.stderr + r.stdout);
    return r.stdout;
}
function make(add, reject) {
    run(['plan', '--panel', 'high', '--out', plan].concat(add), reject);
    return fs.readFileSync(plan, 'utf8');
}
function read(buf, start) { return buf.toString('latin1', start, buf.indexOf(0, start)); }
fs.writeFileSync(target, original);
var vanilla = make([]), plain = patcher.overlay(original, vanilla).buf;
assert(loc.showui.sceneAvailable);
var checked = [];
for (var row = 0; row <= 16; ++row) {
    var i = row === 16 ? 31 : row;
    var fields = query.filter(function (_, pos) { return (1 << pos) & i; });
    var expected = (i === 31 ? 'maps:/car/instrumentcluster' : base) + (i ? '?' + fields.join('&') : '');
    var settings = {};
    fields.reverse().forEach(function (value) { settings[value.split('=')[0]] = true; });
    if (i === 31) settings.fullCluster = true;
    var choice = scenes.fromOptions(settings);
    assert.strictEqual(choice.url, expected);
    assert.strictEqual(choice.mask, i);
    var text = make(['--scene-mask', String(choice.mask)]);
    var parsed = patcher.parsePlan(text);
    assert(!parsed.err && parsed.edits.length <= 32 && Buffer.byteLength(text) < 32768);
    parsed.edits.forEach(function (e) {
        assert(e.stock.length && e.stock.length <= 128 && e.stock.length === e.patched.length);
        assert(!parsed.edits.some(function (other) { return other !== e && other.va < e.va + e.stock.length &&
            e.va < other.va + other.stock.length; }));
    });
    assert.strictEqual(parsed.edits.length, patcher.parsePlan(vanilla).edits.length + (i ? 1 : 0));
    var overlay = patcher.overlay(original, text);
    assert(!overlay.err, overlay.err);
    assert.strictEqual(read(overlay.buf, loc.mapurl.url), base);
    assert.strictEqual(read(overlay.buf, loc.showui.url), expected);
    assert(plain.slice(0, loc.showui.url).equals(overlay.buf.slice(0, loc.showui.url)));
    var end = loc.showui.url + Math.max(40, expected.length + 1);
    assert(plain.slice(end).equals(overlay.buf.slice(end)));
    var status = run(['overlay', '--plan', plan]);
    assert(/^overlay:\s+ok$/m.test(status), status);
    assert.strictEqual(Number(/^scene:\s+(\d+)$/m.exec(status)[1]), i);
    assert(status.indexOf(expected) >= 0);
    assert(original.equals(fs.readFileSync(target)));
    checked.push(expected);
}
var active = fs.readFileSync(plan, 'utf8');
['-1', '16', '17', '30', '32', '031', '31 ', '1\n', '01', '', 'maps:/car/instrumentcluster/map', '1.0'].forEach(function (bad) {
    assert.strictEqual(make(['--scene-mask', bad], true), active);
});
assert.strictEqual(make(['--scene-mask', '1', '--scene-mask', '2'], true), active);
assert.throws(function () { scenes.fromOptions({ showSpeedLimit: 'yes' }); });
assert.throws(function () { scenes.fromOptions(JSON.parse('{"__proto__":true}')); });
assert.throws(function () { scenes.fromOptions({ customUrl: true }); });
assert.throws(function () { scenes.fromOptions({ fullCluster: true }); });
assert.throws(function () { scenes.fromOptions({ fullCluster: false }); });
for (var invalid = 16; invalid < 31; invalid++) {
    assert.strictEqual(scenes.maskOf(String(invalid)), -1);
    assert.throws(function () { scenes.parts(invalid, 64); });
    assert.throws(function () { scenes.withMask(['--panel', 'high'], invalid); });
}
var altered = Buffer.from(original);
altered[loc.showui.str + 120] ^= 1;
[altered, sample.build({ setShowUi: true }).buf, sample.build({ pointShow: true }).buf].forEach(function (b) {
    fs.writeFileSync(target, b);
    assert.strictEqual(make(['--scene-mask', '15'], true), active);
    assert(b.equals(fs.readFileSync(target)));
});
fs.writeFileSync(target, original);
var damaged = active.replace(/^(edit showui-3 .*)..$/m, '$1ff');
assert.notStrictEqual(active, damaged);
fs.writeFileSync(plan, damaged);
assert(/^overlay:\s+NO/m.test(run(['overlay', '--plan', plan])));
assert.strictEqual(make(['--scene-mask', '0']), vanilla);
assert.strictEqual(make([]), vanilla);
assert.strictEqual(new Set(checked).size, 17);
console.log('PASS 16 map scenes and 1 full layout. Initial URL unchanged, exact ShowUI strings, no other changes, unsupported inputs refused, default restored.');
console.log(checked[15]);
console.log(checked[16]);
cp.execFileSync(process.execPath, [path.join(__dirname, 'patchd_patch_test.js'), '--cluster-scene'],
    { stdio: 'inherit', timeout: 90000 });
