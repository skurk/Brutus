#pragma once

#include <string_view>

namespace Brutus
{
	inline constexpr std::string_view kRemotePage = R"HTML(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Brutus remote</title>
<style>
html, body { height: 100%; margin: 0; }
body { font: 14px "Segoe UI", system-ui, sans-serif; background: #f0f0f0; color: #000; display: flex; flex-direction: column; overflow: hidden; }
.tabs { display: flex; padding: 8px 8px 0; flex: none; }
.tab { width: 112px; height: 30px; line-height: 30px; text-align: center; background: #dee4eb; border: 1px solid #96a0ac; color: #464e5a; margin-right: -1px; box-sizing: border-box; cursor: pointer; }
.tab.selected { background: #fff; color: #000; box-shadow: inset 0 3px 0 #0078d4; }
.page { flex: 1; min-height: 0; display: flex; flex-direction: column; margin: 0 8px; padding: 6px; box-sizing: border-box; border-top: 1px solid #96a0ac; background: #f0f0f0; }
.operation-view, .operation { flex: 1; min-height: 0; display: flex; flex-direction: column; }
.waterfall { flex: 0.39; min-height: 0; background: #090c14; border: 1px solid #96a0ac; }
.waterfall img { display: block; width: 100%; height: 100%; object-fit: fill; }
.waterfall canvas { display: block; width: 100%; height: 100%; image-rendering: pixelated; }
.panes { flex: 0.61; min-height: 0; display: flex; gap: 6px; margin-top: 6px; }
fieldset { margin: 0; min-width: 0; min-height: 0; flex: 1; display: flex; flex-direction: column; border: 1px solid #c8ced6; background: #fff; padding: 2px 6px 6px; box-sizing: border-box; }
fieldset.cq { flex: 0.32; }
fieldset.qso { flex: 0.68; }
legend { padding: 0 3px; color: #222; }
.scroll { flex: 1; min-height: 0; overflow: auto; }
table { border-collapse: collapse; width: 100%; font-size: 13px; }
th { position: sticky; top: 0; background: #fff; text-align: left; font-weight: 600; padding: 3px 6px; border-bottom: 1px solid #c8ced6; }
td { padding: 2px 6px; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; max-width: 0; border-bottom: 1px solid #eef1f4; }
tbody tr.queueable { cursor: pointer; }
.controls { flex: none; display: flex; align-items: center; gap: 10px; margin-top: 8px; padding: 8px 10px; flex-wrap: wrap; }
.callcq { width: 130px; height: 62px; background: #1c65e1; color: #fff; border: 1px solid #1c65e1; font-weight: 700; font-size: 14px; }
.callcq:disabled { background: #c0cfe6; border-color: #c0cfe6; }
.card { background: #fff; border: 1px solid #96a0ac; padding: 8px 10px; }
.card .labels, .card .inputs { display: flex; align-items: center; gap: 10px; }
.card .labels span { font-weight: 700; }
.card .labels span:nth-child(1), .card .inputs select:nth-child(1) { width: 184px; }
.card .labels span:nth-child(2), .card .inputs select:nth-child(2) { width: 154px; }
.card .inputs input { width: 90px; }
.spacer { flex: 1; }
.badge { width: 204px; height: 44px; line-height: 44px; text-align: center; border: 1px solid #96a0ac; background: #f5f7f9; color: #707b89; }
.btn { height: 44px; min-width: 150px; background: #fff; color: #546476; border: 1px solid #d2dae2; padding: 0 12px; font: inherit; }
.btn:disabled { color: #9aa5b2; }
.btn.stop { color: #d33640; border-color: #ec828a; }
.status { flex: none; padding: 6px 10px; border-top: 1px solid #96a0ac; background: #f0f0f0; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; font-size: 13px; }
.elapsed { color: #333; margin-left: 12px; }
[hidden] { display: none !important; }
.panel { flex: 1; min-height: 0; display: flex; flex-direction: column; overflow: auto; background: #fff; border: 1px solid #c8ced6; padding: 12px 14px; margin-top: 6px; box-sizing: border-box; }
.form-group { border: 1px solid #c8ced6; margin: 0 0 14px; padding: 6px 14px 12px; }
.form-group legend { padding: 0 4px; }
.form-row { display: flex; align-items: center; gap: 12px; margin: 8px 0; }
.form-row .caption { width: 260px; flex: none; }
.form-row input[type=text], .form-row input[type=number], .form-row select { min-width: 200px; height: 26px; font: inherit; }
.form-row .btn { min-width: 160px; height: 32px; }
.check { display: inline-flex; gap: 8px; align-items: center; margin: 4px 0; }
.status-note { color: #3d4a5c; font-style: italic; }
fieldset.log { flex: 1; min-height: 200px; display: flex; flex-direction: column; border: 1px solid #c8ced6; background: #fff; margin: 0; padding: 2px 6px 6px; }
fieldset.log .scroll { min-height: 0; }
</style>
</head>
<body>
<div class="tabs">
  <div class="tab selected" data-tab="Operation">Operation</div>
  <div class="tab" data-tab="Rig">Rig</div>
  <div class="tab" data-tab="Audio">Audio</div>
  <div class="tab" data-tab="Settings">Settings</div>
  <div class="tab" data-tab="Log">Log</div>
</div>
<div class="page">
  <div id="operationView" class="operation-view">
    <div class="operation">
      <div class="waterfall"><img id="waterfall" alt="Waterfall"><canvas id="waterfallCanvas" hidden></canvas></div>
      <div class="panes">
        <fieldset class="cq"><legend>CQ activity</legend><div class="scroll"><table id="cq"><thead></thead><tbody></tbody></table></div></fieldset>
        <fieldset class="qso"><legend>QSO activity</legend><div class="scroll"><table id="qso"><thead></thead><tbody></tbody></table></div></fieldset>
      </div>
    </div>
    <div class="controls">
      <button id="callCq" class="callcq">Call CQ</button>
      <div class="card">
        <div class="labels"><span>Initial speed</span><span>Band preset</span><span>Dial frequency</span></div>
        <div class="inputs">
          <select id="initialSpeed"></select>
          <select id="preset"></select>
          <input id="frequency" type="text" inputmode="decimal" spellcheck="false"><span>kHz</span>
        </div>
      </div>
      <div class="spacer"></div>
      <div id="session" class="badge">&#9679; Simulator Idle</div>
      <button id="radio" class="btn">Connect radio</button>
      <button id="simulator" class="btn">Start simulator</button>
    </div>
  </div>
  <div id="panelView" class="panel" hidden>
    <div id="formView"></div>
    <fieldset id="logView" class="log" hidden><legend>Contact log</legend><div class="scroll"><table id="log"><thead></thead><tbody></tbody></table></div></fieldset>
  </div>
</div>
<div class="status"><span id="status"></span><span id="elapsed" class="elapsed"></span></div>
<script>
const $ = id => document.getElementById(id);
const frequency = $('frequency');
let lastStatus = '';
let pollTimer = null;

async function send(command, value) {
  try {
    const response = await fetch('/api/command', {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ command, value })
    });
    const result = await response.json();
    if (!result.ok) alert(result.message);
  } catch (error) {
    alert('The Brutus server did not respond: ' + error);
  }
}

function fillSelect(select, options, selected) {
  if (select.options.length !== options.length || options.some((text, i) => select.options[i].text !== text)) {
    select.innerHTML = '';
    options.forEach((text, i) => select.add(new Option(text, i)));
  }
  if (document.activeElement !== select && selected >= 0) select.value = String(selected);
}

function renderTable(table, data, queueable) {
  const head = table.tHead.rows.length ? table.tHead.rows[0] : table.tHead.insertRow();
  const headerText = data.columns.join('|');
  if (head.dataset.columns !== headerText) {
    head.dataset.columns = headerText;
    head.innerHTML = '';
    data.columns.forEach(name => {
      const th = document.createElement('th');
      th.textContent = name;
      head.appendChild(th);
    });
  }

  const body = table.tBodies[0];
  const rowSignature = JSON.stringify(data.rows);
  if (body.dataset.rows === rowSignature) return;
  body.dataset.rows = rowSignature;

  const frag = document.createDocumentFragment();
  for (const row of data.rows) {
    const tr = document.createElement('tr');
    if (queueable && row.key) {
      tr.className = 'queueable';
      tr.dataset.key = row.key;
    }
    if (row.background) tr.style.backgroundColor = row.background;
    for (const text of row.cells) {
      const td = document.createElement('td');
      td.textContent = text;
      tr.appendChild(td);
    }
    frag.appendChild(tr);
  }
  body.replaceChildren(frag);
}

$('callCq').onclick = () => send('callCq');
$('simulator').onclick = () => send('simulator');
$('radio').onclick = () => send('radio');
$('initialSpeed').onchange = e => send('initialSpeed', Number(e.target.value));
$('preset').onchange = e => send('preset', Number(e.target.value));
frequency.onkeydown = e => {
  if (e.key === 'Enter') {
    e.preventDefault();
    send('frequency', frequency.value);
    frequency.blur();
  }
};
$('cq').tBodies[0].ondblclick = e => {
  const tr = e.target.closest('tr');
  if (tr && tr.dataset.key) send('queue', tr.dataset.key);
};

function apply(state) {
  const session = $('session');
  session.textContent = state.session.text;
  session.style.backgroundColor = state.session.background;
  session.style.color = state.session.foreground;

  const callCq = $('callCq');
  callCq.textContent = state.callCq.text;
  callCq.disabled = !state.callCq.enabled;
  callCq.style.backgroundColor = callCq.style.borderColor = state.callCq.background;

  const simulator = $('simulator');
  simulator.textContent = state.simulator.text;
  simulator.disabled = !state.simulator.enabled;
  simulator.classList.toggle('stop', state.simulator.active);

  const radio = $('radio');
  radio.textContent = state.radio.text;
  radio.disabled = !state.radio.enabled;

  fillSelect($('initialSpeed'), state.initialSpeed.options, state.initialSpeed.selected);
  $('initialSpeed').disabled = !state.initialSpeed.enabled;
  fillSelect($('preset'), state.preset.options, state.preset.selected);
  $('preset').disabled = !state.preset.enabled;

  if (document.activeElement !== frequency) frequency.value = state.frequency.text;
  frequency.disabled = !state.frequency.enabled;
  frequency.readOnly = state.frequency.readOnly;

  renderTable($('cq'), state.cq, true);
  renderTable($('qso'), state.qso, false);

  $('elapsed').textContent = state.elapsed || '';
  renderPanels(state);
  if (state.status !== lastStatus) {
    $('status').textContent = state.status;
    lastStatus = state.status;
  }
}

let currentTab = 'Operation';
let builtSignature = '';
const formElements = new Map();

function selectTab(name) {
  currentTab = name;
  builtSignature = '';
  document.querySelectorAll('.tab').forEach(tab => tab.classList.toggle('selected', tab.dataset.tab === name));
  $('operationView').hidden = name !== 'Operation';
  $('panelView').hidden = name === 'Operation';
  if (name === 'Rig') send('openRig');
}

function renderPanels(state) {
  if (currentTab === 'Operation') return;
  const showLog = currentTab === 'Log';
  $('logView').hidden = !showLog;
  $('formView').hidden = showLog;
  if (showLog) {
    renderTable($('log'), state.log, false);
    return;
  }
  const items = state.panels[currentTab.toLowerCase()].items;
  const signature = items.map(i => [i.id, i.kind, i.label, (i.options || []).join(',')].join('~')).join('\n');
  if (signature !== builtSignature) {
    buildForm(items);
    builtSignature = signature;
  }
  updateForm(items);
}

function createControl(item) {
  const wrapper = document.createElement(item.kind === 'checkbox' ? 'label' : 'span');
  let input;
  switch (item.kind) {
    case 'checkbox':
      wrapper.className = 'check';
      input = document.createElement('input');
      input.type = 'checkbox';
      input.onchange = () => send('set', { id: item.id, value: input.checked });
      wrapper.append(input, item.label);
      break;
    case 'choice':
      input = document.createElement('select');
      item.options.forEach((text, index) => input.add(new Option(text, index)));
      input.onchange = () => send('set', { id: item.id, value: Number(input.value) });
      wrapper.appendChild(input);
      break;
    case 'number':
      input = document.createElement('input');
      input.type = 'number';
      if (item.min !== null) input.min = item.min;
      if (item.max !== null) input.max = item.max;
      input.onchange = () => send('set', { id: item.id, value: Number(input.value) });
      wrapper.appendChild(input);
      break;
    case 'button':
      input = document.createElement('button');
      input.className = 'btn';
      input.onclick = () => send('click', { id: item.id });
      wrapper.appendChild(input);
      break;
    case 'label':
      wrapper.className = 'status-note';
      input = wrapper;
      break;
    default:
      input = document.createElement('input');
      input.type = 'text';
      input.onchange = () => send('set', { id: item.id, value: input.value });
      wrapper.appendChild(input);
  }
  return { wrapper, input };
}

function buildForm(items) {
  const form = $('formView');
  form.innerHTML = '';
  formElements.clear();
  let fieldset = null, group = null;
  for (const item of items) {
    if (!fieldset || item.group !== group) {
      fieldset = document.createElement('fieldset');
      fieldset.className = 'form-group';
      const legend = document.createElement('legend');
      legend.textContent = item.group;
      fieldset.appendChild(legend);
      form.appendChild(fieldset);
      group = item.group;
    }
    const entry = createControl(item);
    formElements.set(item.id, entry);
    if (item.kind === 'label') {
      fieldset.appendChild(entry.wrapper);
      continue;
    }
    const row = document.createElement('div');
    row.className = 'form-row';
    if (item.kind !== 'checkbox' && item.kind !== 'button') {
      const caption = document.createElement('span');
      caption.className = 'caption';
      caption.textContent = item.label;
      row.appendChild(caption);
    }
    row.appendChild(entry.wrapper);
    fieldset.appendChild(row);
  }
}

function updateForm(items) {
  for (const item of items) {
    const entry = formElements.get(item.id);
    if (!entry) continue;
    const input = entry.input;
    if (item.kind === 'label') {
      input.textContent = item.label;
      continue;
    }
    input.disabled = !item.enabled;
    if (item.kind === 'button') {
      input.textContent = item.label;
      continue;
    }
    if (item.kind === 'checkbox') {
      input.checked = item.value;
      continue;
    }
    if (document.activeElement === input) continue;
    input.value = item.kind === 'choice' ? String(item.value) : (item.value ?? '');
    if (item.kind !== 'choice') input.readOnly = item.readOnly;
  }
}

async function poll() {
  clearTimeout(pollTimer);
  if (document.hidden) return;

  const controller = new AbortController();
  const timeout = setTimeout(() => controller.abort(), 2000);
  try {
    const response = await fetch('/api/state', { cache: 'no-store', signal: controller.signal });
    apply(await response.json());
  } catch (error) {
    $('status').textContent = 'Lost contact with Brutus. Retrying...';
  } finally {
    clearTimeout(timeout);
    if (!document.hidden) pollTimer = setTimeout(poll, 500);
  }
}

document.addEventListener('visibilitychange', () => {
  if (!document.hidden) poll();
});

// 'mjpeg' shows the server-rendered control (axis, trace, markers). 'websocket' draws raw rows as they arrive; it has no axis or trace yet.
const WATERFALL_TRANSPORT = 'mjpeg';

function startWaterfall() {
  if (WATERFALL_TRANSPORT === 'websocket') {
    startWaterfallSocket();
    return;
  }
  const image = $('waterfall');
  image.onerror = () => setTimeout(() => { image.src = '/api/waterfall.mjpeg?t=' + Date.now(); }, 2000);
  image.src = '/api/waterfall.mjpeg';
}

function startWaterfallSocket() {
  const canvas = $('waterfallCanvas');
  const context = canvas.getContext('2d');
  const rows = 100;
  canvas.height = rows;
  $('waterfall').hidden = true;
  canvas.hidden = false;

  let frameBuffer = null;
  const scheme = location.protocol === 'https:' ? 'wss://' : 'ws://';
  const socket = new WebSocket(scheme + location.host + '/api/waterfall.ws');
  socket.binaryType = 'arraybuffer';

  socket.onmessage = event => {
    const view = new DataView(event.data);
    const received = view.getInt32(8, true);
    const count = Math.min(received, rows);
    if (count === 0) return;

    const bins = view.getInt32(12, true);
    if (canvas.width !== bins) canvas.width = bins;

    if (!frameBuffer || frameBuffer.width !== bins || frameBuffer.height !== count) {
      frameBuffer = context.createImageData(bins, count);
    }

    const pixels = new Uint8Array(event.data, 16);
    context.drawImage(canvas, 0, 0, bins, rows - count, 0, count, bins, rows - count);

    const data = frameBuffer.data;
    for (let y = 0; y < count; y++) {
      const source = (received - 1 - y) * bins * 3;
      for (let x = 0; x < bins; x++) {
        const s = source + x * 3, d = (y * bins + x) * 4;
        data[d] = pixels[s];
        data[d + 1] = pixels[s + 1];
        data[d + 2] = pixels[s + 2];
        data[d + 3] = 255;
      }
    }
    context.putImageData(frameBuffer, 0, 0);
  };
  socket.onclose = () => setTimeout(startWaterfallSocket, 2000);
}

document.querySelectorAll('.tab').forEach(tab => tab.onclick = () => selectTab(tab.dataset.tab));
poll();
startWaterfall();
</script>
</body>
</html>
)HTML";
}

