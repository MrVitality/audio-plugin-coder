/* =====================================================================
   Mania UI (production). Built from Design/v1-test.html (approved v1).

   PLUGIN mode  (window.__JUCE__ injected by JUCE):
     - 61 parameters bind to WebSliderRelay / WebToggleButtonRelay / WebComboBoxRelay
       (element ids == parameter ids, see .ideas/parameter-spec.md)
     - actions call native functions; engine state arrives as backend events:
         "hostInfo" {bpm, ppq, playing, canUndo, canRedo}           (30 Hz)
         "session"  {packs, loops, status}                          (on change)
         "lanes"    [{type, loop:{name, path, bpm, bars, keyText, retuneText, peaks[]}|null,
                      cropStart, cropLen, nudge}] x9               (on change)
         "meters"   {lanes:[{level, play}] x9, master:[l, r]}       (30 Hz)
         "toast"    {html}
   PREVIEW mode (plain browser over http): simulated engine, same UI.
   ===================================================================== */
import * as Juce from "./juce/index.js";

const IS_PLUGIN = window.__MANIA_HOST__ === true;
const $ = (s, r = document) => r.querySelector(s);
const el = (tag, cls, html) => { const e = document.createElement(tag); if (cls) e.className = cls; if (html != null) e.innerHTML = html; return e; };

/* ---------- fit-to-window scaling (window aspect is locked by the editor) ---------- */
const UI = $("#plugin-ui"); let SCALE = 1;
function fit() {
  SCALE = Math.min(innerWidth / 1100, innerHeight / 720);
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
  meters: null };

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
for (let n = 1; n <= 9; n++) {
  defSlider(`lane${n}_vol`, -60, 6, 0, fmtDb); defSlider(`lane${n}_pan`, -1, 1, 0, fmtPan); defSlider(`lane${n}_filter`, -1, 1, 0, fmtFilter);
  defToggle(`lane${n}_mute`, 0); defToggle(`lane${n}_solo`, 0); defToggle(`lane${n}_lock`, 0);
  defSlider(`lane${n}_swing`, 0, 100, 0, v => Math.round(v) + "%");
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
  lanes: lanes.map(l => ({ type: l.type, loop: l.loop ? l.loop.id : 0, semis: l.semis, cropStart: l.cropStart, cropLen: l.cropLen, nudge: l.nudge })) });
