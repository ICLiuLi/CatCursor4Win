'use strict';

const assert = require('node:assert/strict');
const {execFileSync} = require('node:child_process');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const test = require('node:test');
const {isDeepStrictEqual} = require('node:util');
const {inflateSync} = require('node:zlib');

require('../../Resources/cat.js');
require('../native/cat_models.cjs');
const {devon} = require('../native/breed_rest.cjs');
const {CatRig} = globalThis;
const restYaw = -Math.PI/4;

test('the authoring exporter reproduces the five checked-in motion tables', () => {
    const output = fs.mkdtempSync(path.join(os.tmpdir(), 'meowse-tracks-'));
    try {
        const exporter = path.join(__dirname, '../prototypes/full-render/export-full-motion.cjs');
        execFileSync(process.execPath, [exporter, output]);
        const baseline = path.join(__dirname, '../prototypes/native-devon/full');
        for (const file of ['black.motion', 'orange.motion', 'silver.motion', 'devon.motion', 'longhair.motion']) {
            const actual = fs.readFileSync(path.join(output, file));
            const expected = fs.readFileSync(path.join(baseline, file));
            assert.ok(actual.subarray(0, 8).equals(expected.subarray(0, 8)), `${file} header changed`);
            assert.ok(inflateSync(actual.subarray(8)).equals(inflateSync(expected.subarray(8))), `${file} poses changed`);
        }
        const metadata = directory => fs.readFileSync(path.join(directory, 'motion.inc'), 'utf8').replaceAll('\r\n', '\n');
        assert.equal(metadata(output), metadata(baseline));
    } finally {
        for (const file of fs.readdirSync(output)) fs.unlinkSync(path.join(output, file));
        fs.rmdirSync(output);
    }
});

function changedSections(before, after) {
    return Object.keys(before).filter(section => !isDeepStrictEqual(before[section], after[section]));
}

function solve(clip, t) {
    CatRig.coat = 'devon';
    const pose = clip.pose(t, restYaw);
    pose.root.yaw += restYaw;
    const model = CatRig.solve(pose);
    clip.adjustTail(t, restYaw)(model.tail, model._.tr);
    return model;
}

test('seated head and question tracks can be edited independently', () => {
    const original = devon.sit;
    const t = .25;
    const headOnly = original.withTracks({head: () => original.pose(0).head});
    assert.deepEqual(changedSections(original.pose(t), headOnly.pose(t)), ['head']);
    assert.deepEqual(solve(headOnly, t).tail, solve(original, t).tail);
    assert.equal(headOnly.question(t), original.question(t));

    const questionOnly = original.withTracks({question: () => 0});
    assert.deepEqual(questionOnly.pose(t), original.pose(t));
    assert.equal(questionOnly.question(t), 0);
    assert.equal(original.question(t), t);
});

test('each sleep turn permits isolated changes to a paw and the solved tail', () => {
    for (const state of devon.cycle) {
        const original = state.turn;
        const t = .5;
        const pulse = phase => phase === 1 ? 0 : Math.sin(Math.PI*phase)**2;
        const pawOnly = original.withTracks({
            legFR: phase => {
                const paw = original.pose(phase).legFR;
                return {...paw, y: paw.y + 2*pulse(phase)};
            },
        });
        assert.deepEqual(changedSections(original.pose(t), pawOnly.pose(t)), ['legFR']);
        assert.equal(pawOnly.board(t), original.board(t));
        const before = solve(original, t);
        const pawChanged = solve(pawOnly, t);
        assert.notDeepEqual(pawChanged.legFR, before.legFR);
        for (const part of ['root', 'head', 'legFL', 'legBL', 'legBR', 'tail']) {
            assert.deepEqual(pawChanged[part], before[part], part);
        }

        const tailOnly = original.withTracks({
            adjustTail: (phase, yaw) => (tail, radius) => {
                original.adjustTail(phase, yaw)(tail, radius);
                tail.at(-1).x += pulse(phase);
            },
        });
        assert.deepEqual(tailOnly.pose(t), original.pose(t));
        assert.deepEqual(changedSections(before, solve(tailOnly, t)), ['tail', `tail${before.tail.length-1}`]);
        for (const endpoint of [0, 1]) {
            assert.deepEqual(pawOnly.pose(endpoint), original.pose(endpoint));
            assert.deepEqual(solve(tailOnly, endpoint).tail, solve(original, endpoint).tail);
        }
    }
});
