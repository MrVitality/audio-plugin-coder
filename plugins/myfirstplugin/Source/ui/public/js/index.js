import * as Juce from "./juce/index.js";

// ============================================================
// MYFIRSTPLUGIN - JUCE WEBVIEW INTEGRATION
// Phase 4.5: Stems & Dirty Engine
// ============================================================

console.log("myfirstplugin WebView UI Loading...");

// ── Parameter State Management ──
const parameterStates = {
    master_gain: null,
    preview_gain: null,
    stem_drums: null,
    stem_bass: null,
    stem_vocals: null,
    stem_other: null,
    warp_pitch: null,
    warp_stretch: null,
    dirty_amount: null,
    dirty_bits: null
};

let juceAvailable = false;
let uiInitialized = false;

// ── Category Colors ──
const catColors = {
    Kick: '#FF4466', Snare: '#00BBFF', HiHat: '#FFD700', Bass: '#FF6B35',
    Vocal: '#BB66FF', Pad: '#00FFAA', FX: '#FF00AA', Loop: '#66CCFF', OneShot: '#888888'
};

// ── Sample Database (populated from C++ via evaluateJavascript) ──
let sampleDatabase = [];
let selectedSampleIndex = -1;
let waveformData = null;
let sliceMarkers = [];   // Normalized positions (0-1)
let isPlaying = false;
let playheadPosition = 0;
let warpEnabled = false;
let warpMode = 0; // 0=Repitch, 1=Granular, 2=Elastique

// ── Scatter Plot State ──
let scatterZoom = 1.0;
let scatterPanX = 0;
let scatterPanY = 0;
let isDraggingScatter = false;
let dragStartX = 0;
let dragStartY = 0;
let scatterAxisX = 'brightness';
let scatterAxisY = 'transientDensity';
let animationFrame = 0;  // For pulsing selected dot

// ── Animated dot positions (for smooth transitions) ──
let dotPositions = new Map(); // sampleIndex -> {x, y, targetX, targetY}

// ── Filter State ──
let filters = {
    search: '',
    bpmMin: 20,
    bpmMax: 300,
    key: 'All',
    category: 'All'
};

// ── View Mode ──
let viewMode = 'scatter'; // scatter | list | grid

// ── Axis Config ──
const axisConfig = {
    brightness:       { label: 'BRIGHTNESS',  normalize: (v) => v },
    transientDensity: { label: 'TRANSIENTS',  normalize: (v) => Math.min(1, v / 20) },
    bpm:              { label: 'BPM',         normalize: (v) => Math.max(0, Math.min(1, (v - 40) / 240)) },
    duration:         { label: 'DURATION',    normalize: (v) => Math.min(1, v / 10) }
};

document.addEventListener("DOMContentLoaded", () => {
    console.log("=== myfirstplugin Initialization Start ===");

    try {
        juceAvailable = typeof window.__JUCE__ !== 'undefined';
        console.log(`JUCE Backend: ${juceAvailable ? 'Available' : 'Not Available'}`);

        // Initialize all UI components
        initializeScatterPlot();
        initializeAxisSelectors();
        initializeWaveform();
        initializeBrowser();
        initializeControls();
        initializeTransport();
        initializeStemControls();
        initializeWarpControls();
        initializeViewToggle();

        uiInitialized = true;
        console.log("Visual controls initialized");

        // Connect JUCE parameters
        if (juceAvailable) {
            initializeParameterStates();
            console.log("JUCE parameters connected");

            try {
                window.__JUCE__.backend.emitEvent("webViewReady", {});
                console.log("Sent webViewReady event to C++");
            } catch (e) {
                console.warn("Could not send webViewReady event:", e);
            }
        } else {
            console.warn("Running in standalone mode");
            loadMockData();
        }

        // Start animation loop for pulsing selected dot
        requestAnimationFrame(animateScatter);

    } catch (error) {
        console.error("Initialization error:", error);
    }
});

// ── Animation Loop (for pulsing selected dot) ──
function animateScatter() {
    animationFrame++;

    // Animate dot positions toward targets
    let needsRedraw = false;
    for (const [idx, pos] of dotPositions) {
        const dx = pos.targetX - pos.x;
        const dy = pos.targetY - pos.y;
        if (Math.abs(dx) > 0.5 || Math.abs(dy) > 0.5) {
            pos.x += dx * 0.15;
            pos.y += dy * 0.15;
            needsRedraw = true;
        } else {
            pos.x = pos.targetX;
            pos.y = pos.targetY;
        }
    }

    // Redraw at 30fps for pulse effect on selected, or when animating
    if (selectedSampleIndex >= 0 && animationFrame % 2 === 0) {
        needsRedraw = true;
    }

    if (needsRedraw && viewMode === 'scatter') {
        drawScatter();
    }

    requestAnimationFrame(animateScatter);
}

// ── JUCE Parameter Binding ──
function initializeParameterStates() {
    const sliderParams = [
        'master_gain', 'preview_gain',
        'stem_drums', 'stem_bass', 'stem_vocals', 'stem_other',
        'warp_pitch', 'warp_stretch',
        'dirty_amount', 'dirty_bits'
    ];

    for (const paramId of sliderParams) {
        try {
            const state = Juce.getSliderState(paramId);
            parameterStates[paramId] = state;

            state.valueChangedEvent.addListener(() => {
                updateControlFromParameter(paramId, state.getNormalisedValue());
            });

            updateControlFromParameter(paramId, state.getNormalisedValue());
        } catch (e) {
            console.warn(`Could not bind parameter: ${paramId}`, e);
        }
    }
}

