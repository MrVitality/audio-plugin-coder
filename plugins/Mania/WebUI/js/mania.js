/* =====================================================================
   Mania UI (production). Built from Design/v1-test.html (approved v1).

   PLUGIN mode  (window.__JUCE__ injected by JUCE):
     - 100 parameters bind to WebSliderRelay / WebToggleButtonRelay / WebComboBoxRelay
       (element ids == parameter ids, see .ideas/parameter-spec.md)
     - actions call native functions; engine state arrives as backend events:
         "hostInfo" {bpm, ppq, playing, canUndo, canRedo, preview, previewing, fx}   (30 Hz)
         "session"  {packs, loops, status, scanning, banned, slots[4], historyPos, historyLen}
         "lanes"    [{type, loop:{name, path, bpm, bars, keyText, keyHeard, user, retuneText, rating, alt,
                      peaks[], onsets[], seconds}|null, cropStart, cropLen, nudge, rev, oct, out, gated}] x9
         "meters"   {lanes:[{level, play, on, wait}] x9, master:[l, r], masterOn, masterWait}   (30 Hz)
                    on = the lane is heard now; wait = a start / stop is queued for the next grid line
         "toast"    {html}
   PREVIEW mode (plain browser over http): simulated engine, same UI.
   ===================================================================== */
import * as Juce from "./juce/index.js";

const IS_PLUGIN = window.__MANIA_HOST__ === true;
const IS_MAC = /Mac|iPhone|iPad/.test(navigator.platform || "") || /Macintosh/.test(navigator.userAgent || "");
const FILE_APP = IS_MAC ? "Finder" : "Explorer", MOD_KEY = IS_MAC ? "Cmd" : "Ctrl";
const EXPORTS = IS_MAC ? "Music/Mania/Exports" : "Music\\Mania\\Exports";
const $ = (s, r = document) => r.querySelector(s);
const el = (tag, cls, html) => { const e = document.createElement(tag); if (cls) e.className = cls; if (html != null) e.innerHTML = html; return e; };

/* ---------- fit-to-window scaling (window aspect is locked by the editor) ---------- */
const UI = $("#plugin-ui"); let SCALE = 1;
const DESIGN_W = 1240, DESIGN_H = 720;
function fit() {
  SCALE = Math.min(innerWidth / DESIGN_W, innerHeight / DESIGN_H);
  UI.style.transform = `scale(${SCALE})`;
  lanes.forEach(l => l.sizeCanvas());
}

/* ---------- seeded RNG (preview only; the plugin seeds in C++) ---------- */
let seed = (Math.random() * 2 ** 32) >>> 0;
function rng() { seed += 0x6D2B79F5; let t = seed; t = Math.imul(t ^ t >>> 15, t | 1);
  t ^= t + Math.imul(t ^ t >>> 7, t | 61); return ((t ^ t >>> 14) >>> 0) / 4294967296; }
const pick = a => a[Math.floor(rng() * a.length)];
const seedLabel = () => (seed >>> 0).toString(16).toUpperCase().padStart(8, "0").replace(/(.{4})/, "$1-");

/* ---------- music helpers ---------- */
const NOTES = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"];
const TYPES = ["KICK", "BASS", "HATS", "CLAP", "PERC", "TOPS", "LEAD", "VOCAL"];
const LANE_DEFAULT = ["KICK", "BASS", "HATS", "CLAP", "PERC", "PERC", "TOPS", "LEAD", "VOCAL"];
const NEVER_GATE = new Set(["KICK", "BASS", "LEAD", "VOCAL"]);
const DRUM_TYPES = new Set(["KICK", "HATS", "CLAP", "PERC", "TOPS"]);
const previewRatings = {};   // preview mode only; the plugin keeps ratings in C++
const keyName = (pc, minor) => NOTES[pc] + (minor ? "m" : "");
function keyDistance(loop, root, minor) {
  let pc = loop.pc;
  if (loop.minor !== minor) pc = minor ? (pc + 9) % 12 : (pc + 3) % 12;
  let d = (root - pc + 12) % 12; if (d > 6) d -= 12; return d;
}

/* ---------- session view-model ---------- */
const session = { packs: 0, loops: 0, status: "", bpm: 126, playing: false, canUndo: false, canRedo: false,
  meters: null, slots: [false, false, false, false], historyPos: 0, historyLen: 0, preview: false, previewing: false, fx: "" };

/* =====================================================================
   PARAMETERS
   ===================================================================== */
const fmtDb = v => v <= -59.9 ? "\u2212inf dB" : (v > 0 ? "+" : v < 0 ? "\u2212" : "") + Math.abs(v).toFixed(1) + " dB";
const hz = f => f >= 1000 ? (f / 1000).toFixed(f >= 10000 ? 0 : 1) + "k" : Math.round(f) + "";
const fmtFilter = v => Math.abs(v) < .03 ? "Off" : v < 0 ? "LP " + hz(200 * Math.pow(100, 1 + v)) : "HP " + hz(20 * Math.pow(200, v));
const fmtPan = v => Math.abs(v) < .02 ? "C" : (v < 0 ? "L" : "R") + Math.round(Math.abs(v) * 100);

const P = {}; const listeners = {};
const defSlider = (id, min, max, def, fmt) => (P[id] = { kind: "slider", v: def, def, min, max, fmt });
const defToggle = (id, def) => (P[id] = { kind: "toggle", v: def, def });
const defChoice = (id, def, n) => (P[id] = { kind: "choice", v: def, def, n });
defSlider("master_vol", -60, 6, 0, fmtDb); defSlider("trim", 0, 100, 50, v => Math.round(v) + "%");
defToggle("key_on", 1); defToggle("limiter_on", 1);
defChoice("key_root", 9, 12); defChoice("key_scale", 0, 2); defChoice("transients", 0, 4);
defChoice("fill_every", 0, 3); defChoice("fill_style", 0, 3);
defChoice("launch_q", 2, 5); defToggle("master_play", 1);
defSlider("energy", 0, 100, 100, v => Math.round(v) + "%");
for (let n = 1; n <= 9; n++) {
  defSlider(`lane${n}_vol`, -60, 6, 0, fmtDb); defSlider(`lane${n}_pan`, -1, 1, 0, fmtPan); defSlider(`lane${n}_filter`, -1, 1, 0, fmtFilter);
  defToggle(`lane${n}_mute`, 0); defToggle(`lane${n}_solo`, 0); defToggle(`lane${n}_lock`, 0);
  defSlider(`lane${n}_swing`, 0, 100, 0, v => Math.round(v) + "%");
  defSlider(`lane${n}_chop`, 0, 100, 0, v => Math.round(v) + "%");
  defSlider(`lane${n}_verb`, 0, 100, 0, v => Math.round(v) + "%");
  defSlider(`lane${n}_delay`, 0, 100, 0, v => Math.round(v) + "%");
}

/** Set a parameter locally; push it to JUCE unless the change came from JUCE. */
function setParam(id, v, silent = false, fromHost = false) {
  const p = P[id]; p.v = v;
  if (IS_PLUGIN && !fromHost) pushToHost(id, v);
  (listeners[id] || []).forEach(f => f(v));
  if (!silent) onParamChanged(id);
}
const on = (id, f) => (listeners[id] = listeners[id] || []).push(f);

function bindHostParameters() {
  for (const [id, p] of Object.entries(P)) {
    if (p.kind === "slider") {
      const st = p.st = Juce.getSliderState(id);
      const pull = () => setParam(id, st.getScaledValue(), false, true);
      st.valueChangedEvent.addListener(pull); st.propertiesChangedEvent.addListener(pull);
    } else if (p.kind === "toggle") {
      const st = p.st = Juce.getToggleState(id);
      const pull = () => setParam(id, st.getValue() ? 1 : 0, false, true);
      st.valueChangedEvent.addListener(pull); st.propertiesChangedEvent.addListener(pull);
    } else {
      const st = p.st = Juce.getComboBoxState(id);
      const pull = () => { if (st.properties.choices.length) setParam(id, st.getChoiceIndex(), false, true); };
      st.valueChangedEvent.addListener(pull); st.propertiesChangedEvent.addListener(pull);
    }
  }
}
function pushToHost(id, v) {
  const p = P[id]; if (!p.st) return;
  if (p.kind === "slider") {
    const pr = p.st.properties, prop = Math.max(0, Math.min(1, (v - pr.start) / ((pr.end - pr.start) || 1)));
    p.st.setNormalisedValue(Math.pow(prop, pr.skew || 1));
  } else if (p.kind === "toggle") p.st.setValue(!!v);
  else p.st.setChoiceIndex(v);
}
const gestureStart = id => { if (IS_PLUGIN && P[id].st) P[id].st.sliderDragStarted(); else remember(); };
const gestureEnd = id => { if (IS_PLUGIN && P[id].st) P[id].st.sliderDragEnded(); };

/* =====================================================================
   NATIVE BRIDGE
   ===================================================================== */
