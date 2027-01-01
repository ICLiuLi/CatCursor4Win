'use strict';

// During authoring, each sampler owns one pose section. The exporter still
// solves the composed pose once per frame and writes the existing motion table.
function composeClip(baseAt, {question, adjustTail, ...tracks}, metadata = {}) {
    const sections = Object.entries(tracks);
    return {
        ...metadata,
        question,
        adjustTail,
        withTracks(overrides) {
            return composeClip(baseAt, {...tracks, question, adjustTail, ...overrides}, metadata);
        },
        pose(t) {
            const pose = baseAt(t);
            for (const [section, sample] of sections) {
                Object.assign(pose[section], sample(t));
            }
            return pose;
        },
    };
}

function sitSway(t) {
    const u = Math.min(1, t/.055, (1-t)/.055);
    const blend = u*u*(3-2*u);
    return t===1 ? 0 : Math.sin(2*Math.PI*t)*blend;
}

function tiltSeatedHead(head, sway) {
    head.roll+=.26*sway;
    head.yaw+=.11*sway;
    head.pitch-=.04*Math.abs(sway);
    return head;
}

module.exports = {composeClip, sitSway, tiltSeatedHead};