function updateControlFromParameter(paramId, normalizedValue) {
    const knob = document.querySelector(`[data-param="${paramId}"]`);
    if (!knob) return;

    const min = parseFloat(knob.dataset.min);
    const max = parseFloat(knob.dataset.max);
    const value = min + normalizedValue * (max - min);

    updateKnobVisual(knob, normalizedValue);
    updateValueDisplay(paramId, value);
}

// ── Axis Selectors ──
function initializeAxisSelectors() {
    const axisXSelect = document.getElementById('axis-x');
    const axisYSelect = document.getElementById('axis-y');

    if (axisXSelect) {
        axisXSelect.addEventListener('change', (e) => {
            scatterAxisX = e.target.value;
            recalculateDotTargets();
            drawScatter();
        });
    }

    if (axisYSelect) {
        axisYSelect.addEventListener('change', (e) => {
            scatterAxisY = e.target.value;
            recalculateDotTargets();
            drawScatter();
        });
    }
}

function getNormalizedAxisValue(sample, axis) {
    const config = axisConfig[axis];
    if (!config) return 0;
    const raw = sample[axis] || 0;
    return config.normalize(raw);
}

function recalculateDotTargets() {
    const canvas = document.getElementById('scatter-canvas');
    if (!canvas) return;
    const panel = canvas.parentElement;
    const w = panel.clientWidth;
    const h = panel.clientHeight;
    const pad = 40;

    const filtered = getFilteredSamples();
    const visibleSet = new Set();

    filtered.forEach(s => {
        const globalIdx = sampleDatabase.indexOf(s);
        visibleSet.add(globalIdx);

        const nx = getNormalizedAxisValue(s, scatterAxisX);
        const ny = getNormalizedAxisValue(s, scatterAxisY);
        const tx = pad + (nx * (w - pad * 2)) * scatterZoom + scatterPanX;
        const ty = (h - pad) - (ny * (h - pad * 2)) * scatterZoom + scatterPanY;

        if (dotPositions.has(globalIdx)) {
            const pos = dotPositions.get(globalIdx);
            pos.targetX = tx;
            pos.targetY = ty;
        } else {
            dotPositions.set(globalIdx, { x: tx, y: ty, targetX: tx, targetY: ty });
        }
    });

    // Remove dots that are no longer visible
    for (const idx of dotPositions.keys()) {
        if (!visibleSet.has(idx)) {
            dotPositions.delete(idx);
        }
    }
}

// ── Scatter Plot ──
function initializeScatterPlot() {
    const canvas = document.getElementById('scatter-canvas');
    if (!canvas) return;

    const resizeObserver = new ResizeObserver(() => {
        recalculateDotTargets();
        drawScatter();
    });
    resizeObserver.observe(canvas.parentElement);

    canvas.addEventListener('mousemove', handleScatterHover);
    canvas.addEventListener('mouseleave', () => {
        document.getElementById('scatter-tooltip').style.display = 'none';
    });

    canvas.addEventListener('click', handleScatterClick);

    // Zoom
    canvas.addEventListener('wheel', (e) => {
        e.preventDefault();
        scatterZoom *= e.deltaY > 0 ? 0.9 : 1.1;
        scatterZoom = Math.max(0.1, Math.min(10, scatterZoom));
        recalculateDotTargets();
        drawScatter();
    });

    // Pan
    canvas.addEventListener('mousedown', (e) => {
        if (e.button === 0) {
            isDraggingScatter = true;
            dragStartX = e.clientX - scatterPanX;
            dragStartY = e.clientY - scatterPanY;
        }
    });
    canvas.addEventListener('mousemove', (e) => {
        if (isDraggingScatter) {
            scatterPanX = e.clientX - dragStartX;
            scatterPanY = e.clientY - dragStartY;
            recalculateDotTargets();
            drawScatter();
        }
    });
    canvas.addEventListener('mouseup', () => { isDraggingScatter = false; });
}