const fnCache = {};
function native(name, ...args) {
  if (!IS_PLUGIN) return Promise.resolve(null);
  const known = (window.__JUCE__.initialisationData.__juce__functions || []).includes(name);
  if (!known) { toast(`<b>${name}</b> arrives in a later build`); return Promise.resolve(null); }
  return (fnCache[name] = fnCache[name] || Juce.getNativeFunction(name))(...args);
}
function onBackend(event, fn) { if (IS_PLUGIN) window.__JUCE__.backend.addEventListener(event, fn); }

/* =====================================================================
   UNDO / REDO (preview: snapshots; plugin: juce::UndoManager)
   ===================================================================== */
const undoStack = [], redoStack = [];
const snapshot = () => JSON.stringify({ p: Object.fromEntries(Object.entries(P).map(([k, o]) => [k, o.v])),
  lanes: lanes.map(l => ({ type: l.type, loop: l.loop ? l.loop.id : 0, semis: l.semis, cropStart: l.cropStart, cropLen: l.cropLen, nudge: l.nudge,
    rev: l.rev, oct: l.oct, out: l.out })) });
function remember() { if (IS_PLUGIN) return; undoStack.push(snapshot()); if (undoStack.length > 200) undoStack.shift(); redoStack.length = 0; refreshUndo(); }
function restore(s) {
  const o = JSON.parse(s);
  Object.entries(o.p).forEach(([k, v]) => setParam(k, v, true));
  o.lanes.forEach((ls, i) => { const l = lanes[i]; l.type = ls.type; l.loop = pool.find(p => p.id === ls.loop) || null;
    l.semis = ls.semis; l.cropStart = ls.cropStart; l.cropLen = ls.cropLen; l.nudge = ls.nudge;
    l.rev = !!ls.rev; l.oct = ls.oct | 0; l.out = !!ls.out; l.refresh(); });
  refreshAll();
}
function undo() { if (IS_PLUGIN) return native("undo"); if (!undoStack.length) return; redoStack.push(snapshot()); restore(undoStack.pop()); refreshUndo(); }
function redo() { if (IS_PLUGIN) return native("redo"); if (!redoStack.length) return; undoStack.push(snapshot()); restore(redoStack.pop()); refreshUndo(); }
function refreshUndo() {
  $("#btn_undo").disabled = IS_PLUGIN ? !session.canUndo : !undoStack.length;
  $("#btn_redo").disabled = IS_PLUGIN ? !session.canRedo : !redoStack.length;
}

/* =====================================================================
   CONTROLS
   ===================================================================== */
function polar(cx, cy, r, deg) { const a = deg * Math.PI / 180; return [cx + r * Math.sin(a), cy - r * Math.cos(a)]; }
function arc(cx, cy, r, a0, a1) {
  if (Math.abs(a1 - a0) < .01) return "";
  const [x0, y0] = polar(cx, cy, r, a0), [x1, y1] = polar(cx, cy, r, a1);
  return `M${x0} ${y0}A${r} ${r} 0 ${Math.abs(a1 - a0) > 180 ? 1 : 0} ${a1 > a0 ? 1 : 0} ${x1} ${y1}`;
}
function knob(host, id, { size = 30, label, bipolar = false }) {
  const { min, max } = P[id];
  const k = el("div", "knob"); k.id = id;
  const c = size / 2, r = c - 2.5;
  k.innerHTML = `<svg width="${size}" height="${size}"><circle cx="${c}" cy="${c}" r="${r - 3.5}" fill="#08080D" stroke="#1F1F2A"/>
    <path fill="none" stroke="#2E2E3D" stroke-width="3" d="${arc(c, c, r, -135, 135)}"/>
    <path class="val" fill="none" stroke="#9333EA" stroke-width="3"/><line class="ptr" stroke="#FAFAFA" stroke-width="2" stroke-linecap="round"/></svg>
    <div class="kv"></div>${label ? `<span class="lbl kl">${label}</span>` : ""}`;
  host.appendChild(k);
  const val = $(".val", k), ptr = $(".ptr", k), kv = $(".kv", k);
  function draw(v) {
    const a = -135 + 270 * (v - min) / (max - min), a0 = bipolar ? 0 : -135;
    val.setAttribute("d", arc(c, c, r, Math.min(a0, a), Math.max(a0, a)));
    const [x0, y0] = polar(c, c, 2, a), [x1, y1] = polar(c, c, r - 6, a);
    ptr.setAttribute("x1", x0); ptr.setAttribute("y1", y0); ptr.setAttribute("x2", x1); ptr.setAttribute("y2", y1);
    kv.textContent = (label ? label + " " : "") + P[id].fmt(v);
  }
  on(id, draw); draw(P[id].v);
  let y0, v0;
  k.addEventListener("pointerdown", e => { e.preventDefault(); k.setPointerCapture(e.pointerId); k.classList.add("drag");
    y0 = e.clientY; v0 = P[id].v; gestureStart(id); });
  k.addEventListener("pointermove", e => { if (!k.classList.contains("drag")) return;
    const sens = (e.shiftKey ? .0012 : .006) / SCALE; let v = v0 + (y0 - e.clientY) * sens * (max - min);
    v = Math.max(min, Math.min(max, v)); if (bipolar && Math.abs(v) < .03 * (max - min) / 2) v = 0; setParam(id, v); });
  const end = () => { if (k.classList.contains("drag")) { k.classList.remove("drag"); gestureEnd(id); } };
  k.addEventListener("pointerup", end); k.addEventListener("pointercancel", end);
  k.addEventListener("dblclick", () => { gestureStart(id); setParam(id, P[id].def); gestureEnd(id); });
  k.addEventListener("wheel", e => { e.preventDefault(); const st = (max - min) / 100 * (e.deltaY < 0 ? 1 : -1);
    setParam(id, Math.max(min, Math.min(max, P[id].v + st))); }, { passive: false });
  return k;
}
function toggle(btn, id) {
  on(id, v => btn.classList.toggle("on", !!v)); btn.classList.toggle("on", !!P[id].v);
  btn.addEventListener("click", () => { remember(); setParam(id, P[id].v ? 0 : 1); });
}
function segmented(box, id) {
  const btns = [...box.querySelectorAll(".btn")];
  const draw = v => btns.forEach(b => b.classList.toggle("on", +b.dataset.v === v));
  on(id, draw); draw(P[id].v);
  btns.forEach(b => b.addEventListener("click", () => { if (+b.dataset.v === P[id].v) return; remember(); setParam(id, +b.dataset.v); }));
}

/** A caret button that picks one of a choice parameter's values from a menu. */
function choiceMenu(btn, id, options, labelOf, head) {
  const draw = v => { btn.innerHTML = labelOf(options[v] || options[0]); };
  on(id, draw); draw(P[id].v);
  btn.addEventListener("click", e => { e.stopPropagation();
    showMenu(btn, [...(head ? [{ head }] : []), ...options.map((o, i) => ({ label: o.label, hint: o.hint, sel: i === P[id].v,
      act: () => { if (i !== P[id].v) { remember(); setParam(id, i); } } }))]); });
}

/* ---------- menus & toast ---------- */
const MENU = $("#menu");
function showMenu(anchor, items) {
  MENU.innerHTML = "";
  items.forEach(it => {
    if (it === "-") return MENU.appendChild(el("div", "sep"));
    if (it.head) return MENU.appendChild(el("div", "lbl mh", it.head));
    const m = el("div", "mi" + (it.sel ? " sel" : ""), `<span>${it.label}</span>${it.hint != null ? `<small>${it.hint}</small>` : ""}`);
    m.addEventListener("click", ev => { ev.stopPropagation(); hideMenu(); it.act(); });
    MENU.appendChild(m);
  });
  const ur = UI.getBoundingClientRect(), ar = anchor.getBoundingClientRect();
  MENU.style.left = (ar.left - ur.left) / SCALE + "px"; MENU.classList.add("show");
  let top = (ar.bottom - ur.top) / SCALE + 4;
  if (top + MENU.offsetHeight > 700) top = (ar.top - ur.top) / SCALE - MENU.offsetHeight - 4;
  MENU.style.top = top + "px";
}
function hideMenu() { MENU.classList.remove("show"); }
let toastT;
function toast(html) { const t = $("#toast"); t.innerHTML = html; t.classList.add("show"); clearTimeout(toastT); toastT = setTimeout(() => t.classList.remove("show"), 2600); }

/* =====================================================================
   PREVIEW POOL (fictional pack + file names; plugin mode never uses this)
   ===================================================================== */
