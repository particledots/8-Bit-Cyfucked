// Runs the real 8-Bit Cyfucked Mapper script with a stand-in for Logic's Scripter, fed by the engine's real MIDI stream (from
// cyf_ccdump). Also chains it with the Func Tione, Ogdoad and CELLOMATA mappers (tests/fixtures; Ogdoad uses the same CC
// numbers on its own channel), in every order, to show they can share a track. Adapted from CELLOMATA's mapper test.
// Usage: CYF_CCDUMP=<path> node mapper_test.js <Cyfucked-Mapper.js> <FuncTione-Mapper.js> <Ogdoad-Mapper.js> <Cellomata-Mapper.js>

"use strict";
const fs = require("fs");
const vm = require("vm");
const { execFileSync } = require("child_process");

let checks = 0, failures = 0;
function expect(ok, what) { checks++; if (!ok) { failures++; console.log("FAIL: " + what); } }

const scriptText = fs.readFileSync(process.argv[2], "utf8");
const toneText = fs.readFileSync(process.argv[3], "utf8");
const ogdoadText = fs.readFileSync(process.argv[4], "utf8");
const cellomataText = fs.readFileSync(process.argv[5], "utf8");
const dumpExe = process.env.CYF_CCDUMP;

function readDump(seconds, channel) {
    const d = { events: [], notes: 0, finals: [] };
    for (const line of execFileSync(dumpExe, [String(seconds), String(channel)], { maxBuffer: 1 << 28 }).toString().trim().split("\n")) {
        const p = line.split(" ");
        if (p[0] === "final") d.finals[+p[1]] = +p[2];
        else if (p[0] === "note") d.notes++;
        else d.events.push({ sample: +p[0], channel: +p[1], cc: +p[2], value: +p[3] });
    }
    return d;
}
const CH = 8, COARSE = [0, 20, 21, 22, 23], FINE = [0, 52, 53, 54, 55], NAMES = ["", "CV 1", "CV 2", "CV 3", "CV 4"];
const dump = readDump(60, CH), events = dump.events;
expect(events.length > 1000 && dump.notes > 200, "the engine produced a stream (" + events.length + " CC, " + dump.notes + " note messages)");
expect(events.every(e => e.channel === CH && (COARSE.includes(e.cc) || FINE.includes(e.cc))), "only CC 20-23 and 52-55 on channel 8");
const truth = [[], [], [], [], []];
{
    const coarse = [0, 0, 0, 0, 0];
    for (const e of events) {
        const c = COARSE.indexOf(e.cc), f = FINE.indexOf(e.cc);
        if (c > 0) coarse[c] = e.value;
        if (f > 0) truth[f].push((coarse[f] * 128 + e.value) / 16383);
    }
}
for (const k of [1, 2, 3, 4]) {
    expect(truth[k].length > 200, NAMES[k] + " moves (" + truth[k].length + " values)");
    expect(Math.round(truth[k][truth[k].length - 1] * 16383) === dump.finals[k], NAMES[k] + ": the last value sent is the register's");
}

// ---- A stand-in for Scripter ---------------------------------------------------------------------------------
function makeScripter(text, settings, callParameterChanged, passTo) {
    const out = { passed: [], targets: [] };
    class Event { send() { out.passed.push(this); if (passTo) passTo(this); } trace() {} }
    class ControlChange extends Event { constructor(o) { super(); Object.assign(this, { channel: 1, number: 0, value: 0 }, o); } }
    class NoteOn extends Event { constructor(o) { super(); Object.assign(this, { channel: 1, pitch: 60, velocity: 100 }, o); } }
    class NoteOff extends Event { constructor(o) { super(); Object.assign(this, { channel: 1, pitch: 60, velocity: 0 }, o); } }
    class PitchBend extends Event { constructor(o) { super(); Object.assign(this, { channel: 1, value: 0 }, o); } }
    class TargetEvent { constructor() { this.target = ""; this.value = 0; } send() { out.targets.push({ target: this.target, value: this.value }); } }
    const values = {};
    const sandbox = {
        Event, ControlChange, NoteOn, NoteOff, PitchBend, TargetEvent, Math,
        GetParameter: (name) => { if (!(name in values)) throw new Error("GetParameter unknown name " + name); return values[name]; },
        Trace: () => {},
    };
    vm.createContext(sandbox);
    vm.runInContext(text, sandbox);
    const params = vm.runInContext("PluginParameters", sandbox);
    params.forEach(p => { if (p.type !== "target") values[p.name] = p.defaultValue !== undefined ? p.defaultValue : 0; });
    for (const [name, v] of Object.entries(settings)) {
        if (!(name in values)) throw new Error("test uses unknown setting " + name);
        values[name] = v;
        if (callParameterChanged) sandbox.ParameterChanged(params.findIndex(p => p.name === name), v);
    }
    return { sandbox, params, out, values };
}
const near = (a, b) => Math.abs(a - b) < 1e-9;
const lane = (s, n) => s.out.targets.filter(t => t.target === "Lane " + n + " target").map(t => t.value);