function drawScatter() {
    const canvas = document.getElementById('scatter-canvas');
    if (!canvas || viewMode !== 'scatter') return;

    const panel = canvas.parentElement;
    const dpr = window.devicePixelRatio || 1;
    canvas.width = panel.clientWidth * dpr;
    canvas.height = panel.clientHeight * dpr;
    canvas.style.width = panel.clientWidth + 'px';
    canvas.style.height = panel.clientHeight + 'px';
    const ctx = canvas.getContext('2d');
    ctx.scale(dpr, dpr);
    const w = panel.clientWidth;
    const h = panel.clientHeight;
    const pad = 40;

    // Background
    ctx.fillStyle = '#0D0D12';
    ctx.fillRect(0, 0, w, h);

    // Grid
    ctx.strokeStyle = 'rgba(42,42,54,0.25)';
    ctx.lineWidth = 0.5;
    ctx.setLineDash([4, 4]);
    for (let i = 0; i <= 4; i++) {
        const gx = pad + (w - pad * 2) * (i / 4);
        const gy = pad + (h - pad * 2) * (i / 4);
        ctx.beginPath(); ctx.moveTo(gx, pad); ctx.lineTo(gx, h - pad); ctx.stroke();
        ctx.beginPath(); ctx.moveTo(pad, gy); ctx.lineTo(w - pad, gy); ctx.stroke();
    }
    ctx.setLineDash([]);

    // Dynamic axis labels
    const xLabel = (axisConfig[scatterAxisX]?.label || 'X') + ' \u2192';
    const yLabel = (axisConfig[scatterAxisY]?.label || 'Y') + ' \u2192';

    ctx.fillStyle = '#8888AA';
    ctx.font = '9px Consolas, monospace';
    ctx.textAlign = 'center';
    ctx.fillText(xLabel, w / 2, h - 8);
    ctx.save();
    ctx.translate(12, h / 2);
    ctx.rotate(-Math.PI / 2);
    ctx.fillText(yLabel, 0, 0);
    ctx.restore();

    // Filter samples
    const filtered = getFilteredSamples();

    // Pulse factor for selected dot
    const pulsePhase = (animationFrame % 60) / 60;
    const pulseFactor = 1 + 0.3 * Math.sin(pulsePhase * Math.PI * 2);

    // Draw dots using animated positions
    filtered.forEach(s => {
        const globalIdx = sampleDatabase.indexOf(s);
        const pos = dotPositions.get(globalIdx);
        if (!pos) return;

        const px = pos.x;
        const py = pos.y;

        if (px < pad - 10 || px > w - pad + 10 || py < pad - 10 || py > h - pad + 10) return;

        const isSelected = globalIdx === selectedSampleIndex;
        const baseR = isSelected ? 7 : 5;
        const r = isSelected ? baseR * pulseFactor : baseR;
        const color = catColors[s.category] || '#888888';

        // Glow (larger for selected)
        const glowR = isSelected ? r + 10 : r + 6;
        const glowAlpha = isSelected ? '60' : '40';
        const grad = ctx.createRadialGradient(px, py, r * 0.5, px, py, glowR);
        grad.addColorStop(0, color + glowAlpha);
        grad.addColorStop(1, color + '00');
        ctx.beginPath();
        ctx.arc(px, py, glowR, 0, Math.PI * 2);
        ctx.fillStyle = grad;
        ctx.fill();

        // Dot
        ctx.beginPath();
        ctx.arc(px, py, r, 0, Math.PI * 2);
        ctx.fillStyle = color;
        ctx.fill();

        if (isSelected) {
            ctx.strokeStyle = '#FFFFFF';
            ctx.lineWidth = 2;
            ctx.stroke();

            // Extra outer ring pulse
            ctx.beginPath();
            ctx.arc(px, py, r + 4 * pulseFactor, 0, Math.PI * 2);
            ctx.strokeStyle = color + '44';
            ctx.lineWidth = 1;
            ctx.stroke();
        }
    });

    // Update count
    const countEl = document.querySelector('#scatter-panel .panel-header span:last-child');
    if (countEl) countEl.textContent = `${filtered.length} samples`;
}

function handleScatterHover(e) {
    if (isDraggingScatter) return;

    const canvas = document.getElementById('scatter-canvas');
    const rect = canvas.getBoundingClientRect();
    const mx = e.clientX - rect.left;
    const my = e.clientY - rect.top;
    const tooltip = document.getElementById('scatter-tooltip');

    const filtered = getFilteredSamples();
    let found = null;
    let foundDist = Infinity;

    for (let i = filtered.length - 1; i >= 0; i--) {
        const globalIdx = sampleDatabase.indexOf(filtered[i]);
        const pos = dotPositions.get(globalIdx);
        if (!pos) continue;

        const dist = Math.hypot(mx - pos.x, my - pos.y);
        if (dist < 12 && dist < foundDist) {
            found = filtered[i];
            foundDist = dist;
        }
    }

    if (found) {
        tooltip.style.display = 'block';
        tooltip.style.left = (mx + 14) + 'px';
        tooltip.style.top = (my - 10) + 'px';
        tooltip.querySelector('.tt-name').textContent = found.name;
        tooltip.querySelector('.tt-meta').textContent =
            `${found.bpm} BPM | ${found.key} | ${found.category} | ${found.duration}s`;
        canvas.style.cursor = 'pointer';
    } else {
        tooltip.style.display = 'none';
        canvas.style.cursor = isDraggingScatter ? 'grabbing' : 'default';
    }
}

function handleScatterClick(e) {
    const canvas = document.getElementById('scatter-canvas');
    const rect = canvas.getBoundingClientRect();
    const mx = e.clientX - rect.left;
    const my = e.clientY - rect.top;

    const filtered = getFilteredSamples();
    let closest = null;
    let closestDist = Infinity;

    for (let i = filtered.length - 1; i >= 0; i--) {
        const globalIdx = sampleDatabase.indexOf(filtered[i]);
        const pos = dotPositions.get(globalIdx);
        if (!pos) continue;

        const dist = Math.hypot(mx - pos.x, my - pos.y);
        if (dist < 12 && dist < closestDist) {
            closest = filtered[i];
            closestDist = dist;
        }
    }

    if (closest) {
        selectSample(sampleDatabase.indexOf(closest));
    }
}

// ── Waveform ──
function initializeWaveform() {
    const canvas = document.getElementById('waveform-canvas');
    if (!canvas) return;

    const resizeObserver = new ResizeObserver(() => drawWaveform());
    resizeObserver.observe(canvas.parentElement);
}