const PACKS = ["Warehouse Tools Vol 2", "Late Night Tech", "Open Format Hits Kit"];
let pool = [];
function buildPool() {
  pool = []; let n = 0;
  const bpms = [124, 125, 126, 126, 128];
  const words = { KICK: ["Kick"], BASS: ["Bass", "Bassline", "Sub"], HATS: ["Hats", "HiHat", "OpenHat"],
    CLAP: ["Clap", "Snare"], PERC: ["Perc", "Conga", "Shaker", "Rim"], TOPS: ["Top", "Ride", "TopLoop"],
    LEAD: ["Lead", "Chords", "Stab", "Arp", "Pluck"], VOCAL: ["Vox", "Vocal", "Chant"] };
  PACKS.forEach((p, pi) => TYPES.forEach(t => {
    const count = t === "PERC" ? 14 : t === "VOCAL" ? 6 : 10;
    for (let i = 0; i < count; i++) {
      const tonal = t === "BASS" || t === "LEAD" || (t === "PERC" && rng() < .35) || t === "VOCAL";
      const pc = Math.floor(rng() * 12), minor = rng() < .7, bpm = pick(bpms);
      const bars = t === "VOCAL" || t === "LEAD" ? pick([4, 8]) : pick([1, 2, 2, 4]);
      const name = [p.split(" ")[0].slice(0, 4).toUpperCase(), pick(words[t]), bpm, tonal ? keyName(pc, minor) : null,
        String(i + 1).padStart(2, "0")].filter(Boolean).join("_") + ".wav";
      pool.push({ id: ++n, type: t, pack: pi, path: `${PACKS[pi]}\\${name}`, name, bpm, bars, tonal, pc, minor,
        tunedPerc: t === "PERC" && tonal, events: makeEvents(t, bars) });
      const lp = pool[pool.length - 1]; lp.onsets = lp.events.map(e => e.s / (bars * 16)); lp.seconds = bars * 240 / bpm;
    }
  }));
  session.packs = PACKS.length; session.loops = pool.length;
}
function makeEvents(type, bars) {
  const ev = [], steps = bars * 16;
  for (let s = 0; s < steps; s++) {
    const b = s % 16, r = rng();
    switch (type) {
      case "KICK": if (b % 4 === 0) ev.push({ s, a: .95, d: 3.2 }); break;
      case "CLAP": if (b === 4 || b === 12) ev.push({ s, a: .8, d: 2.4 }); else if (r < .05) ev.push({ s, a: .35, d: 1 }); break;
      case "HATS": if (b % 4 === 2) ev.push({ s, a: .55 + r * .15, d: 1.6 }); else if (b % 2 === 1 && r < .6) ev.push({ s, a: .25, d: .7 }); break;
      case "TOPS": ev.push({ s, a: (b % 4 === 2 ? .6 : .32) + r * .1, d: 1.2 }); break;
      case "PERC": if (r < .32) ev.push({ s, a: .35 + r * .9, d: 1.4 }); break;
      case "BASS": if (b % 4 === 2 || (b % 4 === 3 && r < .3)) ev.push({ s, a: .62 + r * .1, d: 1.6, sus: true }); break;
      case "LEAD": if (b === 0 || b === 6 || (b === 10 && r < .7) || (b === 14 && r < .4)) ev.push({ s, a: .58 + r * .2, d: 3.5, sus: true }); break;
      case "VOCAL": if (b === 0 && s % 32 === 0) ev.push({ s, a: .7, d: 14, sus: true, voc: true }); break;
    }
  }
  return ev;
}

/* =====================================================================
   LANES
   ===================================================================== */
const DICE = `<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><rect x="3" y="3" width="18" height="18"/><circle cx="8.5" cy="8.5" r="1.2" fill="currentColor"/><circle cx="15.5" cy="15.5" r="1.2" fill="currentColor"/><circle cx="15.5" cy="8.5" r="1.2" fill="currentColor"/><circle cx="8.5" cy="15.5" r="1.2" fill="currentColor"/></svg>`;
const CHEV = `<svg viewBox="0 0 12 12" fill="none" stroke="currentColor" stroke-width="1.6"><path d="M2 4l4 4 4-4"/></svg>`;
const ARROW_L = `<svg viewBox="0 0 10 10" fill="currentColor"><path d="M7 1 2 5l5 4z"/></svg>`;
const ARROW_R = `<svg viewBox="0 0 10 10" fill="currentColor"><path d="M3 1l5 4-5 4z"/></svg>`;
const GRIP = `<svg class="grip" viewBox="0 0 16 10" fill="currentColor"><circle cx="3" cy="2.5" r="1.3"/><circle cx="8" cy="2.5" r="1.3"/><circle cx="13" cy="2.5" r="1.3"/><circle cx="3" cy="7.5" r="1.3"/><circle cx="8" cy="7.5" r="1.3"/><circle cx="13" cy="7.5" r="1.3"/></svg>`;
const lanes = [];
let openDrawer = null;

class Lane {
  constructor(n) {
    this.n = n; this.type = LANE_DEFAULT[n - 1]; this.loop = null; this.semis = 0;
    this.rev = false; this.oct = 0; this.out = false; this.hostGated = null;
    this.cropStart = 0; this.cropLen = 0; this.nudge = 0; this.level = 0; this.peak = 0; this.peakT = 0; this.play = null;
    const row = this.row = el("div", "lane"); row.id = `lane${n}`;
    row.innerHTML = `<div class="idx">${n}</div>
      <div class="lname"><div class="ltype"><span></span><span class="caret"></span></div><div class="lfile"></div><div class="badges"></div></div>
      <div class="wavewrap"><canvas></canvas></div>
      <div class="ctrls">
        <button class="btn lock" id="lane${n}_lock">Lock</button>
        <button class="btn icon arrow" data-step="-1" title="Previous loop of this type">${ARROW_L}</button><button class="btn icon dice" id="lane${n}_respin" title="Re-spin this lane (${n})">${DICE}</button><button class="btn icon arrow" data-step="1" title="Next loop of this type">${ARROW_R}</button>
        <button class="btn ms" id="lane${n}_mute">M</button>
        <button class="btn ms solo" id="lane${n}_solo">S</button>
        <span class="kvol"></span><span class="kflt"></span>
        <div class="meter"><i></i><em></em></div>
        <button class="chev" title="Pan, swing, chop, sends, octave, reverse, own out, crop, nudge">${CHEV}</button>
        <div class="drag" id="lane${n}_drag" title="Drag this loop into your DAW">${GRIP}DRAG<svg class="ring" viewBox="0 0 54 40" preserveAspectRatio="none"><rect x="0.5" y="0.5" width="53" height="39" fill="none" stroke="#AA5AF7" stroke-width="1" pathLength="100" stroke-dasharray="0 100"/></svg></div>
      </div>`;
    $("#lanes").appendChild(row);
    this.cv = $("canvas", row); this.ctx = this.cv.getContext("2d"); this.wrap = $(".wavewrap", row);
    knob($(".kvol", row), `lane${n}_vol`, { label: "Vol" });
    knob($(".kflt", row), `lane${n}_filter`, { label: "Flt", bipolar: true });
    toggle($(`#lane${n}_lock`, row), `lane${n}_lock`);
    this.muteBtn = $(`#lane${n}_mute`, row);
    toggle(this.muteBtn, `lane${n}_mute`);
    this.muteBtn.title = `Stop / start this lane on the next beat or bar line (MIDI ${NOTES[n - 1]}2)`;
    toggle($(`#lane${n}_solo`, row), `lane${n}_solo`);
    on(`lane${n}_lock`, v => row.classList.toggle("locked", !!v));
    $(`#lane${n}_respin`, row).addEventListener("click", () => actions.respin(this));
    row.querySelectorAll(".arrow").forEach(b => b.addEventListener("click", () => actions.step(this, +b.dataset.step)));
    $(".ltype", row).addEventListener("click", e => { e.stopPropagation(); this.typeMenu(); });
    $(".chev", row).addEventListener("click", e => { e.stopPropagation(); toggleDrawer(this); });
    this.dragEl = $(`#lane${n}_drag`, row); setupDrag(this.dragEl, () => [this]);
    this.cropDrag();
    this.refresh();
  }
  get gated() { return P.transients.v > 0 && (this.hostGated != null ? this.hostGated : !NEVER_GATE.has(this.type)); }