// ---- 1. The script itself
{
    const { params } = makeScripter(scriptText, {}, false);
    const names = params.map(p => p.name);
    expect(params.length === 33 && new Set(names).size === 33, "33 settings (channel + 8 lanes x 4), all with their own name");
    expect(params.filter(p => p.type === "target").length === 8, "8 Learn targets");
    expect(params.every(p => ["lin", "menu", "target"].includes(p.type)), "only setting types Scripter knows");
    expect(params[0].name === "Cyfucked MIDI channel" && params[0].defaultValue === 8, "channel setting, 8 by default");
    expect(params.find(p => p.name === "Lane 1 source").valueStrings.join() === "Off,CV 1,CV 2,CV 3,CV 4", "Source menu in its fixed order");
    expect(/^[\x09\x0a\x0d -~]*$/.test(scriptText), "plain characters only (safe to paste)");
}

// ---- 2. Nothing set up: its CC stops, everything else passes
{
    const s = makeScripter(scriptText, {}, false);
    const { ControlChange, NoteOn, NoteOff, PitchBend } = s.sandbox;
    for (const e of events) s.sandbox.HandleMIDI(new ControlChange({ channel: CH, number: e.cc, value: e.value }));
    expect(s.out.passed.length === 0 && s.out.targets.length === 0, "the whole stream stops at the mapper, no knob moves");
    const others = [new NoteOn({ pitch: 64 }), new NoteOff({ pitch: 64 }), new NoteOn({ channel: CH, pitch: 45 }), new PitchBend({ value: 1000 }),
                    new ControlChange({ channel: 1, number: 1, value: 90 }), new ControlChange({ channel: 16, number: 20, value: 90 }),
                    new ControlChange({ channel: CH, number: 7, value: 100 })];
    others.forEach(e => s.sandbox.HandleMIDI(e));
    expect(s.out.passed.length === others.length && s.out.passed.every((e, i) => e === others[i]), "notes, pitch bend and other CC pass unchanged");
}

// ---- 3. Lanes set up, real stream
const dedupe = a => a.filter((v, i) => i === 0 || v !== a[i - 1]);
const eq = (a, b) => a.length === b.length && a.every((v, i) => near(v, b[i]));
for (const viaPanel of [true, false]) {
    const how = viaPanel ? " (settings changed in the panel)" : " (settings restored with a project)";
    const s = makeScripter(scriptText, { "Lane 1 source": 1, "Lane 2 source": 2, "Lane 2 min %": 30, "Lane 2 max %": 70,
                                         "Lane 3 source": 3, "Lane 3 min %": 100, "Lane 3 max %": 0, "Lane 8 source": 4 }, viaPanel);
    for (const e of events) s.sandbox.HandleMIDI(new s.sandbox.ControlChange({ channel: CH, number: e.cc, value: e.value }));
    expect(eq(lane(s, 1), dedupe(truth[1])), "lane 1 follows CV 1 value for value" + how);
    expect(eq(lane(s, 2), dedupe(truth[2].map(v => 0.3 + 0.4 * v))), "lane 2 follows CV 2 at 30..70%" + how);
    expect(eq(lane(s, 3), dedupe(truth[3].map(v => 1 - v))), "lane 3 follows CV 3 upside down" + how);
    expect(eq(lane(s, 8), dedupe(truth[4])), "lane 8 follows CV 4" + how);
    expect(lane(s, 4).length === 0, "a lane set to Off never moves" + how);
}