function drawWaveform() {
    const canvas = document.getElementById('waveform-canvas');
    if (!canvas) return;
    const panel = canvas.parentElement;
    const dpr = window.devicePixelRatio || 1;
    canvas.width = panel.clientWidth * dpr;
    canvas.height = (panel.clientHeight - 40) * dpr;
    canvas.style.width = panel.clientWidth + 'px';
    canvas.style.height = (panel.clientHeight - 40) + 'px';
    const ctx = canvas.getContext('2d');
    ctx.scale(dpr, dpr);
    const w = panel.clientWidth;
    const h = panel.clientHeight - 40;
    const mid = h / 2;

    ctx.fillStyle = '#0D0D12';
    ctx.fillRect(0, 0, w, h);

    // Center line
    ctx.strokeStyle = '#2A2A36';
    ctx.lineWidth = 1;
    ctx.beginPath();
    ctx.moveTo(0, mid);
    ctx.lineTo(w, mid);
    ctx.stroke();

    if (!waveformData || waveformData.length === 0) {
        ctx.fillStyle = '#8888AA';
        ctx.font = '11px Consolas, monospace';
        ctx.textAlign = 'center';
        ctx.fillText('Select a sample to view waveform', w / 2, mid);
        return;
    }

    // Draw waveform
    ctx.fillStyle = 'rgba(0,187,255,0.35)';
    ctx.strokeStyle = '#00BBFF';
    ctx.lineWidth = 0.8;
    ctx.beginPath();
    for (let x = 0; x < w; x++) {
        const idx = Math.floor((x / w) * waveformData.length);
        const amp = waveformData[idx] * mid * 0.85;
        if (x === 0) ctx.moveTo(x, mid - amp);
        else ctx.lineTo(x, mid - amp);
    }
    for (let x = w - 1; x >= 0; x--) {
        const idx = Math.floor((x / w) * waveformData.length);
        const amp = waveformData[idx] * mid * 0.85;
        ctx.lineTo(x, mid + amp);
    }
    ctx.closePath();
    ctx.fill();
    ctx.stroke();

    // Slice markers
    if (sliceMarkers.length > 0) {
        ctx.strokeStyle = '#FFD700';
        ctx.lineWidth = 1;
        ctx.setLineDash([4, 3]);
        for (const marker of sliceMarkers) {
            const mx = w * marker;
            ctx.beginPath();
            ctx.moveTo(mx, 0);
            ctx.lineTo(mx, h);
            ctx.stroke();
        }
        ctx.setLineDash([]);

        // Slice count label
        ctx.fillStyle = '#FFD700';
        ctx.font = '9px Consolas, monospace';
        ctx.textAlign = 'right';
        ctx.fillText(`${sliceMarkers.length} slices`, w - 6, 12);
    }

    // Playhead
    if (isPlaying || playheadPosition > 0) {
        const px = w * playheadPosition;
        ctx.strokeStyle = '#FF4466';
        ctx.lineWidth = 2;
        ctx.beginPath();
        ctx.moveTo(px, 0);
        ctx.lineTo(px, h);
        ctx.stroke();
    }
}

// ── Browser Table ──
function initializeBrowser() {
    const searchInput = document.querySelector('.browser-filters input[type="text"]');
    if (searchInput) searchInput.addEventListener('input', (e) => {
        filters.search = e.target.value.toLowerCase();
        refreshAllViews();
    });

    const bpmMinInput = document.querySelector('.browser-filters input[placeholder="BPM min"]');
    if (bpmMinInput) bpmMinInput.addEventListener('change', (e) => {
        filters.bpmMin = parseInt(e.target.value) || 20;
        refreshAllViews();
    });

    const bpmMaxInput = document.querySelector('.browser-filters input[placeholder="BPM max"]');
    if (bpmMaxInput) bpmMaxInput.addEventListener('change', (e) => {
        filters.bpmMax = parseInt(e.target.value) || 300;
        refreshAllViews();
    });

    const keySelect = document.querySelectorAll('.browser-filters select')[0];
    if (keySelect) keySelect.addEventListener('change', (e) => {
        filters.key = e.target.value.replace('All Keys', 'All');
        refreshAllViews();
    });

    const catSelect = document.querySelectorAll('.browser-filters select')[1];
    if (catSelect) catSelect.addEventListener('change', (e) => {
        filters.category = e.target.value.replace('All Types', 'All');
        refreshAllViews();
    });

    document.querySelectorAll('.browser-table th').forEach(th => {
        th.addEventListener('click', () => {
            const col = th.textContent.trim().toLowerCase();
            sortBrowser(col);
        });
    });
}

function refreshAllViews() {
    recalculateDotTargets();
    refreshBrowser();
    refreshGridView();
    drawScatter();
}

function getFilteredSamples() {
    return sampleDatabase.filter(s => {
        if (filters.search && !s.name.toLowerCase().includes(filters.search)) return false;
        if (s.bpm < filters.bpmMin || s.bpm > filters.bpmMax) return false;
        if (filters.key !== 'All' && s.key !== filters.key) return false;
        if (filters.category !== 'All' && s.category !== filters.category) return false;
        return true;
    });
}