  /* ---- preview engine ---- */
  candidates() {
    const keyOn = P.key_on.v, root = P.key_root.v, minor = P.key_scale.v === 0;
    let c = pool.filter(p => p.type === this.type && previewRatings[p.id] !== "ban");
    if (keyOn && (this.type === "BASS" || this.type === "LEAD")) {
      const inKey = c.filter(p => p.tonal && Math.abs(keyDistance(p, root, minor)) <= 1);
      if (inKey.length) c = inKey;
    }
    return c;
  }
  previewSpin(force) {
    if (!force && P[`lane${this.n}_lock`].v && this.loop) return; // LOCK protects a loop, never an empty lane
    let c = this.candidates(); if (!c.length) { this.loop = null; this.refresh(); return; }
    if (c.length > 1 && this.loop) c = c.filter(p => p.id !== this.loop.id);
    const weighted = c.flatMap(p => previewRatings[p.id] === "fav" ? [p, p, p] : [p]);
    this.loop = pick(weighted); this.cropStart = 0; this.cropLen = this.loop.bars; this.nudge = 0;
    this.computeSemis(); this.refresh(); this.flash(); this.fakeRender();
  }
  computeSemis() {
    const l = this.loop; this.semis = 0; if (IS_PLUGIN || !l || !P.key_on.v || !l.tonal) return;
    const root = P.key_root.v, minor = P.key_scale.v === 0;
    if (this.type === "BASS" || this.type === "LEAD") { const d = keyDistance(l, root, minor); if (Math.abs(d) <= 1) this.semis = d; }
    else if (this.type === "PERC" && l.tunedPerc) {
      const d1 = keyDistance({ pc: l.pc, minor }, root, minor), d5 = keyDistance({ pc: l.pc, minor }, (root + 7) % 12, minor);
      const d = Math.abs(d1) <= Math.abs(d5) ? d1 : d5; if (Math.abs(d) <= 2) this.semis = d;
    }
  }
  fakeRender() { const r = el("div", "rendering"); this.wrap.appendChild(r); setTimeout(() => r.remove(), 280 + rng() * 300); }
  setRendering(on) {
    let r = $(".rendering", this.wrap);
    if (on && !r) this.wrap.appendChild(el("div", "rendering"));
    if (!on && r) r.remove();
  }

  /* ---- view ---- */
  flash() { this.wrap.classList.add("flash"); setTimeout(() => this.wrap.classList.remove("flash"), 180); }
  rating() { const l = this.loop; if (!l) return ""; return l.rating != null ? l.rating : (previewRatings[l.id] || ""); }
  keyText() { const l = this.loop; if (!l) return ""; return l.keyText != null ? l.keyText : l.tonal ? keyName(l.pc, l.minor) : ""; }
  retuneText() { const l = this.loop; if (!l) return ""; return l.retuneText != null ? l.retuneText
    : this.semis ? keyName((l.pc + this.semis + 12) % 12, l.minor) : ""; }
  refresh() {
    const r = this.row, l = this.loop;
    $(".ltype span", r).textContent = this.type;
    $(".lfile", r).innerHTML = "";
    if (l && this.rating() === "fav") $(".lfile", r).appendChild(el("span", "star", "\u2605"));
    $(".lfile", r).appendChild(document.createTextNode(l ? l.name : session.loops ? "\u2014" : "No pack loaded"));
    $(".lfile", r).title = l ? (l.path || l.name) + (l.alt ? "\nFill alternate: " + l.alt : "") : "";
    const b = $(".badges", r); b.innerHTML = "";
    if (l) {
      b.appendChild(el("span", "badge", `${l.bpm}`));
      b.appendChild(el("span", "badge", l.bars + (l.bars > 1 ? " bars" : " bar")));
      const k = this.keyText(), rt = this.retuneText();
      if (k) { const kb = el("span", "badge" + (l.keyHeard ? " heard" : ""), (l.keyHeard ? "~" : "") + (rt ? `${k} <span class="to">\u2192 ${rt}</span>` : k));
        if (l.keyHeard) kb.title = "Key heard in the audio (the file name has none)"; b.appendChild(kb); }
      if (l.user) b.appendChild(el("span", "badge mod", "Yours"));
      const mods = [this.rev && "Rev", this.oct && (this.oct > 0 ? "+" : "\u2212") + "8va", this.out && "Out"].filter(Boolean);
      if (mods.length) { const mb = el("span", "badge mod", mods.join(" \u00b7 "));
        mb.title = [this.rev && "Reversed", this.oct && (this.oct > 0 ? "Up" : "Down") + " an octave", this.out && "Own output: Lane " + this.n].filter(Boolean).join(", ");
        b.insertBefore(mb, b.children[2] || null); }
    }
    let empty = $(".empty", this.wrap);
    const msg = this.missing ? "This lane's loop is missing (pack moved or renamed). Add the pack again or spin."
      : !session.loops ? (session.scanning ? "Scanning your pack..." : "Add a pack to start")
      : !l ? `No loop in your packs is named for ${this.type}. Click the name to choose another type.` : "";
    if (msg) { if (!empty) { empty = el("div", "empty"); this.wrap.appendChild(empty); } empty.textContent = msg; } else if (empty) empty.remove();
    this.dragEl.toggleAttribute("disabled", !l);
    this._pk = null; this.draw();
  }
  typeMenu() {
    showMenu($(".ltype", this.row), [{ head: `Lane ${this.n} plays` },
      ...TYPES.map(t => ({ label: t, sel: t === this.type, hint: IS_PLUGIN ? null : (pool.filter(p => p.type === t).length || "none"),
        act: () => { if (t !== this.type) actions.setLaneType(this, t); } })),
      "-",
      ...(this.loop ? [
        { label: this.rating() === "fav" ? "\u2605 Favourite (on)" : "\u2606 Favourite", hint: "SPIN picks it more", act: () => actions.setFavourite(this, this.rating() !== "fav") },
        { label: "Ban this loop", hint: "SPIN skips it", act: () => actions.banLoop(this) }] : []),
      { label: "Clear all bans", hint: session.banned ? String(session.banned) : null, act: () => actions.clearBans() },
      "-", { label: `Show in ${FILE_APP}`, act: () => actions.reveal(this) },
      { label: "Open exports folder", act: () => actions.revealExports() }]);
  }
  sizeCanvas() {
    const r = this.wrap.getBoundingClientRect(), dpr = devicePixelRatio || 1;
    this.cv.width = Math.max(1, Math.round(r.width * dpr)); this.cv.height = Math.max(1, Math.round(r.height * dpr)); this._pk = null; this.draw();
  }
  ampAt(x) { // preview: envelope at 16th-step x, with gate
    const l = this.loop; if (!l || !l.events) return 0; let a = 0;
    const gate = this.gated ? [0, 1, 2, 3.5][P.transients.v] * (0.5 + P.trim.v / 100) : Infinity;
    for (const e of l.events) {
      const t = x - e.s; if (t < 0 || t > e.d * 3) continue;
      const len = Math.min(e.d, gate);
      let env = e.sus ? (t < len ? 1 - .25 * t / len : Math.max(0, 1 - (t - len) * 2)) : Math.exp(-t / (len * .45));
      if (t > len && gate !== Infinity) env *= Math.max(0, 1 - (t - len) * 4);
      if (e.voc) env *= .55 + .45 * Math.abs(Math.sin(t * 1.7) * Math.sin(t * .37 + 1));
      a = Math.max(a, e.a * env);
    }
    return a;
  }
  swingAmt() { return Math.max(0, Math.min(1, P[`lane${this.n}_swing`].v / 100)) / 3; }
  /** Host-time 16th -> [source 16th, gain]: the same mapping as LanePlayer::applySwing. */
  static swingMap(x, d) {
    if (d <= 0) return [x, 1];
    const e = Math.floor(x / 2) * 2, t = x - e;
    if (t < 1) return [x, 1];
    if (t < 1 + d) return [e + 1, 0];
    return [e + 1 + (t - 1 - d), 1];
  }
  /** Source 16th -> host-time 16th (for the playhead). */
  static swingInv(s, d) {
    if (d <= 0) return s;
    const e = Math.floor(s / 2) * 2, t = s - e;
    return t < 1 ? s : Math.min(e + 1.999, e + 1 + d + (t - 1));
  }
  /** TRANSIENTS gate at a source position (fraction of the loop), from the rendered loop's onsets. */
  gateAt(f) {
    const l = this.loop; if (!this.gated || !l.onsets || !l.onsets.length || !l.seconds) return 1;
    const hold = [0, .06, .12, .22][P.transients.v] * (0.5 + P.trim.v / 100) / l.seconds, rel = .005 / l.seconds;
    let last = -1; for (const o of l.onsets) { if (o <= f) last = o; else break; }
    const since = last < 0 ? f + 1 - l.onsets[l.onsets.length - 1] : f - last;
    return since < hold ? 1 : since < hold + rel ? 1 - (since - hold) / rel : 0;
  }
  peaks(cols) {
    const l = this.loop, steps = l.bars * 16, nudge = this.nudge, d = this.swingAmt();
    const key = [l.id || l.name, l.rev || "", cols, nudge, d.toFixed(3), this.gated ? P.transients.v + ":" + P.trim.v : 0, l.peaks ? l.peaks.length : 0].join("|");
    if (this._pk === key) return this._peaks;
    this._pk = key; const out = new Float32Array(cols);
    const wrap = x => ((x % steps) + steps) % steps;
    // Columns are host time across the loop: swing moves the off-beat 16ths, nudge shifts the audio.
    const srcAt = x => { const [src, g] = Lane.swingMap(x, d); return [wrap(src - nudge), g]; };
    if (l.peaks && l.peaks.length) {  // plugin: peaks of the rendered loop (tempo, key, reverse, octave)
      const n = l.peaks.length;
      for (let i = 0; i < cols; i++) {
        let a = 0;
        for (let k = 0; k < 3; k++) { const [src, g] = srcAt((i + k / 3) / cols * steps); if (!g) continue;
          const f = src / steps; a = Math.max(a, l.peaks[Math.min(n - 1, Math.floor(f * n))] * this.gateAt(f)); }
        out[i] = a;
      }
    } else if (l.events) {
      for (let i = 0; i < cols; i++) {
        let a = 0;
        for (let k = 0; k < 3; k++) { const [src, g] = srcAt((i + k / 3) / cols * steps); if (g) a = Math.max(a, this.ampAt(src)); }
        out[i] = a;
      }
    }
    return (this._peaks = out);
  }
  /** Plugin playhead (source fraction) -> display fraction. */
  displayPlay(p) {
    const steps = this.loop.bars * 16, s = (p * steps + this.nudge + steps * 4) % steps;
    return Lane.swingInv(s, this.swingAmt()) / steps;
  }
  draw(play) {
    const c = this.ctx, W = this.cv.width, H = this.cv.height, l = this.loop;
    c.clearRect(0, 0, W, H); if (!l) return;
    const bars = l.bars, dpr = W / Math.max(1, this.wrap.clientWidth);
    const cs = this.cropStart, ce = this.cropStart + this.cropLen;
    for (let b = 0; b <= bars * 4; b++) {
      const x = Math.round(b / (bars * 4) * W) + .5;
      c.fillStyle = b % 4 === 0 ? "#2E2E3D" : "#15151E"; c.fillRect(x - .5, 0, dpr, H);
    }
    const mid = H / 2, cols = Math.min(W, 900), pk = this.peaks(cols);
    for (let i = 0; i < cols; i++) {
      const x0 = i / cols, a = pk[i], inCrop = x0 * bars >= cs && x0 * bars < ce;
      const h = Math.max(dpr * .5, a * (H / 2 - 3 * dpr));
      c.globalAlpha = inCrop ? 1 : .25;
      c.fillStyle = "rgba(170,90,247,0.55)"; c.fillRect(i / cols * W, mid - h, W / cols + .6, h * 2);
      c.fillStyle = "#AA5AF7"; c.fillRect(i / cols * W, mid - h, W / cols + .6, dpr); c.fillRect(i / cols * W, mid + h - dpr, W / cols + .6, dpr);
    }
    c.globalAlpha = 1;
    if (this.gated && l.onsets && l.onsets.length) {   // TRANSIENTS: mark each hit the gate opens on
      const steps = bars * 16, d = this.swingAmt(); c.fillStyle = "#828997";
      for (const o of l.onsets) { const x = (Lane.swingInv(((o * steps + this.nudge) % steps + steps) % steps, d) / steps) * W;
        c.fillRect(x - dpr * .5, 0, dpr, 3 * dpr); }
    }
    if (this.cropLen < bars) { c.fillStyle = "#FAFAFA"; [cs, ce].forEach(b => c.fillRect(Math.round(b / bars * W) - dpr, 0, 2 * dpr, H)); }
    if (play != null) {
      const x = play * W; c.shadowColor = "rgba(147,51,234,0.9)"; c.shadowBlur = 10 * dpr;
      c.fillStyle = "#AA5AF7"; c.fillRect(x - dpr, 0, 2 * dpr, H); c.shadowBlur = 0;
    }
  }
  cropDrag() {
    let mode = null, startState = null;
    const barAt = e => { const r = this.wrap.getBoundingClientRect(); return Math.round((e.clientX - r.left) / r.width * (this.loop ? this.loop.bars : 1)); };
    this.wrap.addEventListener("pointerdown", e => {
      if (!this.loop || this.loop.bars < 2) return; const b = barAt(e);
      mode = Math.abs(b - this.cropStart) <= Math.abs(b - (this.cropStart + this.cropLen)) ? "s" : "e";
      startState = [this.cropStart, this.cropLen]; remember(); this.wrap.setPointerCapture(e.pointerId);
    });
    this.wrap.addEventListener("pointermove", e => {
      if (!mode) return; const bars = this.loop.bars, b = Math.max(0, Math.min(bars, barAt(e)));
      const valid = [1, 2, 4, 8].filter(x => x <= bars);
      const nearest = t => valid.reduce((p, x) => Math.abs(x - t) < Math.abs(p - t) ? x : p, valid[0]);
      if (mode === "s") { const end = this.cropStart + this.cropLen, len = nearest(end - b); this.cropStart = Math.max(0, end - len); this.cropLen = len; }
      else { const len = nearest(b - this.cropStart); this.cropLen = len; this.cropStart = Math.min(this.cropStart, bars - len); }
      this.draw(); if (openDrawer === this) fillDrawer(this);
    });
    this.wrap.addEventListener("pointerup", () => {
      if (mode && startState && (startState[0] !== this.cropStart || startState[1] !== this.cropLen)) actions.commitCrop(this);
      mode = null;
    });
  }
}