function remember() { if (IS_PLUGIN) return; undoStack.push(snapshot()); if (undoStack.length > 200) undoStack.shift(); redoStack.length = 0; refreshUndo(); }
function restore(s) {
  const o = JSON.parse(s);
  Object.entries(o.p).forEach(([k, v]) => setParam(k, v, true));
  o.lanes.forEach((ls, i) => { const l = lanes[i]; l.type = ls.type; l.loop = pool.find(p => p.id === ls.loop) || null;
    l.semis = ls.semis; l.cropStart = ls.cropStart; l.cropLen = ls.cropLen; l.nudge = ls.nudge; l.refresh(); });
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
const GRIP = `<svg class="grip" viewBox="0 0 16 10" fill="currentColor"><circle cx="3" cy="2.5" r="1.3"/><circle cx="8" cy="2.5" r="1.3"/><circle cx="13" cy="2.5" r="1.3"/><circle cx="3" cy="7.5" r="1.3"/><circle cx="8" cy="7.5" r="1.3"/><circle cx="13" cy="7.5" r="1.3"/></svg>`;
const lanes = [];
let openDrawer = null;

class Lane {
  constructor(n) {
    this.n = n; this.type = LANE_DEFAULT[n - 1]; this.loop = null; this.semis = 0;
    this.cropStart = 0; this.cropLen = 0; this.nudge = 0; this.level = 0; this.peak = 0; this.peakT = 0; this.play = null;
    const row = this.row = el("div", "lane"); row.id = `lane${n}`;
    row.innerHTML = `<div class="idx">${n}</div>
      <div class="lname"><div class="ltype"><span></span><span class="caret"></span></div><div class="lfile"></div><div class="badges"></div></div>
      <div class="wavewrap"><canvas></canvas></div>
      <div class="ctrls">
        <button class="btn lock" id="lane${n}_lock">Lock</button>
        <button class="btn icon dice" id="lane${n}_respin" title="Re-spin this lane (${n})">${DICE}</button>
        <button class="btn ms" id="lane${n}_mute">M</button>
        <button class="btn ms solo" id="lane${n}_solo">S</button>
        <span class="kvol"></span><span class="kflt"></span>
        <div class="meter"><i></i><em></em></div>
        <button class="chev" title="Pan \u00b7 crop \u00b7 nudge">${CHEV}</button>
        <div class="drag" id="lane${n}_drag" title="Drag this loop into your DAW">${GRIP}DRAG<svg class="ring" viewBox="0 0 54 40" preserveAspectRatio="none"><rect x="0.5" y="0.5" width="53" height="39" fill="none" stroke="#AA5AF7" stroke-width="1" pathLength="100" stroke-dasharray="0 100"/></svg></div>
      </div>`;
    $("#lanes").appendChild(row);
    this.cv = $("canvas", row); this.ctx = this.cv.getContext("2d"); this.wrap = $(".wavewrap", row);
    knob($(".kvol", row), `lane${n}_vol`, { label: "Vol" });
    knob($(".kflt", row), `lane${n}_filter`, { label: "Flt", bipolar: true });
    toggle($(`#lane${n}_lock`, row), `lane${n}_lock`);
    toggle($(`#lane${n}_mute`, row), `lane${n}_mute`);
    toggle($(`#lane${n}_solo`, row), `lane${n}_solo`);
    on(`lane${n}_lock`, v => row.classList.toggle("locked", !!v));
    $(`#lane${n}_respin`, row).addEventListener("click", () => actions.respin(this));
    $(".ltype", row).addEventListener("click", e => { e.stopPropagation(); this.typeMenu(); });
    $(".chev", row).addEventListener("click", e => { e.stopPropagation(); toggleDrawer(this); });
    this.dragEl = $(`#lane${n}_drag`, row); setupDrag(this.dragEl, () => [this]);
    this.cropDrag();
    this.refresh();
  }
  get gated() { return P.transients.v > 0 && !NEVER_GATE.has(this.type); }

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
      if (k) b.appendChild(el("span", "badge", rt ? `${k} <span class="to">\u2192 ${rt}</span>` : k));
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
      "-", { label: "Show in Explorer", act: () => actions.reveal(this) },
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
  peaks(cols) {
    const l = this.loop, steps = l.bars * 16, nudge = this.nudge;
    const key = [l.id || l.name, l.rev || "", cols, nudge, this.gated ? P.transients.v + ":" + P.trim.v : 0, l.peaks ? l.peaks.length : 0].join("|");
    if (this._pk === key) return this._peaks;
    this._pk = key; const out = new Float32Array(cols);
    if (l.peaks && l.peaks.length) { // plugin: peaks from the rendered buffer (already gated/nudged in C++)
      for (let i = 0; i < cols; i++) out[i] = l.peaks[Math.min(l.peaks.length - 1, Math.floor(i / cols * l.peaks.length))];
    } else if (l.events) {
      for (let i = 0; i < cols; i++) { const stepX = (i / cols * steps - nudge + steps * 4) % steps;
        let a = 0; for (let k = 0; k < 3; k++) a = Math.max(a, this.ampAt(stepX + k * steps / cols / 3)); out[i] = a; }
    }
    return (this._peaks = out);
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

/* ---------- drawer (pan \u00b7 crop \u00b7 nudge) ---------- */
const DRAWER = el("div", "drawer"); DRAWER.innerHTML = `
  <div class="grp"><span class="lbl">Pan</span><span class="kpan"></span></div>
  <div class="grp"><span class="lbl">Swing</span><span class="kswing"></span></div>
  <div class="grp"><span class="lbl">Crop start</span><div class="stepper"><button class="btn" data-a="cs-">\u2212</button><span id="d_cs"></span><button class="btn" data-a="cs+">+</button></div></div>
  <div class="grp"><span class="lbl">Length</span><div class="seg" id="d_len"></div></div>
  <div class="grp"><span class="lbl">Nudge</span><div class="stepper"><button class="btn" data-a="n-">\u2212</button><span id="d_nudge"></span><button class="btn" data-a="n+">+</button></div></div>
  <div class="spacer"></div><button class="btn" data-a="reveal">Show in Explorer</button>`;
const panKnobs = {};
function toggleDrawer(lane) {
  lanes.forEach(l => l.row.classList.remove("open"));
  if (openDrawer === lane) { openDrawer = null; DRAWER.classList.remove("show"); return; }
  openDrawer = lane; lane.row.classList.add("open");
  DRAWER.style.top = lane.n === 9 ? (lane.row.offsetTop - 46 + 1) + "px" : (lane.row.offsetTop + lane.row.offsetHeight - 1) + "px";
  const kp = $(".kpan", DRAWER); kp.innerHTML = "";
  const id = `lane${lane.n}_pan`;
  if (!panKnobs[id]) panKnobs[id] = knob(el("span"), id, { size: 26, bipolar: true });
  kp.appendChild(panKnobs[id]);
  const ks = $(".kswing", DRAWER); ks.innerHTML = "";
  const sid = `lane${lane.n}_swing`;
  if (!panKnobs[sid]) panKnobs[sid] = knob(el("span"), sid, { size: 26 });
  ks.appendChild(panKnobs[sid]);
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
}
DRAWER.addEventListener("click", e => {
  const a = e.target.closest("[data-a]"); if (!a || !openDrawer) return; const l = openDrawer, bars = l.loop ? l.loop.bars : 1;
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
function setupDrag(node, getLanes) {
  const ring = $(".ring rect", node); let ready = false, raf;
  node.addEventListener("pointerenter", () => {
    actions.prepareDrag(getLanes());
    if (ready || !ring) return; const t0 = performance.now();
    const step = t => { const p = Math.min(1, (t - t0) / 350); ring.setAttribute("stroke-dasharray", `${p * 100} 100`);
      if (p < 1) raf = requestAnimationFrame(step); else ready = true; };
    raf = requestAnimationFrame(step);
  });
  node.addEventListener("pointerleave", () => { cancelAnimationFrame(raf); if (!ready && ring) ring.setAttribute("stroke-dasharray", "0 100"); });
  node.addEventListener("pointerdown", e => { e.preventDefault(); actions.startDrag(getLanes()); });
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
} : {
  spinAll() { if (!pool.length) return; remember(); lanes.forEach(l => l.previewSpin(false)); pulseSpin(); refreshAll(); },
  respin(l) { remember(); l.previewSpin(true); refreshAll(); },
  spinGroup(g) {
    if (!pool.length) return; remember();
    lanes.forEach(l => { if ((g === "drums") === DRUM_TYPES.has(l.type)) l.previewSpin(false); });
    pulseSpin(); refreshAll();
  },
  setFavourite(l, on) { if (on) previewRatings[l.loop.id] = "fav"; else delete previewRatings[l.loop.id]; l.refresh(); },
  banLoop(l) { const name = l.loop.name; previewRatings[l.loop.id] = "ban"; remember(); l.previewSpin(true); refreshAll();
    toast(`Banned <b>${name}</b>. SPIN won't pick it again.`); },
  clearBans() { const n = Object.values(previewRatings).filter(r => r === "ban").length;
    Object.keys(previewRatings).forEach(k => { if (previewRatings[k] === "ban") delete previewRatings[k]; });
    toast(n ? `Cleared <b>${n}</b> banned loop${n === 1 ? "" : "s"}` : "No banned loops"); },
  setLaneType(l, t) { remember(); l.type = t; l.previewSpin(true); refreshAll(); },
  commitCrop() {}, commitNudge() {},
  reveal(l) { toast(l.loop ? `Would open <b>${l.loop.path}</b> in Explorer` : "No loop on this lane"); },
  revealExports() { toast("Would open <b>Music\\Mania\\Exports</b>"); },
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
    toast(ls.length === 1 ? `<b>${files[0]}</b> saved to Music\\Mania\\Exports\\Session 01. Drop it on a DAW track.`
      : `<b>${files.length} loops</b> saved to Music\\Mania\\Exports\\Session 01. Drop them on your DAW tracks.`);
  },
};
function pulseSpin() { const b = $("#btn_spin"); b.classList.add("pulse"); setTimeout(() => b.classList.remove("pulse"), 180); }

function onParamChanged(id) {
  if (id === "key_on" || id === "key_root" || id === "key_scale") {
    if (!IS_PLUGIN) lanes.forEach(l => { l.computeSemis(); l.refresh(); if (l.semis) l.fakeRender(); });
    refreshAll();
  }
  if (id === "transients" || id === "trim") lanes.forEach(l => l.draw());
  if (/_mute|_solo/.test(id)) refreshDim();
  if (id === "key_root") $("#key_root").textContent = NOTES[P.key_root.v];
}
function refreshDim() {
  const anySolo = lanes.some(l => P[`lane${l.n}_solo`].v);
  lanes.forEach(l => l.row.classList.toggle("dim", !!P[`lane${l.n}_mute`].v || (anySolo && !P[`lane${l.n}_solo`].v)));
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
  refreshDim(); refreshUndo();
}

/* =====================================================================
   BACKEND EVENTS (plugin mode)
   ===================================================================== */
function applyLaneState(arr) {
  (arr || []).forEach((s, i) => {
    const l = lanes[i]; if (!l) return;
    const changed = !l.loop !== !s.loop || (s.loop && l.loop && (s.loop.name !== l.loop.name || s.loop.retuneText !== l.loop.retuneText));
    l.type = s.type || l.type; l.loop = s.loop || null; l.missing = !!s.missing;
    l.cropStart = s.cropStart | 0; l.cropLen = s.cropLen || (s.loop ? s.loop.bars : 0); l.nudge = s.nudge | 0;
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
  $("#host_bpm").textContent = session.bpm.toFixed(2);
});
onBackend("session", d => {
  session.packs = d.packs | 0; session.loops = d.loops | 0; session.status = d.status || ""; session.scanning = !!d.scanning;
  session.banned = d.banned | 0;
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
toggle($("#key_on"), "key_on"); toggle($("#limiter_on"), "limiter_on");
segmented($("#key_scale"), "key_scale"); segmented($("#transients"), "transients");
segmented($("#fill_every"), "fill_every"); segmented($("#fill_style"), "fill_style");
$("#btn_spin_drums").addEventListener("click", () => { pulseSpin(); actions.spinGroup("drums"); });
$("#btn_spin_music").addEventListener("click", () => { pulseSpin(); actions.spinGroup("music"); });
$("#key_root").addEventListener("click", e => { e.stopPropagation();
  showMenu($("#key_root"), NOTES.map((nm, i) => ({ label: nm, sel: i === P.key_root.v, act: () => { remember(); setParam("key_root", i); } }))); });
$("#btn_spin").addEventListener("click", () => { pulseSpin(); actions.spinAll(); });
$("#btn_undo").addEventListener("click", undo); $("#btn_redo").addEventListener("click", redo);
$("#btn_new").addEventListener("click", () => actions.newSession());
$("#btn_add_pack").addEventListener("click", e => { e.stopPropagation(); actions.addPack(); });
$("#btn_save").addEventListener("click", () => actions.saveSession());
$("#btn_open").addEventListener("click", () => actions.openSession());
setupDrag($("#btn_drag_all"), () => lanes);
document.addEventListener("click", hideMenu);
document.addEventListener("keydown", e => {
  if (e.key === "Escape") { hideMenu(); if (openDrawer) toggleDrawer(openDrawer); }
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
      l.draw(l.loop && s && s.play != null ? s.play : null); l.level = s ? s.level : 0; setMeter($(".meter", l.row), l.level, l); });
    const ms = m && m.master ? m.master : [0, 0]; mL = ms[0]; mR = ms[1];
  } else {
    const beats = (now - t0) / 1000 * session.bpm / 60;
    const anySolo = lanes.some(l => P[`lane${l.n}_solo`].v);
    let sum = 0;
    lanes.forEach(l => {
      if (!l.loop) { l.draw(); setMeter($(".meter", l.row), 0, l); return; }
      const len = l.cropLen * 4, pos = (beats % len + len) % len;
      l.draw((l.cropStart * 4 + pos) / (l.loop.bars * 4));
      const audible = !P[`lane${l.n}_mute`].v && (!anySolo || P[`lane${l.n}_solo`].v);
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
  session.bpm = 126; undoStack.length = 0;
}
refreshAll();
addEventListener("resize", fit);
document.fonts.ready.then(fit); fit();
requestAnimationFrame(frame);