function refreshBrowser() {
    const tbody = document.getElementById('browser-body');
    if (!tbody) return;
    tbody.innerHTML = '';

    const filtered = getFilteredSamples();
    filtered.forEach(s => {
        const globalIdx = sampleDatabase.indexOf(s);
        const tr = document.createElement('tr');
        if (globalIdx === selectedSampleIndex) tr.classList.add('selected');
        const color = catColors[s.category] || '#888888';
        tr.innerHTML = `
            <td style="max-width:140px;overflow:hidden;text-overflow:ellipsis;white-space:nowrap;">${s.name}</td>
            <td>${s.bpm}</td>
            <td>${s.key}</td>
            <td><span class="cat-badge" style="background:${color}22;color:${color};">${s.category}</span></td>
            <td>${s.duration}s</td>
        `;
        tr.addEventListener('click', () => selectSample(globalIdx));
        tbody.appendChild(tr);
    });

    const countEl = document.querySelector('#browser-panel .panel-header span:last-child');
    if (countEl) countEl.textContent = `${filtered.length} results`;
}

// ── Grid View ──
function refreshGridView() {
    const gridView = document.getElementById('grid-view');
    if (!gridView) return;
    gridView.innerHTML = '';

    const container = document.createElement('div');
    container.className = 'grid-container';

    const filtered = getFilteredSamples();
    filtered.forEach(s => {
        const globalIdx = sampleDatabase.indexOf(s);
        const card = document.createElement('div');
        card.className = 'grid-card' + (globalIdx === selectedSampleIndex ? ' selected' : '');
        const color = catColors[s.category] || '#888888';

        card.innerHTML = `
            <div style="display:flex;align-items:center;gap:6px;">
                <span class="grid-card-dot" style="background:${color};"></span>
                <span class="grid-card-cat" style="color:${color};">${s.category}</span>
            </div>
            <div class="grid-card-name" title="${s.name}">${s.name}</div>
            <div class="grid-card-meta">${s.bpm} BPM | ${s.key} | ${s.duration}s</div>
        `;

        card.addEventListener('click', () => selectSample(globalIdx));
        container.appendChild(card);
    });

    gridView.appendChild(container);
}

let sortField = 'name';
let sortAsc = true;
function sortBrowser(field) {
    if (sortField === field) sortAsc = !sortAsc;
    else { sortField = field; sortAsc = true; }

    const fieldMap = { name: 'name', bpm: 'bpm', key: 'key', type: 'category', dur: 'duration' };
    const key = fieldMap[field] || 'name';

    sampleDatabase.sort((a, b) => {
        let va = a[key], vb = b[key];
        if (typeof va === 'string') return sortAsc ? va.localeCompare(vb) : vb.localeCompare(va);
        return sortAsc ? va - vb : vb - va;
    });
    refreshAllViews();
}

// ── View Toggle ──
function initializeViewToggle() {
    document.querySelectorAll('.view-toggle .btn').forEach(btn => {
        btn.addEventListener('click', () => {
            document.querySelectorAll('.view-toggle .btn').forEach(b => b.classList.remove('active'));
            btn.classList.add('active');
            viewMode = btn.dataset.view;
            applyViewMode();
        });
    });
}

function applyViewMode() {
    const scatterCanvas = document.getElementById('scatter-canvas');
    const gridView = document.getElementById('grid-view');
    const browserPanel = document.getElementById('browser-panel');
    const tooltip = document.getElementById('scatter-tooltip');

    if (!scatterCanvas || !gridView) return;

    switch (viewMode) {
        case 'scatter':
            scatterCanvas.style.display = 'block';
            gridView.style.display = 'none';
            if (browserPanel) browserPanel.style.display = '';
            if (tooltip) tooltip.style.display = 'none';
            recalculateDotTargets();
            drawScatter();
            break;

        case 'list':
            // In list mode, hide scatter and show full browser
            scatterCanvas.style.display = 'none';
            gridView.style.display = 'none';
            if (browserPanel) browserPanel.style.display = '';
            if (tooltip) tooltip.style.display = 'none';
            refreshBrowser();
            break;

        case 'grid':
            scatterCanvas.style.display = 'none';
            gridView.style.display = 'block';
            if (browserPanel) browserPanel.style.display = '';
            if (tooltip) tooltip.style.display = 'none';
            refreshGridView();
            break;
    }
}

// ── Sample Selection ──
function selectSample(index) {
    selectedSampleIndex = index;
    const sample = sampleDatabase[index];
    if (!sample) return;

    const fnEl = document.getElementById('wf-filename');
    if (fnEl) fnEl.textContent = sample.name;

    const infoEl = document.querySelector('.transport-info');
    if (infoEl) infoEl.textContent = `${sample.bpm} BPM | ${sample.key} | ${sample.category} | ${sample.duration}s`;

    const statusCenter = document.querySelector('.status-bar > div:nth-child(2)');
    if (statusCenter) statusCenter.textContent = `${sample.name} | ${sample.bpm} BPM | ${sample.key} | ${sample.category}`;

    const statusRight = document.querySelector('.status-bar > div:nth-child(3)');
    if (statusRight) statusRight.textContent = `${sample.sampleRate || 44100} Hz | ${sample.bitDepth || 16}-bit | ${(sample.channels || 2) > 1 ? 'Stereo' : 'Mono'} | ${sample.duration}s`;

    // Tell C++ to load this sample
    if (juceAvailable && window.__JUCE__) {
        try {
            window.__JUCE__.backend.emitEvent("loadSample", { path: sample.path, index: index });
        } catch (e) {
            console.warn("Could not send loadSample event:", e);
        }
    }

    // Generate mock waveform for standalone preview
    if (!juceAvailable) {
        generateMockWaveform(sample);
    }

    playheadPosition = 0;
    drawWaveform();
    refreshBrowser();
    refreshGridView();
    drawScatter();
}