/* ---------- drawer: two rows (sound / loop) ---------- */
const DRAWER = el("div", "drawer"); DRAWER.innerHTML = `
  <div class="row">
    <div class="grp"><span class="lbl">Pan</span><span class="dk" data-k="pan" data-bi="1"></span></div>
    <div class="grp" title="Pushes off-beat 16ths later (100% = triplet shuffle)"><span class="lbl">Swing</span><span class="dk" data-k="swing"></span></div>
    <div class="grp" title="Re-orders 16ths into a repeating 2-bar pattern"><span class="lbl">Chop</span><span class="dk" data-k="chop"></span></div>
    <div class="grp" title="Send to the shared reverb"><span class="lbl">Verb</span><span class="dk" data-k="verb"></span></div>
    <div class="grp" title="Send to the shared dotted-8th ping-pong delay"><span class="lbl">Delay</span><span class="dk" data-k="delay"></span></div>
    <div class="grp"><span class="lbl">Octave</span><div class="seg" id="d_oct"><button class="btn" data-o="-1">\u22121</button><button class="btn" data-o="0">0</button><button class="btn" data-o="1">+1</button></div></div>
    <div class="grp"><button class="btn tg" id="d_rev" title="Play the loop backwards (stays in time)">Rev</button>
      <button class="btn tg" id="d_out" title="Send this lane to its own output (in Live: a new audio track, Audio From Mania, Lane N)">Own out</button></div>
  </div>
  <div class="row">
    <div class="grp"><span class="lbl">Crop start</span><div class="stepper"><button class="btn" data-a="cs-">\u2212</button><span id="d_cs"></span><button class="btn" data-a="cs+">+</button></div></div>
    <div class="grp"><span class="lbl">Length</span><div class="seg" id="d_len"></div></div>
    <div class="grp"><span class="lbl">Nudge</span><div class="stepper"><button class="btn" data-a="n-">\u2212</button><span id="d_nudge"></span><button class="btn" data-a="n+">+</button></div></div>
    <div class="spacer"></div><button class="btn" data-a="reveal">Show in ${FILE_APP}</button>
  </div>`;
const drawerKnobs = {};
function toggleDrawer(lane) {
  lanes.forEach(l => l.row.classList.remove("open"));
  if (openDrawer === lane) { openDrawer = null; DRAWER.classList.remove("show"); return; }
  openDrawer = lane; lane.row.classList.add("open");
  DRAWER.style.top = lane.n >= 8 ? (lane.row.offsetTop - 92 + 1) + "px" : (lane.row.offsetTop + lane.row.offsetHeight - 1) + "px";
  DRAWER.querySelectorAll(".dk").forEach(h => {
    const id = `lane${lane.n}_${h.dataset.k}`; h.innerHTML = "";
    if (!drawerKnobs[id]) drawerKnobs[id] = knob(el("span"), id, { size: 26, bipolar: !!h.dataset.bi });
    h.appendChild(drawerKnobs[id]);
  });
  fillDrawer(lane); DRAWER.classList.add("show");
}
function fillDrawer(l) {
  const bars = l.loop ? l.loop.bars : 1;
  $("#d_cs").textContent = "Bar " + (l.cropStart + 1);
  $("#d_nudge").textContent = (l.nudge > 0 ? "+" : "") + l.nudge + " / 16";
  const seg = $("#d_len"); seg.innerHTML = "";
  [1, 2, 4, 8].forEach(x => { const b = el("button", "btn" + (x === l.cropLen ? " on" : ""), x); b.disabled = x > bars;
    b.addEventListener("click", () => { remember(); l.cropLen = x; l.cropStart = Math.min(l.cropStart, bars - x); l.draw(); fillDrawer(l); actions.commitCrop(l); });
    seg.appendChild(b); });
  $("#d_oct").querySelectorAll(".btn").forEach(b => b.classList.toggle("on", +b.dataset.o === l.oct));
  $("#d_rev").classList.toggle("on", l.rev); $("#d_out").classList.toggle("on", l.out);
}
DRAWER.addEventListener("click", e => {
  if (!openDrawer) return; const l = openDrawer;
  const o = e.target.closest("[data-o]"); if (o) { if (+o.dataset.o !== l.oct) actions.setOctave(l, +o.dataset.o); return; }
  if (e.target.closest("#d_rev")) return actions.setReverse(l, !l.rev);
  if (e.target.closest("#d_out")) return actions.setOwnOut(l, !l.out);
  const a = e.target.closest("[data-a]"); if (!a) return; const bars = l.loop ? l.loop.bars : 1;
  const act = a.dataset.a;
  if (act === "reveal") return actions.reveal(l);
  remember();
  if (act === "cs-") l.cropStart = Math.max(0, l.cropStart - 1);
  if (act === "cs+") l.cropStart = Math.min(bars - l.cropLen, l.cropStart + 1);
  if (act === "n-") l.nudge = l.nudge <= -15 ? 15 : l.nudge - 1;
  if (act === "n+") l.nudge = l.nudge >= 15 ? -15 : l.nudge + 1;
  l._pk = null; l.draw(); fillDrawer(l);
  if (act[0] === "c") actions.commitCrop(l); else actions.commitNudge(l);
});

