/* Preview-only interactions for docs/web-redesign-v3/preview.html. */

const inventory = [
  { slot: 'A01', name: '10kΩ 电阻', short: '10kΩ', model: 'RES-10K-0603', package: '0603', quantity: 75, min: 20, led: 0 },
  { slot: 'A02', name: '100kΩ 电阻', short: '100kΩ', model: 'RES-100K-0603', package: '0603', quantity: 100, min: 20, led: 1 },
  { slot: 'A03', name: '1kΩ 电阻', short: '1kΩ', model: 'RES-1K-0603', package: '0603', quantity: 48, min: 20, led: 2 },
  { slot: 'C05', name: '100nF 电容', short: '100nF', model: 'CAP-100N-0603', package: '0603', quantity: 86, min: 20, led: 20 },
  { slot: 'C06', name: '1uF 电容', short: '1uF', model: 'CAP-1U-0603', package: '0603', quantity: 40, min: 20, led: 21 },
  { slot: 'C08', name: '22uF 电容', short: '22uF', model: 'CAP-22U-0805', package: '0805', quantity: 23, min: 10, led: 23 },
  { slot: 'D01', name: 'AO3400A', short: 'AO3400A', model: 'AO3400A · N-MOS', package: 'SOT-23', quantity: 32, min: 10, led: 24 },
  { slot: 'D03', name: 'BSS138', short: 'BSS138', model: 'BSS138 · N-MOS', package: 'SOT-23', quantity: 18, min: 10, led: 26 },
  { slot: 'D07', name: 'USBLC6-2SC6', short: 'USBLC6', model: 'USBLC6-2SC6 · ESD', package: 'SOT-23-6', quantity: 8, min: 5, led: 30 },
  { slot: 'E01', name: 'SN74LVC1G00DBVR', short: 'LVC1G00', model: 'SN74LVC1G00DBVR', package: 'SOT-23-5', quantity: 10, min: 5, led: 32 },
  { slot: 'F06', name: 'ES8388', short: 'ES8388', model: 'ES8388 · 音频 Codec', package: 'QFN', quantity: 4, min: 5, led: 37 },
  { slot: 'G01', name: 'TP4056', short: 'TP4056', model: 'TP4056 · 充电管理', package: 'SOP-8', quantity: 2, min: 5, led: 48 }
];