function generateMockWaveform(sample) {
    const len = 1000;
    waveformData = new Float32Array(len);
    const isPercussive = ['Kick', 'Snare', 'HiHat', 'OneShot'].includes(sample.category);
    for (let i = 0; i < len; i++) {
        const t = i / len;
        if (isPercussive) {
            const env = Math.exp(-t * 6);
            waveformData[i] = Math.sin(t * 120) * env * (0.7 + 0.3 * Math.random());
        } else {
            const env = Math.sin(t * Math.PI);
            waveformData[i] = Math.sin(t * 40) * env * (0.5 + 0.3 * Math.sin(t * 7)) * (0.8 + 0.2 * Math.random());
        }
    }
}

// ── Controls (Knobs, Faders, Toggles) ──
function initializeControls() {
    document.querySelectorAll('.knob').forEach(knob => {
        let startY, startValue;
        const onMove = (e) => {
            const delta = (startY - e.clientY) / 150;
            const newVal = Math.max(0, Math.min(1, startValue + delta));
            updateKnobVisual(knob, newVal);

            const paramId = knob.dataset.param;
            const min = parseFloat(knob.dataset.min);
            const max = parseFloat(knob.dataset.max);
            updateValueDisplay(paramId, min + newVal * (max - min));

            if (parameterStates[paramId]) {
                parameterStates[paramId].setNormalisedValue(newVal);
            }
        };
        const onUp = () => {
            document.removeEventListener('mousemove', onMove);
            document.removeEventListener('mouseup', onUp);
        };
        knob.addEventListener('mousedown', (e) => {
            startY = e.clientY;
            startValue = getKnobNormalizedValue(knob);
            document.addEventListener('mousemove', onMove);
            document.addEventListener('mouseup', onUp);
        });
    });

    document.querySelectorAll('.toggle-row').forEach(row => {
        row.querySelectorAll('.toggle-btn').forEach(btn => {
            btn.addEventListener('click', () => {
                row.querySelectorAll('.toggle-btn').forEach(b => b.classList.remove('active'));
                btn.classList.add('active');
            });
        });
    });

    document.querySelectorAll('.stem-btn').forEach(btn => {
        btn.addEventListener('click', () => btn.classList.toggle('active'));
    });
}

function getKnobNormalizedValue(knob) {
    const min = parseFloat(knob.dataset.min);
    const max = parseFloat(knob.dataset.max);
    const val = parseFloat(knob.dataset.value);
    return (val - min) / (max - min);
}

function updateKnobVisual(knobEl, normalized) {
    const min = parseFloat(knobEl.dataset.min);
    const max = parseFloat(knobEl.dataset.max);
    knobEl.dataset.value = (min + normalized * (max - min)).toString();

    const svg = knobEl.querySelector('.knob-svg');
    if (!svg) return;

    const isLarge = knobEl.classList.contains('large');
    const cx = isLarge ? 28 : 24;
    const cy = isLarge ? 28 : 24;
    const r = isLarge ? 22 : 18;

    const startAngle = (5 * Math.PI) / 4;
    const endAngle = -Math.PI / 4;
    const totalArc = startAngle - endAngle;
    const angle = startAngle - normalized * totalArc;

    const pointer = svg.querySelector('.knob-pointer');
    if (!pointer) return;

    const pointerLen = r * 0.7;
    const px = cx + pointerLen * Math.cos(angle);
    const py = cy - pointerLen * Math.sin(angle);
    pointer.setAttribute('x2', px);
    pointer.setAttribute('y2', py);
}

function updateValueDisplay(paramId, value) {
    const knob = document.querySelector(`[data-param="${paramId}"]`);
    if (!knob) return;
    const valueEl = knob.parentElement.querySelector('.knob-value');
    if (!valueEl) return;

    switch (paramId) {
        case 'master_gain':
        case 'preview_gain':
            valueEl.textContent = value.toFixed(1) + ' dB'; break;
        case 'warp_pitch':
            valueEl.textContent = (value >= 0 ? '+' : '') + value.toFixed(0) + ' st'; break;
        case 'warp_stretch':
            valueEl.textContent = value.toFixed(2) + 'x'; break;
        case 'dirty_amount':
            valueEl.textContent = Math.round(value * 100) + '%'; break;
        case 'dirty_bits':
            valueEl.textContent = Math.round(value) + ' bit'; break;
        default:
            valueEl.textContent = value.toFixed(2);
    }
}

// ── Transport ──
function initializeTransport() {
    const playBtn = document.getElementById('play-btn');
    const stopBtn = document.getElementById('stop-btn');
    const loopBtn = document.getElementById('loop-btn');
    const revBtn = document.getElementById('rev-btn');

    if (playBtn) playBtn.addEventListener('click', () => {
        isPlaying = true;
        if (juceAvailable && window.__JUCE__) {
            try { window.__JUCE__.backend.emitEvent("transport", { action: "play" }); } catch (e) {}
        }
    });

    if (stopBtn) stopBtn.addEventListener('click', () => {
        isPlaying = false;
        playheadPosition = 0;
        drawWaveform();
        if (juceAvailable && window.__JUCE__) {
            try { window.__JUCE__.backend.emitEvent("transport", { action: "stop" }); } catch (e) {}
        }
    });

    if (loopBtn) loopBtn.addEventListener('click', () => {
        loopBtn.classList.toggle('active');
        if (juceAvailable && window.__JUCE__) {
            try { window.__JUCE__.backend.emitEvent("transport", { action: "loop", enabled: loopBtn.classList.contains('active') }); } catch (e) {}
        }
    });

    if (revBtn) revBtn.addEventListener('click', () => {
        revBtn.classList.toggle('active');
        if (juceAvailable && window.__JUCE__) {
            try { window.__JUCE__.backend.emitEvent("transport", { action: "reverse", enabled: revBtn.classList.contains('active') }); } catch (e) {}
        }
    });
}