// ---- 4. Another channel
{
    const d = readDump(10, 11);
    expect(d.events.length > 100 && d.events.every(e => e.channel === 11), "CC channel 11: the engine sends there");
    const s = makeScripter(scriptText, { "Cyfucked MIDI channel": 11, "Lane 1 source": 1 }, true);
    for (const e of events.slice(0, 200)) s.sandbox.HandleMIDI(new s.sandbox.ControlChange({ channel: CH, number: e.cc, value: e.value }));
    expect(s.out.targets.length === 0 && s.out.passed.length === 200, "channel 11 set: channel 8 is left alone");
    for (const e of d.events) s.sandbox.HandleMIDI(new s.sandbox.ControlChange({ channel: 11, number: e.cc, value: e.value }));
    expect(s.out.targets.length > 20 && s.out.passed.length === 200, "channel 11 set: channel 11 is mapped and stopped");
}

// ---- 5. Sharing a track with Func Tione (channel 14), CELLOMATA (channel 5) and Ogdoad (channel 16, whose CC 20-23 and 52-55 are its own)
{
    const mixed = [];
    let k = 0;
    for (const e of events) {
        mixed.push({ channel: CH, number: e.cc, value: e.value });
        const v = (k * 37) % 16384, w = (k * 91) % 16384; k++;
        mixed.push({ channel: 16, number: 20, value: v >> 7 }, { channel: 16, number: 52, value: v & 127 });
        mixed.push({ channel: 5, number: 24, value: v >> 7 }, { channel: 5, number: 56, value: v & 127 });
        mixed.push({ channel: 14, number: 80, value: w >> 7 }, { channel: 14, number: 81, value: w & 127 });
    }
    const ogSource = makeScripter(ogdoadText, {}, false).params.find(p => p.name === "Lane 1 source").valueStrings;
    const kinds = { G: { text: cellomataText, settings: { "Lane 1 source": 1 } },
                    C: { text: scriptText, settings: { "Lane 1 source": 1, "Lane 2 source": 3 } },
                    F: { text: toneText, settings: { "Lane 1 source": 1 } },
                    O: { text: ogdoadText, settings: Object.fromEntries([1, 2, 3, 4, 5, 6, 7, 8].map(i => ["Lane " + i + " source", i])) } };
    expect(ogSource.length > 8, "the Ogdoad mapper is the real one");
    const carry = (to, ev) => new to.sandbox[ev.constructor.name](Object.assign({}, ev));
    const orders = (rest) => rest.length < 2 ? [rest] : rest.split("").flatMap(x => orders(rest.replace(x, "")).map(o => x + o));
    for (const order of orders("CFOG")) {
        const instrument = [], made = {};
        let next = ev => instrument.push(ev);
        for (const letter of order.split("").reverse()) {
            const m = makeScripter(kinds[letter].text, kinds[letter].settings, true, next);
            made[letter] = m;
            next = ev => m.sandbox.HandleMIDI(carry(m, ev));
        }
        const first = made[order[0]];
        for (const m of mixed) first.sandbox.HandleMIDI(new first.sandbox.ControlChange(m));
        first.sandbox.HandleMIDI(new first.sandbox.NoteOn({ pitch: 50 }));
        expect(eq(lane(made.C, 1), dedupe(truth[1])) && eq(lane(made.C, 2), dedupe(truth[3])), "its own lanes follow its own values, order " + order);
        expect(lane(made.G, 1).length > 100, "CELLOMATA's lane moves, order " + order);
        expect(lane(made.F, 1).length > 100, "Func Tione's lane moves, order " + order);
        expect([1, 2, 3, 4, 5, 6, 7, 8].some(i => lane(made.O, i).length > 100), "Ogdoad's lane moves, order " + order);
        expect(instrument.length === 1 && instrument[0].pitch === 50, "only the note reaches the instrument, order " + order);
    }
}

if (failures === 0) console.log("mapper tests: " + checks + " checks passed");
else console.log("mapper tests: " + failures + " of " + checks + " checks FAILED");
process.exit(failures === 0 ? 0 : 1);