/* ---------- DRAG (pre-render on hover, OS drag on pointer-down) ---------- */
function setupDrag(node, getLanes, mix = false) {
  const ring = $(".ring rect", node); let ready = false, raf;
  node.addEventListener("pointerenter", () => {
    if (mix) actions.prepareMix(); else actions.prepareDrag(getLanes());
    if (ready || !ring) return; const t0 = performance.now();
    const step = t => { const p = Math.min(1, (t - t0) / 350); ring.setAttribute("stroke-dasharray", `${p * 100} 100`);
      if (p < 1) raf = requestAnimationFrame(step); else ready = true; };
    raf = requestAnimationFrame(step);
  });
  node.addEventListener("pointerleave", () => { cancelAnimationFrame(raf); if (!ready && ring) ring.setAttribute("stroke-dasharray", "0 100"); });
  node.addEventListener("pointerdown", e => { e.preventDefault(); if (mix) actions.startDragMix(); else actions.startDrag(getLanes()); });
}

/* =====================================================================
   ACTIONS (preview implementations vs native calls)
   ===================================================================== */
const laneIdx = ls => ls.map(l => l.n);
const actions = IS_PLUGIN ? {
  spinAll: () => native("spin"),
  spinGroup: g => native("spin", g),
  setFavourite: (l, on) => native("setFavourite", l.n, on),
  banLoop: l => native("banLoop", l.n),
  clearBans: () => native("clearBans"),
  respin: l => native("respin", l.n),
  setLaneType: (l, t) => native("setLaneType", l.n, t),
  commitCrop: l => native("setCrop", l.n, l.cropStart, l.cropLen),
  commitNudge: l => native("setNudge", l.n, l.nudge),
  reveal: l => native("revealInExplorer", l.n),
  addPack: () => showMenu($("#btn_add_pack"), [{ head: "Add a sample pack" },
    { label: "Folder...", hint: "any folder of loops", act: () => native("addPack", "folder") },
    { label: ".zip file...", hint: "zipped pack", act: () => native("addPack", "zip") }]),
  revealExports: () => native("revealExports"),
  newSession: () => native("newSession"),
  openSession: () => native("openSession"),
  saveSession: () => native("saveSession"),
  prepareDrag: ls => { if (ls.some(l => l.loop)) native("prepareDrag", laneIdx(ls)); },
  startDrag: ls => native("startDrag", laneIdx(ls)),
  prepareMix: () => { if (lanes.some(l => l.loop)) native("prepareMix"); },
  startDragMix: () => native("startDragMix"),
  step: (l, dir) => native("step", l.n, dir),
  setReverse: (l, on) => native("setReverse", l.n, on),
  setOctave: (l, o) => native("setOctave", l.n, o),
  setOwnOut: (l, on) => native("setOwnOut", l.n, on),
  slot: (k, what) => native("slot", k, what),
  history: dir => native("history", dir),
  setPreview: on => native("setPreview", on),
  perfFx: (name, held) => native("perfFx", name, held),
  getBanned: () => native("getBanned"),
  unban: id => native("unban", id),
  buildAround: () => native("buildAround"),
} : {
  spinAll() { if (!pool.length) return; remember(); lanes.forEach(l => l.previewSpin(false)); pushHistory(); pulseSpin(); refreshAll(); },
  respin(l) { remember(); l.previewSpin(true); refreshAll(); },
  spinGroup(g) {
    if (!pool.length) return; remember();
    lanes.forEach(l => { if ((g === "drums") === DRUM_TYPES.has(l.type)) l.previewSpin(false); });
    pushHistory(); pulseSpin(); refreshAll();
  },
  step(l, dir) {
    const c = l.candidates().sort((a, b) => a.name.localeCompare(b.name, undefined, { numeric: true }));
    if (!c.length) return; remember();
    const i = l.loop ? c.findIndex(p => p.id === l.loop.id) : -1;
    l.loop = c[((i < 0 ? (dir > 0 ? -1 : 0) : i) + dir + c.length) % c.length];
    l.cropStart = 0; l.cropLen = l.loop.bars; l.nudge = 0; l.computeSemis(); l.refresh(); l.flash(); l.fakeRender(); refreshAll();
  },
  setReverse(l, on) { remember(); l.rev = on; l.loop && (l.loop.rev = on ? "r" : ""); l._pk = null; l.refresh(); l.fakeRender(); fillDrawer(l); },
  setOctave(l, o) { remember(); l.oct = o; l.refresh(); l.fakeRender(); fillDrawer(l); },
  setOwnOut(l, on) { remember(); l.out = on; l.refresh(); fillDrawer(l);
    if (on) toast(`Lane ${l.n} goes to output <b>Lane ${l.n}</b>. In Live: new audio track, Audio From Mania, Lane ${l.n}.`); },
  slot(k, what) {
    const name = "ABCD"[k];
    if (what === "store") { previewSlots[k] = snapshot(); toast(`Groove stored in slot <b>${name}</b>`); }
    else if (what === "clear") { previewSlots[k] = null; toast(`Slot <b>${name}</b> cleared`); }
    else if (previewSlots[k]) { remember(); restore(previewSlots[k]); toast(`Slot <b>${name}</b> recalled`); }
    session.slots = previewSlots.map(Boolean); refreshAll();
  },
  history(dir) {
    const p = previewHistory.pos + dir; if (p < 0 || p >= previewHistory.list.length) return;
    remember(); previewHistory.pos = p; session.historyPos = p; restore(previewHistory.list[p]); refreshAll();
  },
  setPreview(on) { session.preview = on; refreshAll(); },
  perfFx(name, held) { session.fx = held ? name : (session.fx === name ? "" : session.fx); refreshFx(); },
  getBanned() { return Promise.resolve(pool.filter(p => previewRatings[p.id] === "ban").map(p => ({ id: p.id, name: p.name, pack: PACKS[p.pack] }))); },
  unban(id) { delete previewRatings[id]; toast("Back in the pool"); return actions.getBanned(); },
  buildAround() { toast("Would open a file chooser: pick your own loop and Mania builds a groove around it"); },
  prepareMix() {},
  startDragMix() {
    if (!lanes.some(l => l.loop)) return toast("Nothing audible to mix yet. Spin first.");
    toast(`<b>MIX_${session.bpm}_${NOTES[P.key_root.v]}${P.key_scale.v ? "" : "m"}_7c1e.wav</b> (the whole groove) saved to ${EXPORTS}. Drop it on a DAW track.`);
  },
  setFavourite(l, on) { if (on) previewRatings[l.loop.id] = "fav"; else delete previewRatings[l.loop.id]; l.refresh(); },
  banLoop(l) { const name = l.loop.name; previewRatings[l.loop.id] = "ban"; remember(); l.previewSpin(true); refreshAll();
    toast(`Banned <b>${name}</b>. SPIN won't pick it again.`); },
  clearBans() { const n = Object.values(previewRatings).filter(r => r === "ban").length;
    Object.keys(previewRatings).forEach(k => { if (previewRatings[k] === "ban") delete previewRatings[k]; });
    toast(n ? `Cleared <b>${n}</b> banned loop${n === 1 ? "" : "s"}` : "No banned loops"); },
  setLaneType(l, t) { remember(); l.type = t; l.previewSpin(true); refreshAll(); },
  commitCrop() {}, commitNudge() {},
  reveal(l) { toast(l.loop ? `Would open <b>${l.loop.path}</b> in ${FILE_APP}` : "No loop on this lane"); },
  revealExports() { toast(`Would open <b>${EXPORTS}</b>`); },
  addPack() {
    const had = pool.length; remember(); if (!had) buildPool();
    $("#status_text").textContent = "Scanning Late Night Tech.zip \u2026 214 / 600";
    setTimeout(() => { if (!had) actions.spinAll(); lanes.forEach(l => l.refresh()); refreshAll();
      toast(had ? "Pack blended into the pool. What you hear didn't change." : `<b>${pool.length} loops</b> sorted into 9 lanes`); }, 500);
  },
  newSession() { remember(); pool = []; session.packs = session.loops = 0; lanes.forEach(l => { l.loop = null; l.refresh(); }); refreshAll(); toast("New session. Pool cleared."); },
  openSession() { toast("Would open a <b>.mania</b> session file"); },
  saveSession() { toast("Would save <b>Session 01.mania</b>"); },
  prepareDrag() {},
  startDrag(ls) {
    ls = ls.filter(l => l.loop && !P[`lane${l.n}_mute`].v);
    if (!ls.length) return toast("Nothing to drag. Spin first.");
    const files = ls.map(l => `${l.type}_${session.bpm}_${l.retuneText() || l.keyText() || "x"}_${(l.loop.id * 2654435761 >>> 0).toString(16).slice(0, 4)}.wav`);
    toast(ls.length === 1 ? `<b>${files[0]}</b> saved to ${EXPORTS}. Drop it on a DAW track.`
      : `<b>${files.length} loops</b> saved to ${EXPORTS}. Drop them on your DAW tracks.`);
  },
};
const previewSlots = [null, null, null, null], previewHistory = { list: [], pos: -1 };
function pushHistory() {
  const h = previewHistory; h.list = h.list.slice(0, h.pos + 1); h.list.push(snapshot());
  if (h.list.length > 32) h.list.shift(); h.pos = h.list.length - 1;
  session.historyPos = h.pos; session.historyLen = h.list.length;
}
function pulseSpin() { const b = $("#btn_spin"); b.classList.add("pulse"); setTimeout(() => b.classList.remove("pulse"), 180); }