// ── Stem Controls ──
let currentSolo = 0; // 0=none
let stemMuted = { 1: false, 2: false, 3: false, 4: false };
let stemsAvailable = false;

function initializeStemControls() {
    // Separate button
    const sepBtn = document.getElementById('separate-btn');
    if (sepBtn) {
        sepBtn.addEventListener('click', () => {
            if (juceAvailable && window.__JUCE__) {
                try {
                    window.__JUCE__.backend.emitEvent("startStemSeparation", {});
                    sepBtn.textContent = 'Separating...';
                    sepBtn.disabled = true;
                } catch (e) {}
            }
        });
    }

    // Solo buttons (exclusive - clicking same solo toggles off)
    document.querySelectorAll('.stem-btn.solo').forEach(btn => {
        btn.addEventListener('click', () => {
            const stemIdx = parseInt(btn.dataset.solo);
            if (currentSolo === stemIdx) {
                currentSolo = 0; // Toggle off
                btn.classList.remove('active');
            } else {
                // Deactivate all solos
                document.querySelectorAll('.stem-btn.solo').forEach(b => b.classList.remove('active'));
                currentSolo = stemIdx;
                btn.classList.add('active');
            }
            if (juceAvailable && window.__JUCE__) {
                try { window.__JUCE__.backend.emitEvent("setStemSolo", { stem: currentSolo }); } catch (e) {}
            }
        });
    });

    // Mute buttons (toggle stem gain to 0 via parameter state)
    document.querySelectorAll('.stem-btn.mute').forEach(btn => {
        btn.addEventListener('click', () => {
            const stemIdx = parseInt(btn.dataset.mute);
            stemMuted[stemIdx] = !stemMuted[stemIdx];
            btn.classList.toggle('active', stemMuted[stemIdx]);

            // Map stem index to parameter ID
            const paramMap = { 1: 'stem_drums', 2: 'stem_bass', 3: 'stem_vocals', 4: 'stem_other' };
            const paramId = paramMap[stemIdx];
            if (paramId && parameterStates[paramId]) {
                parameterStates[paramId].setNormalisedValue(stemMuted[stemIdx] ? 0 : 1);
            }
        });
    });

    // Stem fader drag interaction
    document.querySelectorAll('.stem-fader-track[data-param]').forEach(track => {
        const paramId = track.dataset.param;
        let dragging = false;

        const updateFader = (e) => {
            const rect = track.getBoundingClientRect();
            const y = 1 - Math.max(0, Math.min(1, (e.clientY - rect.top) / rect.height));
            const fill = track.querySelector('.stem-fader-fill');
            const thumb = track.querySelector('.stem-fader-thumb');
            if (fill) fill.style.height = (y * 100) + '%';
            if (thumb) thumb.style.bottom = `calc(${y * 100}% - 3px)`;

            if (parameterStates[paramId]) {
                parameterStates[paramId].setNormalisedValue(y);
            }
        };

        track.addEventListener('mousedown', (e) => {
            dragging = true;
            updateFader(e);
            e.preventDefault();
        });

        window.addEventListener('mousemove', (e) => {
            if (dragging) updateFader(e);
        });

        window.addEventListener('mouseup', () => {
            dragging = false;
        });
    });
}

// ── Warp Controls ──
function initializeWarpControls() {
    // Warp toggle
    const warpToggle = document.getElementById('warp-toggle');
    if (warpToggle) {
        warpToggle.addEventListener('click', () => {
            warpEnabled = !warpEnabled;
            warpToggle.classList.toggle('active', warpEnabled);
            if (juceAvailable && window.__JUCE__) {
                try { window.__JUCE__.backend.emitEvent("setWarpEnabled", { enabled: warpEnabled }); } catch (e) {}
            }
        });
    }

    // Warp mode buttons
    const warpModes = document.querySelectorAll('[data-warp-mode]');
    warpModes.forEach(btn => {
        btn.addEventListener('click', () => {
            const mode = parseInt(btn.dataset.warpMode);
            warpMode = mode;
            warpModes.forEach(b => b.classList.remove('active'));
            btn.classList.add('active');
            if (juceAvailable && window.__JUCE__) {
                try { window.__JUCE__.backend.emitEvent("setWarpMode", { mode }); } catch (e) {}
            }
        });
    });

    // Slice buttons
    const sliceTransientBtn = document.getElementById('slice-transient');
    if (sliceTransientBtn) {
        sliceTransientBtn.addEventListener('click', () => {
            const sensitivity = 0.5; // Default sensitivity
            if (juceAvailable && window.__JUCE__) {
                try { window.__JUCE__.backend.emitEvent("generateSlices", { type: "transient", sensitivity }); } catch (e) {}
            }
        });
    }

    const sliceGridBtn = document.getElementById('slice-grid');
    if (sliceGridBtn) {
        sliceGridBtn.addEventListener('click', () => {
            // Use BPM from selected sample if available
            let bpm = 120;
            if (selectedSampleIndex >= 0 && sampleDatabase[selectedSampleIndex]) {
                const s = sampleDatabase[selectedSampleIndex];
                if (s.bpm && s.bpm > 0) bpm = s.bpm;
            }
            if (juceAvailable && window.__JUCE__) {
                try { window.__JUCE__.backend.emitEvent("generateSlices", { type: "grid", bpm, division: 4 }); } catch (e) {}
            }
        });
    }

    const sliceClearBtn = document.getElementById('slice-clear');
    if (sliceClearBtn) {
        sliceClearBtn.addEventListener('click', () => {
            sliceMarkers = [];
            drawWaveform();
            if (juceAvailable && window.__JUCE__) {
                try { window.__JUCE__.backend.emitEvent("clearSlices", {}); } catch (e) {}
            }
        });
    }
}