const $ = (sel, root = document) => root.querySelector(sel);
const $$ = (sel, root = document) => [...root.querySelectorAll(sel)];
const esc = value => String(value ?? '').replace(/[&<>"']/g, ch => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[ch]));

function toast(message) {
  const el = $('#toast');
  el.textContent = message;
  el.classList.add('is-show');
  clearTimeout(window.__toastTimer);
  window.__toastTimer = setTimeout(() => el.classList.remove('is-show'), 2600);
}

/* ───────────── navigation ───────────── */
function go(view) {
  if (!['assistant', 'inventory', 'settings'].includes(view)) view = 'assistant';
  for (const section of $$('.view')) section.classList.toggle('is-active', section.id === `view-${view}`);
  for (const button of $$('.nav-item')) button.classList.toggle('is-active', button.dataset.go === view);
  for (const button of $$('.mobile-tabs button')) button.classList.toggle('is-active', button.dataset.go === view);
  try { history.replaceState(null, '', `#${view}`); } catch (_) { /* file:// preview may block this */ }
  window.scrollTo({ top: 0, behavior: 'auto' });
}
for (const el of $$('[data-go]')) {
  el.addEventListener('click', event => {
    event.preventDefault();
    go(el.dataset.go);
  });
}

/* ───────────── 56-cell map ───────────── */
let selectedSlot = 'A01';
function itemForSlot(slot) { return inventory.find(item => item.slot === slot); }

function renderMiniGrid() {
  const grid = $('#miniGrid');
  if (!grid) return;
  const letters = 'ABCDEFG';
  let html = '';
  for (const letter of letters) {
    for (let col = 1; col <= 8; col++) {
      const slot = `${letter}${String(col).padStart(2, '0')}`;
      const item = itemForSlot(slot);
      const low = item && item.quantity < item.min;
      const classes = ['grid-cell'];
      if (!item) classes.push('blank');
      if (item) classes.push('used');
      if (low) classes.push('low');
      if (slot === selectedSlot && item) classes.push('now');
      html += `<div class="${classes.join(' ')}" title="${slot}${item ? ` · ${esc(item.name)}` : ' · 空位'}">${slot}</div>`;
    }
  }
  grid.innerHTML = html;
}

/* ───────────── local inventory ───────────── */
let filterMode = 'all';
function inventorySummary() {
  const units = inventory.reduce((n, item) => n + item.quantity, 0);
  const low = inventory.filter(item => item.quantity < item.min).length;
  return { kinds: inventory.length, units, low };
}

function renderCabinet(shown, filtering) {
  const grid = $('#cabinetGrid');
  if (!grid) return;
  const matches = new Set(shown.map(item => item.slot));
  const letters = 'ABCDEFG';
  let filled = 0;
  let html = '';
  for (const letter of letters) {
    for (let col = 1; col <= 8; col++) {
      const slot = `${letter}${String(col).padStart(2, '0')}`;
      const item = itemForSlot(slot);
      if (item) filled++;
      const classes = ['cabinet-cell', item ? 'is-filled' : 'is-empty'];
      if (item && item.quantity < item.min) classes.push('is-low');
      if (item && filtering && matches.has(slot)) classes.push('is-match');
      if (item && selectedSlot === slot) classes.push('is-selected');
      if (item && filtering && !matches.has(slot) && selectedSlot !== slot) classes.push('is-dim');
      if (item && (item.name.length > 11 || item.short.length > 5)) classes.push('cab-long');
      const title = `${slot} · ${item ? item.name : '空位'}`;
      const name = item
        ? `<span class="cab-name-full">${esc(item.name)}</span><span class="cab-name-short">${esc(item.short)}</span>`
        : '空位';
      html += `<div class="${classes.join(' ')}" role="listitem" title="${esc(title)}" data-cab-slot="${item ? slot : ''}">` +
        `<div class="cab-cell-top"><span class="cab-code">${slot}</span>` +
        (item ? `<span class="cab-qty">${esc(item.quantity)}件</span>` : '') +
        `</div><div class="cab-name">${name}</div></div>`;
    }
  }
  grid.innerHTML = html;
  const empty = 56 - filled;
  $('#cabinetSummary').textContent = filtering
    ? `匹配 ${matches.size} 格 · ${filled} 格有物料 / ${empty} 格空位`
    : `${filled} 格有物料 · ${empty} 格空位`;
}

function renderInventory() {
  const grid = $('#inventoryGrid');
  if (!grid) return;
  const query = ($('#inventorySearch')?.value || '').trim().toLowerCase();
  const terms = query ? query.split(/\s+/).filter(Boolean) : [];
  const shown = inventory.filter(item => {
    if (filterMode === 'low' && item.quantity >= item.min) return false;
    const hay = [item.name, item.model, item.package, item.slot].join(' ').toLowerCase();
    return terms.every(term => hay.includes(term));
  });
  grid.innerHTML = shown.map(item => {
    const low = item.quantity < item.min;
    const selected = item.slot === selectedSlot;
    return `<article class="stock-card">` +
      `<div class="stock-top"><span class="slot-chip${selected ? ' selected' : ''}">${esc(item.slot)}</span>` +
      `<span class="health-chip${low ? ' warn' : ''}">${low ? '低于最低' : '库存正常'}</span></div>` +
      `<h3>${esc(item.name)}</h3><p class="stock-desc">${esc(item.model)} · ${esc(item.package)}</p>` +
      `<div class="stock-bottom"><div><div class="stock-amount"><strong>${esc(item.quantity)}</strong><small>件</small></div>` +
      `<span class="stock-min">最低 ${esc(item.min)} 件 · LED #${esc(item.led)}</span></div>` +
      `<button class="locate-btn" type="button" data-locate="${esc(item.slot)}">定位 <svg class="icon"><use href="#i-arrow"/></svg></button></div></article>`;
  }).join('');

  const summary = inventorySummary();
  renderCabinet(shown, terms.length > 0 || filterMode !== 'all');
  $('#resultCount').textContent = shown.length === inventory.length
    ? `本地库存 ${summary.kinds} 种 · ${summary.units} 件`
    : `匹配 ${shown.length} 种 · 共 ${summary.kinds} 种 / ${summary.units} 件`;
  $('#emptyState').hidden = shown.length !== 0;
  grid.hidden = shown.length === 0;

  // Keep numbers in the static chrome in sync with the preview data.
  const chips = $$('.head-chip');
  for (const chip of chips) {
    if (chip.textContent.includes('种 ·')) chip.textContent = `${summary.kinds} 种 · ${summary.units} 件`;
  }
  const lowCount = $$('.filter-btn[data-filter="low"] span');
  lowCount.forEach(x => x.textContent = String(summary.low));
  const pulse = $$('.pulse-stats > div');
  if (pulse.length === 3) {
    pulse[0].querySelector('strong').textContent = summary.kinds;
    pulse[1].querySelector('strong').textContent = summary.units;
    pulse[2].querySelector('strong').textContent = summary.low;
  }
}

if ($('#inventorySearch')) {
  $('#inventorySearch').addEventListener('input', () => {
    selectedSlot = null;
    renderInventory();
  });
  $('#cabinetGrid').addEventListener('click', event => {
    const cell = event.target.closest('[data-cab-slot]');
    if (!cell || !cell.dataset.cabSlot) return;
    const item = itemForSlot(cell.dataset.cabSlot);
    if (!item) return;
    selectedSlot = item.slot;
    renderInventory();
    toast(`已定位 ${item.name} · ${item.slot}（设计预览）`);
  });
  $('#inventoryGrid').addEventListener('click', event => {
    const button = event.target.closest('[data-locate]');
    if (!button) return;
    const item = itemForSlot(button.dataset.locate);
    if (!item) return;
    selectedSlot = item.slot;
    renderInventory();
    renderMiniGrid();
    toast(`已定位 ${item.name} · ${item.slot}（设计预览）`);
  });
  for (const button of $$('.filter-btn')) {
    button.addEventListener('click', () => {
      filterMode = button.dataset.filter;
      selectedSlot = null;
      for (const b of $$('.filter-btn')) b.classList.toggle('is-active', b === button);
      renderInventory();
    });
  }
  $('#resetSearch').addEventListener('click', () => {
    $('#inventorySearch').value = '';
    filterMode = 'all';
    selectedSlot = null;
    for (const b of $$('.filter-btn')) b.classList.toggle('is-active', b.dataset.filter === 'all');
    renderInventory();
  });
  document.addEventListener('keydown', event => {
    if ((event.metaKey || event.ctrlKey) && event.key.toLowerCase() === 'k') {
      event.preventDefault();
      go('inventory');
      $('#inventorySearch').focus();
    }
  });
}

/* ───────────── assistant preview ───────────── */
const chatBody = $('#chatBody');
const composerInput = $('#composerInput');

function escapeBubbleText(text) {
  return esc(text).replace(/\*\*(.*?)\*\*/g, '<strong>$1</strong>').replace(/\n/g, '<br>');
}

function appendBotReply(text) {
  const row = document.createElement('div');
  row.className = 'bot-row';
  row.innerHTML = `<span class="tiny-avatar">B</span><div class="bot-content"><div class="bot-bubble">${escapeBubbleText(text)}</div></div>`;
  chatBody.appendChild(row);
  chatBody.scrollTop = chatBody.scrollHeight;
}

function appendUserMessage(text) {
  const bubble = document.createElement('div');
  bubble.className = 'msg user';
  bubble.textContent = text;
  chatBody.appendChild(bubble);
  chatBody.scrollTop = chatBody.scrollHeight;
}

function previewAssistantReply(text) {
  const t = text.toLowerCase();
  if (t.includes('低库存')) {
    const low = inventory.filter(item => item.quantity < item.min);
    return `目前有 ${low.length} 种低库存：` + low.map(item => `${item.name} 剩 ${item.quantity} 件，在 ${item.slot}`).join('；') + '。';
  }
  if (t.includes('ao3400a') && t.includes('50')) {
    const item = inventory.find(x => x.name === 'AO3400A');
    item.quantity += 50;
    return `已记入库：AO3400A +50 颗，现在共 ${item.quantity} 颗，放在 D01。`;
  }
  if (t.includes('用了') && t.includes('100nf')) {
    const item = inventory.find(x => x.name === '100nF 电容');
    item.quantity = Math.max(0, item.quantity - 3);
    return `已记领用：100nF 电容 -3 颗，C05 现在剩 ${item.quantity} 颗。`;
  }
  if (t.includes('10k')) {
    return '10kΩ 电阻在 A01，还有 75 件。屏幕和灯带会指向这一格。';
  }
  return '这是交互预览。接入设备后，这一句会由 BOX 助手理解，并由 ESP32 本地校验库存。';
}

function sendPreview(text) {
  if (!chatBody || !text.trim()) return;
  const message = text.trim();
  appendUserMessage(message);
  composerInput.value = '';
  const row = document.createElement('div');
  row.className = 'bot-row';
  row.innerHTML = `<span class="tiny-avatar">B</span><div class="bot-content"><div class="bot-bubble">…</div></div>`;
  chatBody.appendChild(row);
  chatBody.scrollTop = chatBody.scrollHeight;
  requestAnimationFrame(() => {
    const response = previewAssistantReply(message);
    row.querySelector('.bot-bubble').innerHTML = escapeBubbleText(response);
    renderInventory();
    renderMiniGrid();
    chatBody.scrollTop = chatBody.scrollHeight;
    composerInput.focus();
  });
}

if ($('#composer')) {
  $('#composer').addEventListener('submit', event => {
    event.preventDefault();
    sendPreview(composerInput.value);
  });
  for (const chip of $$('[data-fill]')) {
    chip.addEventListener('click', () => {
      composerInput.value = chip.dataset.fill;
      composerInput.focus();
      composerInput.setSelectionRange(composerInput.value.length, composerInput.value.length);
    });
  }
}

/* ───────────── settings preview ───────────── */
if ($('#modelForm')) {
  $('#modelForm').addEventListener('submit', event => {
    event.preventDefault();
    toast('设计预览：这里会保存模型配置并立即生效');
  });
  $('#testModel').addEventListener('click', () => {
    toast('设计预览：这里会向当前模型发送一次轻量连接测试');
  });
  $('.btn-orange').addEventListener('click', () => {
    toast('设计预览：这里会保留 Wi‑Fi 列表并进入配网');
  });
  $('.eye').addEventListener('click', () => {
    const key = $('#previewKey');
    key.type = key.type === 'password' ? 'text' : 'password';
  });
}

/* ───────────── boot ───────────── */
renderInventory();
renderMiniGrid();
go(location.hash.slice(1) || 'assistant');