function onParamChanged(id) {
  if (id === "key_on" || id === "key_root" || id === "key_scale") {
    if (!IS_PLUGIN) lanes.forEach(l => { l.computeSemis(); l.refresh(); if (l.semis) l.fakeRender(); });
    refreshAll();
  }
  if (id === "transients" || id === "trim") lanes.forEach(l => l.draw());
  if (/_mute|_solo|master_play/.test(id)) refreshDim();
  if (id === "key_root") $("#key_root").textContent = NOTES[P.key_root.v];
}
function refreshDim() {
  if (IS_PLUGIN && session.meters && session.meters.lanes) return;   // the plugin's start / stop state drives it (frame)
  const anySolo = lanes.some(l => P[`lane${l.n}_solo`].v);
  lanes.forEach(l => l.row.classList.toggle("dim", !P.master_play.v || !!P[`lane${l.n}_mute`].v || (anySolo && !P[`lane${l.n}_solo`].v)));
}
function refreshAll() {
  $("#key_root").textContent = NOTES[P.key_root.v];
  $("#host_bpm").textContent = session.bpm.toFixed(2);
  const filled = lanes.filter(l => l.loop).length;
  $("#packinfo").innerHTML = session.loops ? `<b>${session.packs} pack${session.packs === 1 ? "" : "s"}</b> \u00b7 ${session.loops} loops<br>${filled} of 9 lanes filled`
    : `<b>No packs</b><br>Add a folder or .zip`;
  $("#status_text").innerHTML = session.status || (session.loops
    ? `Ready \u00b7 ${session.loops} loops in pool \u00b7 ${session.packs} packs${IS_PLUGIN ? "" : " \u00b7 seed " + seedLabel()}`
    : "Empty session. Add a pack to start.");
  $("#btn_spin").disabled = !session.loops;
  $("#btn_spin_drums").disabled = !session.loops; $("#btn_spin_music").disabled = !session.loops;
  // groove slots, SPIN history, PREVIEW clock
  $("#slots").querySelectorAll(".btn").forEach(b => { const k = +b.dataset.k, f = !!session.slots[k];
    b.classList.toggle("filled", f); b.title = `Slot ${"ABCD"[k]}: ` + (f ? "click to recall, right-click to store over or clear" : "click to store the groove"); });
  $("#hist_text").textContent = session.historyLen ? `${session.historyPos + 1}/${session.historyLen}` : "0/0";
  $("#hist_back").disabled = session.historyPos <= 0;
  $("#hist_fwd").disabled = session.historyPos >= session.historyLen - 1;
  $("#btn_preview").classList.toggle("on", !!session.preview);
  $("#btn_preview").classList.toggle("live", !!session.previewing);
  $("#clock_text").textContent = session.previewing ? "PREVIEW" : "HOST";
  refreshDim(); refreshUndo(); refreshFx();
}
function refreshFx() { $("#fxpads").querySelectorAll(".pad").forEach(b => b.classList.toggle("on", b.dataset.fx === session.fx)); }

/* =====================================================================
   BACKEND EVENTS (plugin mode)
   ===================================================================== */
function applyLaneState(arr) {
  (arr || []).forEach((s, i) => {
    const l = lanes[i]; if (!l) return;
    const changed = !l.loop !== !s.loop || (s.loop && l.loop && (s.loop.name !== l.loop.name || s.loop.retuneText !== l.loop.retuneText));
    l.type = s.type || l.type; l.loop = s.loop || null; l.missing = !!s.missing;
    l.cropStart = s.cropStart | 0; l.cropLen = s.cropLen || (s.loop ? s.loop.bars : 0); l.nudge = s.nudge | 0;
    l.rev = !!s.rev; l.oct = s.oct | 0; l.out = !!s.out; l.hostGated = s.gated != null ? !!s.gated : null;
    l.refresh(); if (changed && l.loop) l.flash();
    l.setRendering(!!s.rendering);
  });
  if (openDrawer) fillDrawer(openDrawer);
  refreshAll();
}
onBackend("hostInfo", d => {
  session.bpm = +d.bpm || session.bpm; session.playing = !!d.playing;
  const u = !!d.canUndo, r = !!d.canRedo;
  if (u !== session.canUndo || r !== session.canRedo) { session.canUndo = u; session.canRedo = r; refreshUndo(); }
  const pv = !!d.preview, pg = !!d.previewing, fx = d.fx || "";
  if (pv !== session.preview || pg !== session.previewing) { session.preview = pv; session.previewing = pg; refreshAll(); }
  if (fx !== session.fx) { session.fx = fx; refreshFx(); }
  $("#host_bpm").textContent = session.bpm.toFixed(2);
});
onBackend("session", d => {
  session.packs = d.packs | 0; session.loops = d.loops | 0; session.status = d.status || ""; session.scanning = !!d.scanning;
  session.banned = d.banned | 0;
  session.slots = Array.isArray(d.slots) ? d.slots.map(Boolean) : session.slots;
  session.historyPos = d.historyPos | 0; session.historyLen = d.historyLen | 0;
  lanes.forEach(l => l.refresh()); refreshAll();
});
onBackend("lanes", applyLaneState);
onBackend("meters", d => { session.meters = d; });
onBackend("toast", d => toast(d.html || ""));

/* =====================================================================
   BUILD UI
   ===================================================================== */
for (let n = 1; n <= 9; n++) lanes.push(new Lane(n));
$("#lanes").appendChild(DRAWER);
knob($("#trim"), "trim", { size: 34, label: "Trim" });
knob($("#master_vol"), "master_vol", { size: 40, label: "Master" });
knob($("#energy"), "energy", { size: 34, label: "Energy" });
toggle($("#key_on"), "key_on"); toggle($("#limiter_on"), "limiter_on");
segmented($("#key_scale"), "key_scale"); segmented($("#transients"), "transients");
segmented($("#fill_every"), "fill_every");
choiceMenu($("#fill_style"), "fill_style", [
  { label: "Swap", hint: "drum lanes play their alternate loop" },
  { label: "Drop", hint: "the kick drops out" },
  { label: "Roll", hint: "beats 3-4 stutter" }], o => o.label);
// start / stop quantise + master start / stop
const LAUNCH_Q = [{ label: "Off", hint: "straight away" }, { label: "1 Beat" }, { label: "1 Bar" }, { label: "2 Bars" }, { label: "4 Bars" }];
choiceMenu($("#launch_q"), "launch_q", LAUNCH_Q, o => `<b>Q</b> ${o.label}`, "Start / stop on the next");
const MP_ICON = { stop: '<svg width="8" height="8" viewBox="0 0 8 8" fill="currentColor"><rect width="8" height="8"/></svg>',
  start: '<svg width="8" height="8" viewBox="0 0 8 8" fill="currentColor"><path d="M0 0l8 4-8 4z"/></svg>' };
function drawMasterPlay() {
  const b = $("#master_play"), running = !!P.master_play.v;
  b.innerHTML = running ? `${MP_ICON.stop}Stop` : `${MP_ICON.start}Start`;
  b.classList.toggle("stopped", !running);
}
on("master_play", drawMasterPlay); drawMasterPlay();
$("#master_play").addEventListener("click", () => { remember(); setParam("master_play", P.master_play.v ? 0 : 1); });
$("#btn_spin_drums").addEventListener("click", () => { pulseSpin(); actions.spinGroup("drums"); });
$("#btn_spin_music").addEventListener("click", () => { pulseSpin(); actions.spinGroup("music"); });
$("#key_root").addEventListener("click", e => { e.stopPropagation();
  showMenu($("#key_root"), NOTES.map((nm, i) => ({ label: nm, sel: i === P.key_root.v, act: () => { remember(); setParam("key_root", i); } }))); });