// ── Global functions called from C++ via evaluateJavascript ──

window.addSamples = function(samples) {
    sampleDatabase = sampleDatabase.concat(samples);
    refreshAllViews();
};

window.setSamples = function(samples) {
    sampleDatabase = samples;
    selectedSampleIndex = -1;
    dotPositions.clear();
    refreshAllViews();
};

window.setWaveformData = function(peaks) {
    waveformData = new Float32Array(peaks);
    drawWaveform();
};

window.setSliceMarkers = function(markers) {
    sliceMarkers = markers || [];
    drawWaveform();
};

window.updatePlayhead = function(position) {
    playheadPosition = position;
    drawWaveform();
    const timeEl = document.querySelector('.transport-time');
    if (timeEl && selectedSampleIndex >= 0) {
        const sample = sampleDatabase[selectedSampleIndex];
        if (sample) {
            const secs = position * sample.duration;
            const mins = Math.floor(secs / 60);
            const rem = (secs % 60).toFixed(3);
            timeEl.textContent = `${mins}:${rem.padStart(6, '0')}`;
        }
    }
};

window.updateScanProgress = function(current, total) {
    const progressFill = document.querySelector('.status-bar .progress-fill');
    const statusLeft = document.querySelector('.status-bar > div:first-child');
    if (progressFill) progressFill.style.width = (current / total * 100) + '%';
    if (statusLeft) {
        if (current >= total) {
            statusLeft.innerHTML = `<span class="progress-bar"><span class="progress-fill" style="width:100%"></span></span> Scan complete: ${total} samples analyzed`;
        } else {
            statusLeft.innerHTML = `<span class="progress-bar"><span class="progress-fill" style="width:${current/total*100}%"></span></span> Scanning... ${current}/${total}`;
        }
    }
};

window.updateMeters = function(peakL, peakR) {
    const meter = document.querySelector('.peak-meter-fill');
    if (meter) {
        const peak = Math.max(peakL, peakR);
        meter.style.width = Math.min(100, peak * 100) + '%';
    }
};

window.updateStemStatus = function(running, progress, ready) {
    const sepBtn = document.getElementById('separate-btn');
    if (sepBtn) {
        if (running) {
            sepBtn.textContent = `Separating... ${Math.round(progress * 100)}%`;
            sepBtn.disabled = true;
        } else if (ready) {
            sepBtn.textContent = '\u2713 Stems Ready';
            sepBtn.disabled = false;
            stemsAvailable = true;

            // Enable stem fader visual indicator
            document.querySelectorAll('.stem-channel').forEach(ch => {
                ch.style.opacity = '1.0';
            });
        } else {
            sepBtn.textContent = '\u2699 Separate';
            sepBtn.disabled = false;
        }
    }
};

// Called from C++ after native folder picker resolves
window.setScanPath = function(path) {
    const scanPathDisplay = document.getElementById('scan-path-display');
    if (scanPathDisplay) scanPathDisplay.textContent = 'Scanning: ' + path;
    console.log("Scan started for:", path);
};

// ── Mock Data (for standalone browser preview) ──
function loadMockData() {
    sampleDatabase = [];
    const categories = ['Kick', 'Snare', 'HiHat', 'Bass', 'Vocal', 'Pad', 'FX', 'Loop', 'OneShot'];
    const keys = ['C', 'C#', 'D', 'Eb', 'E', 'F', 'F#', 'G', 'Ab', 'A', 'Bb', 'B'];
    const names = [
        '808_hard', '909_punch', 'vinyl_crackle', 'deep_sub', 'airy_pad',
        'crisp_hat', 'clap_tight', 'vocal_chop', 'fx_riser', 'synth_stab',
        'boom_kick', 'snare_crack', 'shaker_loop', 'bass_wobble', 'pad_lush'
    ];

    for (let i = 0; i < 234; i++) {
        const cat = categories[Math.floor(Math.random() * categories.length)];
        sampleDatabase.push({
            name: names[Math.floor(Math.random() * names.length)] + '_' + (i + 1) + '.wav',
            path: 'C:\\Samples\\' + cat.toLowerCase() + '\\sample_' + i + '.wav',
            bpm: Math.round(60 + Math.random() * 180),
            key: keys[Math.floor(Math.random() * keys.length)],
            category: cat,
            duration: +(0.05 + Math.random() * 8).toFixed(2),
            brightness: Math.random(),
            transientDensity: Math.random() * 15,
            sampleRate: 44100,
            bitDepth: 16,
            channels: 2
        });
    }

    dotPositions.clear();
    refreshAllViews();
    window.updateScanProgress(234, 234);
}

console.log("myfirstplugin WebView UI script loaded");