$("#btn_spin").addEventListener("click", () => { pulseSpin(); actions.spinAll(); });
$("#btn_undo").addEventListener("click", undo); $("#btn_redo").addEventListener("click", redo);
$("#btn_add_pack").addEventListener("click", e => { e.stopPropagation(); actions.addPack(); });
$("#btn_file").addEventListener("click", e => { e.stopPropagation(); showMenu($("#btn_file"), [
  { label: "New", hint: "clears packs and lanes", act: () => actions.newSession() },
  { label: "Open session...", hint: ".mania", act: () => actions.openSession() },
  { label: "Save session...", hint: ".mania", act: () => actions.saveSession() },
  "-",
  { label: "Build around my loop...", hint: "your own file", act: () => actions.buildAround() },
  { label: "Banned loops...", hint: session.banned ? String(session.banned) : null, act: () => bannedMenu() },
  { label: "Open exports folder", act: () => actions.revealExports() }]); });
function bannedMenu() {
  Promise.resolve(actions.getBanned()).then(list => {
    list = Array.isArray(list) ? list : [];
    const items = [{ head: list.length ? `Banned loops (${list.length}) \u00b7 click to unban` : "Banned loops" }];
    if (!list.length) items.push({ label: "None. Ban a loop from a lane's name menu.", act: () => {} });
    list.slice(0, 24).forEach(b => items.push({ label: b.name, hint: b.pack || "",
      act: () => Promise.resolve(actions.unban(b.id)).then(() => setTimeout(bannedMenu, 0)) }));
    if (list.length > 24) items.push({ label: `... and ${list.length - 24} more`, act: () => {} });
    if (list.length > 1) items.push("-", { label: "Unban all", act: () => actions.clearBans() });
    showMenu($("#btn_file"), items);
  });
}
$("#slots").querySelectorAll(".btn").forEach(b => {
  const k = +b.dataset.k;
  b.addEventListener("click", () => actions.slot(k, session.slots[k] ? "recall" : "store"));
  b.addEventListener("contextmenu", e => { e.preventDefault(); e.stopPropagation();
    showMenu(b, [{ head: `Slot ${"ABCD"[k]}` },
      { label: session.slots[k] ? "Store over" : "Store the groove", act: () => actions.slot(k, "store") },
      ...(session.slots[k] ? [{ label: "Recall", act: () => actions.slot(k, "recall") }, { label: "Clear", act: () => actions.slot(k, "clear") }] : [])]); });
});
$("#hist_back").addEventListener("click", () => actions.history(-1));
$("#hist_fwd").addEventListener("click", () => actions.history(1));
$("#btn_preview").addEventListener("click", () => actions.setPreview(!session.preview));
$("#btn_undo").title = `Undo (${MOD_KEY}+Z)`; $("#btn_redo").title = `Redo (${MOD_KEY}+Shift+Z)`;
setupDrag($("#btn_drag_all"), () => lanes);
setupDrag($("#btn_drag_mix"), () => lanes, true);
// performance FX: held while the pad (or key) is down
const FX_KEYS = { KeyQ: "stutter", KeyW: "reverse", KeyE: "filter", KeyR: "tapestop" };
const fxHeld = new Set();
function fxPress(name, held) {
  if (held === fxHeld.has(name)) return;
  held ? fxHeld.add(name) : fxHeld.delete(name);
  actions.perfFx(name, held);
}
$("#fxpads").querySelectorAll(".pad").forEach(b => {
  const name = b.dataset.fx;
  b.addEventListener("pointerdown", e => { e.preventDefault(); b.setPointerCapture(e.pointerId); fxPress(name, true); });
  ["pointerup", "pointercancel", "lostpointercapture"].forEach(t => b.addEventListener(t, () => fxPress(name, false)));
});
addEventListener("blur", () => [...fxHeld].forEach(n => fxPress(n, false)));
document.addEventListener("keyup", e => { if (FX_KEYS[e.code]) fxPress(FX_KEYS[e.code], false); });
document.addEventListener("click", hideMenu);
document.addEventListener("keydown", e => {
  if (e.key === "Escape") { hideMenu(); if (openDrawer) toggleDrawer(openDrawer); }
  if (FX_KEYS[e.code] && !e.ctrlKey && !e.metaKey && !e.altKey) { e.preventDefault(); if (!e.repeat) fxPress(FX_KEYS[e.code], true); return; }
  if (e.code === "Space") { e.preventDefault(); if (session.loops) { pulseSpin(); actions.spinAll(); } }
  if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === "z") { e.preventDefault(); e.shiftKey ? redo() : undo(); return; }
  if (e.shiftKey && /^Digit[1-9]$/.test(e.code)) { const n = +e.code.slice(5); remember(); setParam(`lane${n}_lock`, P[`lane${n}_lock`].v ? 0 : 1); return; }
  const d = parseInt(e.key, 10); if (d >= 1 && d <= 9 && !e.ctrlKey && !e.metaKey) actions.respin(lanes[d - 1]);
});

/* =====================================================================
   ANIMATION: playheads + meters (preview simulates; plugin draws backend "meters")
   ===================================================================== */
const t0 = performance.now(); let mL = 0, mR = 0, mpk = 0, mpkT = 0;
const lin = db => db <= -59.9 ? 0 : Math.pow(10, db / 20);
function frame(now) {
  if (IS_PLUGIN) {
    const m = session.meters;
    lanes.forEach((l, i) => { const s = m && m.lanes ? m.lanes[i] : null;
      l.draw(l.loop && s && s.play != null ? l.displayPlay(s.play) : null); l.level = s ? s.level : 0; setMeter($(".meter", l.row), l.level, l);
      if (s && s.on != null) { l.row.classList.toggle("dim", !s.on); l.muteBtn.classList.toggle("wait", !!s.wait); } });
    if (m && m.masterWait != null) $("#master_play").classList.toggle("wait", !!m.masterWait);
    const ms = m && m.master ? m.master : [0, 0]; mL = ms[0]; mR = ms[1];
  } else {
    const beats = (now - t0) / 1000 * session.bpm / 60;
    const anySolo = lanes.some(l => P[`lane${l.n}_solo`].v);
    let sum = 0;
    lanes.forEach(l => {
      if (!l.loop) { l.draw(); setMeter($(".meter", l.row), 0, l); return; }
      const len = l.cropLen * 4, pos = (beats % len + len) % len;
      l.draw((l.cropStart * 4 + pos) / (l.loop.bars * 4));
      const audible = !!P.master_play.v && !P[`lane${l.n}_mute`].v && (!anySolo || P[`lane${l.n}_solo`].v);
      const step = ((l.cropStart * 4 + pos) * 4 - l.nudge + l.loop.bars * 64) % (l.loop.bars * 16);
      const a = audible ? l.ampAt(step) * lin(P[`lane${l.n}_vol`].v) : 0;
      l.level = Math.max(a, l.level * .86); sum += a * a; setMeter($(".meter", l.row), l.level, l);
    });
    let m = Math.sqrt(sum) * .8 * lin(P.master_vol.v); if (P.limiter_on.v) m = Math.min(m, .966);
    mL = Math.max(m * (.96 + .04 * Math.random()), mL * .86); mR = Math.max(m * (.96 + .04 * Math.random()), mR * .86);
  }
  if (Math.max(mL, mR) > mpk || now - mpkT > 1000) { mpk = Math.max(mL, mR); mpkT = now; }
  const mm = $("#master_meter").children;
  [mL, mR].forEach((v, i) => { $("i", mm[i]).style.height = Math.min(100, v * 100) + "%"; $("em", mm[i]).style.bottom = Math.min(99, mpk * 100) + "%"; });
  requestAnimationFrame(frame);
}
function setMeter(m, v, l) {
  $("i", m).style.height = Math.min(100, v * 100) + "%";
  const now = performance.now(); if (v > l.peak || now - l.peakT > 1000) { l.peak = v; l.peakT = now; }
  $("em", m).style.bottom = Math.min(97, l.peak * 100) + "%";
}

/* =====================================================================
   BOOT
   ===================================================================== */
$("#mode_text").textContent = IS_PLUGIN ? "plugin" : "preview";
if (IS_PLUGIN) {
  bindHostParameters();
  native("requestState");   // lanes / session events sent before this page loaded were lost
  native("getBuildInfo").then(info => { if (info) $("#build_text").textContent = `Mania v${info.version} \u00b7 ${info.build}`; });
} else {
  buildPool(); lanes.forEach(l => l.previewSpin(true));
  setParam("lane2_lock", 1, true); setParam("lane9_vol", -6, true); setParam("lane7_filter", 0.35, true);
  session.bpm = 126; undoStack.length = 0; pushHistory();
}
refreshAll();
addEventListener("resize", fit);
document.fonts.ready.then(fit); fit();
requestAnimationFrame(frame);
