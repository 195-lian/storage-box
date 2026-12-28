/* BOX/56 embedded admin UI. All inventory writes are validated by the ESP32. */

const $ = (sel, root = document) => root.querySelector(sel);
const $$ = (sel, root = document) => [...root.querySelectorAll(sel)];
const esc = value => String(value ?? '').replace(/[&<>"']/g, ch => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[ch]));

const CHAT_KEY = 'boxAssistantHistoryV1';
const SLOT_RE = /^([A-Ga-g])0?([1-8])$/;
const SLOT_LETTERS = 'ABCDEFG';
let inventoryItems = [];
let filterMode = 'all';
let locatedSlot = null;
let chatHistory = [];
let chatBusy = false;
let savedKeySet = false;

/* ───────────────────────── small UI helpers ───────────────────────── */

let toastTimer = 0;
function toast(message, isError = false) {
  const el = $('#toast');
  if (!el) return;
  el.textContent = message;
  el.classList.toggle('is-error', isError);
  el.classList.add('is-show');
  clearTimeout(toastTimer);
  toastTimer = setTimeout(() => el.classList.remove('is-show'), 2800);
}

function setMessage(el, text, kind = '') {
  if (!el) return;
  el.textContent = text || '';
  el.classList.remove('is-ok', 'is-error', 'is-neutral');
  if (kind) el.classList.add(`is-${kind}`);
}

function normalizeSlot(slot) {
  const m = SLOT_RE.exec(String(slot ?? '').trim());
  if (!m) return null;
  return m[1].toUpperCase() + String(Number(m[2])).padStart(2, '0');
}

function slotKey(slot) {
  return normalizeSlot(slot) || String(slot ?? '').trim();
}

function compactName(name) {
  let s = String(name ?? '').replace(/\s+/g, '');
  s = s.replace(/(电阻|电容)$/, '');
  if (s.length <= 7) return s;
  return s.slice(0, 7).replace(/[-_/]+$/, '');
}

function adaptInventory(rawItems) {
  return (Array.isArray(rawItems) ? rawItems : []).map(item => {
    const led = Number(item.led_index);
    return {
      id: String(item.id ?? ''),
      name: String(item.name ?? ''),
      model: String(item.model ?? ''),
      package: String(item.package ?? ''),
      value: String(item.value ?? ''),
      slot: String(item.slot ?? ''),
      quantity: Number(item.quantity) || 0,
      min: Number(item.min_quantity) || 0,
      led: Number.isFinite(led) ? led : -1,
      short: compactName(item.name)
    };
  });
}

function cabinetItem(slot) {
  return inventoryItems.find(item => normalizeSlot(item.slot) === slot) || null;
}

function inventorySummary() {
  const units = inventoryItems.reduce((sum, item) => sum + item.quantity, 0);
  const low = inventoryItems.filter(item => item.quantity < item.min).length;
  return { kinds: inventoryItems.length, units, low };
}

function healthLabel(item) {
  if (item.quantity === 0) return { text: '库存为 0', warn: true };
  if (item.quantity < item.min) return { text: '低于最低', warn: true };
  return { text: '库存正常', warn: false };
}

function slotPosition(slot) {
  const n = normalizeSlot(slot);
  return n ? `${n[0]} 行 · 第 ${n.slice(1)} 格` : '自定义格位';
}

/* ───────────────────────── navigation ───────────────────────── */

function go(view) {
  if (!['assistant', 'inventory', 'settings'].includes(view)) view = 'assistant';
  for (const section of $$('.view')) section.classList.toggle('is-active', section.id === `view-${view}`);
  for (const button of $$('.nav-item')) button.classList.toggle('is-active', button.dataset.go === view);
  for (const button of $$('.mobile-tabs button')) button.classList.toggle('is-active', button.dataset.go === view);
  try { history.replaceState(null, '', `#${view}`); } catch (_) { /* embedded/file preview contexts may restrict it */ }
  window.scrollTo({ top: 0, behavior: 'auto' });
}

for (const el of $$('[data-go]')) {
  el.addEventListener('click', event => {
    event.preventDefault();
    go(el.dataset.go);
  });
}

/* ───────────────────────── 56-cell cabinet ───────────────────────── */

function renderMiniGrid() {
  const grid = $('#miniGrid');
  if (!grid) return;
  let html = '';
  for (const row of SLOT_LETTERS) {
    for (let col = 1; col <= 8; col++) {
      const slot = `${row}${String(col).padStart(2, '0')}`;
      const item = cabinetItem(slot);
      const low = item && item.quantity < item.min;
      const classes = ['grid-cell'];
      if (item) classes.push('used'); else classes.push('blank');
      if (low) classes.push('low');
      if (item && locatedSlot === slot) classes.push('now');
      const label = item ? `${slot} · ${item.name}` : `${slot} · 空位`;
      html += `<div class="${classes.join(' ')}" title="${esc(label)}" aria-label="${esc(label)}">${slot}</div>`;
    }
  }
  grid.innerHTML = html;
}

function renderCabinet(shown, filtering) {
  const grid = $('#cabinetGrid');
  if (!grid) return;
  const matches = new Set(shown.map(item => normalizeSlot(item.slot)).filter(Boolean));
  let filled = 0;
  let html = '';
  let matchedSlots = 0;
  for (const row of SLOT_LETTERS) {
    for (let col = 1; col <= 8; col++) {
      const slot = `${row}${String(col).padStart(2, '0')}`;
      const item = cabinetItem(slot);
      if (item) filled++;
      const classes = ['cabinet-cell', item ? 'is-filled' : 'is-empty'];
      if (item && item.quantity < item.min) classes.push('is-low');
      const isMatch = !!(item && filtering && matches.has(slot));
      if (isMatch) { classes.push('is-match'); matchedSlots++; }
      if (item && locatedSlot === slot) classes.push('is-selected');
      if (item && filtering && !isMatch && locatedSlot !== slot) classes.push('is-dim');
      if (item && (item.name.length > 11 || item.short.length > 5)) classes.push('cab-long');
      const title = `${slot} · ${item ? item.name : '空位'}`;
      const name = item
        ? `<span class="cab-name-full">${esc(item.name)}</span><span class="cab-name-short">${esc(item.short)}</span>`
        : '空位';
      html += `<div class="${classes.join(' ')}" role="listitem" title="${esc(title)}" aria-label="${esc(title)}" data-cab-slot="${item ? slot : ''}">` +
        `<div class="cab-cell-top"><span class="cab-code">${slot}</span>` +
        (item ? `<span class="cab-qty">${esc(item.quantity)}件</span>` : '') +
        `</div><div class="cab-name">${name}</div></div>`;
    }
  }
  grid.innerHTML = html;
  const empty = 56 - filled;
  const mappedKinds = new Set(inventoryItems.map(item => normalizeSlot(item.slot)).filter(Boolean)).size;
  const unmapped = inventoryItems.length - mappedKinds;
  let text = filtering
    ? `匹配 ${matchedSlots} 格 · ${filled} 格有物料 / ${empty} 格空位`
    : `${filled} 格有物料 · ${empty} 格空位`;
  if (unmapped > 0) text += ` · 另有 ${unmapped} 项自定义格位`;
  $('#cabinetSummary').textContent = text;
}

/* ───────────────────────── local inventory view ───────────────────────── */

function renderInventory() {
  const grid = $('#inventoryGrid');
  if (!grid) return;
  const query = ($('#inventorySearch')?.value || '').trim().toLowerCase();
  const terms = query ? query.split(/\s+/).filter(Boolean) : [];
  const shown = inventoryItems.filter(item => {
    if (filterMode === 'low' && item.quantity >= item.min) return false;
    const hay = [item.id, item.name, item.model, item.package, item.value, item.slot, normalizeSlot(item.slot) || ''].join(' ').toLowerCase();
    return terms.every(term => hay.includes(term));
  });
  grid.innerHTML = shown.map(item => {
    const health = healthLabel(item);
    const selected = slotKey(item.slot) === locatedSlot;
    const slot = item.slot || '—';
    const title = item.name || item.model || '未命名物料';
    return `<article class="stock-card">` +
      `<div class="stock-top"><span class="slot-chip${selected ? ' selected' : ''}">${esc(slot)}</span>` +
      `<span class="health-chip${health.warn ? ' warn' : ''}">${health.text}</span></div>` +
      `<h3>${esc(title)}</h3><p class="stock-desc">${esc(item.model || '—')} · ${esc(item.package || '—')}</p>` +
      `<div class="stock-bottom"><div><div class="stock-amount"><strong>${esc(item.quantity)}</strong><small>件</small></div>` +
      `<span class="stock-min">最低 ${esc(item.min)} 件 · LED ${item.led >= 0 ? '#' + esc(item.led) : '未分配'}</span></div>` +
      `<button class="locate-btn" type="button" data-locate-id="${esc(item.id)}">定位 <svg class="icon"><use href="#i-arrow"/></svg></button></div></article>`;
  }).join('');

  const summary = inventorySummary();
  const filtering = terms.length > 0 || filterMode !== 'all';
  renderCabinet(shown, filtering);
  renderMiniGrid();
  $('#resultCount').textContent = shown.length === inventoryItems.length
    ? `本地库存 ${summary.kinds} 种 · ${summary.units} 件`
    : `匹配 ${shown.length} 种 · 共 ${summary.kinds} 种 / ${summary.units} 件`;
  const emptyEl = $('#emptyState');
  emptyEl.hidden = shown.length !== 0;
  grid.hidden = shown.length === 0;
  const emptyText = $('#emptyText');
  if (emptyText) emptyText.textContent = inventoryItems.length === 0 ? '设备里还没有物料。' : '没有找到匹配的物料。';
  $('#inventoryTotalChip').textContent = inventoryItems.length === 0 ? '暂无物料' : `${summary.kinds} 种 · ${summary.units} 件`;
  $('#filterAllCount').textContent = String(summary.kinds);
  $('#filterLowCount').textContent = String(summary.low);
  $('#statKinds').textContent = String(summary.kinds);
  $('#statUnits').textContent = String(summary.units);
  $('#statLow').textContent = String(summary.low);
}

function setLocateStatus(text, isError = false) {
  const el = $('#locateStatus');
  if (!el) return;
  if (!text) { el.hidden = true; el.textContent = ''; return; }
  el.hidden = false;
  el.classList.toggle('is-error', !!isError);
  el.textContent = text;
}

function locatedResultText(item, d) {
  const name = item?.model || item?.name || '物料';
  const slot = item?.slot || '—';
  if (d.led_applied) return `已定位 ${name} · 格位 ${slot}。设备屏幕已显示，灯带绿光已点亮。`;
  if (d.led_index < 0) return `已定位 ${name} · 格位 ${slot}。设备屏幕已显示，但该物料尚未分配灯带像素。`;
  return `已定位 ${name} · 格位 ${slot}。设备屏幕已显示，但灯带命令异常：${d.led_error || '未知错误'}。`;
}

async function locateItem(item, button = null) {
  if (!item || !item.id) return;
  if (button) button.disabled = true;
  try {
    const res = await fetch('/api/locate', {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ id: item.id })
    });
    let d;
    try { d = await res.json(); } catch (_) { throw new Error('设备返回无法解析的响应（HTTP ' + res.status + '）'); }
    if (!res.ok || !d.success) throw new Error(d.error || `定位失败（HTTP ${res.status}）`);
    locatedSlot = slotKey(item.slot);
    renderInventory();
    const text = locatedResultText(item, d);
    setLocateStatus(text, !d.led_applied);
    toast(text, !d.led_applied);
  } catch (e) {
    const text = '定位失败：' + (e.message || e);
    setLocateStatus(text, true);
    toast(text, true);
  } finally {
    if (button) button.disabled = false;
  }
}

function bindLocalFind() {
  const search = $('#inventorySearch');
  if (!search) return;
  search.addEventListener('input', () => {
    locatedSlot = null;
    setLocateStatus('');
    renderInventory();
  });
  $('#inventoryGrid').addEventListener('click', event => {
    const button = event.target.closest('[data-locate-id]');
    if (!button) return;
    const item = inventoryItems.find(x => x.id === button.dataset.locateId);
    locateItem(item, button);
  });
  $('#cabinetGrid').addEventListener('click', event => {
    const cell = event.target.closest('[data-cab-slot]');
    if (!cell || !cell.dataset.cabSlot) return;
    const item = cabinetItem(cell.dataset.cabSlot);
    if (item) locateItem(item);
  });
  for (const button of $$('.filter-btn')) {
    button.addEventListener('click', () => {
      filterMode = button.dataset.filter;
      locatedSlot = null;
      setLocateStatus('');
      for (const b of $$('.filter-btn')) b.classList.toggle('is-active', b === button);
      renderInventory();
    });
  }
  $('#resetSearch').addEventListener('click', () => {
    search.value = '';
    filterMode = 'all';
    locatedSlot = null;
    setLocateStatus('');
    for (const b of $$('.filter-btn')) b.classList.toggle('is-active', b.dataset.filter === 'all');
    renderInventory();
    search.focus();
  });
  document.addEventListener('keydown', event => {
    if ((event.metaKey || event.ctrlKey) && event.key.toLowerCase() === 'k') {
      event.preventDefault();
      go('inventory');
      search.focus();
    }
  });
}

/* ───────────────────────── AI assistant conversation ───────────────────────── */

function loadHistory() {
  try {
    const raw = localStorage.getItem(CHAT_KEY);
    const data = raw ? JSON.parse(raw) : [];
    chatHistory = Array.isArray(data)
      ? data.filter(m => m && (m.role === 'user' || m.role === 'assistant') && typeof m.content === 'string').slice(-20)
      : [];
  } catch (_) { chatHistory = []; }
}

function saveHistory() {
  try { localStorage.setItem(CHAT_KEY, JSON.stringify(chatHistory)); } catch (_) {}
}

function appendHistory(role, text) {
  chatHistory.push({ role, content: text });
  if (chatHistory.length > 20) chatHistory = chatHistory.slice(-20);
  saveHistory();
}

function addBubble(role, text, remember = true) {
  if (!chatBody) return null;
  let bubble;
  let content = null;
  if (role === 'user') {
    bubble = document.createElement('div');
    bubble.className = 'msg user';
    bubble.textContent = text;
    chatBody.appendChild(bubble);
  } else {
    const row = document.createElement('div');
    row.className = 'bot-row';
    const avatar = document.createElement('span');
    avatar.className = 'tiny-avatar';
    avatar.textContent = 'B';
    content = document.createElement('div');
    content.className = 'bot-content';
    bubble = document.createElement('div');
    bubble.className = 'bot-bubble' + (role === 'local' ? ' is-local' : '');
    bubble.textContent = text;
    content.appendChild(bubble);
    row.appendChild(avatar);
    row.appendChild(content);
    chatBody.appendChild(row);
  }
  if (remember && role !== 'local') appendHistory(role, text);
  chatBody.scrollTop = chatBody.scrollHeight;
  return { bubble, content };
}

function renderQuickExamples() {
  const holder = $('#quickExamples');
  if (!holder) return;
  const first = inventoryItems[0];
  const prompts = [];
  if (first) {
    const label = first.model || first.name || 'STM32F103C8T6';
    prompts.push(`帮我找 ${label}`);
    prompts.push(`新到 5 颗 ${label}，放在 ${first.slot || 'A01'}`);
    prompts.push(`用了 2 颗 ${label}`);
  } else {
    prompts.push('帮我找 STM32F103C8T6', '新到 5 颗 STM32F103C8T6，放在 A1', '用了 2 颗 STM32F103C8T6');
  }
  prompts.push('列出低库存物料');
  holder.replaceChildren(...prompts.map(text => {
    const button = document.createElement('button');
    button.type = 'button';
    button.dataset.fill = text;
    button.textContent = text;
    return button;
  }));
}

function mountConversation() {
  loadHistory();
  chatBody.replaceChildren();
  const welcome = addBubble('assistant', '下午好，我是 BOX 助手。\n直接告诉我要找什么，或者报一句入库、领用。', false);
  if (welcome) {
    const quick = document.createElement('div');
    quick.className = 'quick-list';
    quick.id = 'quickExamples';
    welcome.content.appendChild(quick);
    renderQuickExamples();
  }
  for (const message of chatHistory) addBubble(message.role, message.content, false);
  chatBody.scrollTop = chatBody.scrollHeight;
}

function otherMatchesHtml(matches) {
  if (!Array.isArray(matches) || matches.length <= 1) return '';
  const names = matches.slice(1).map(x => `${esc(x.model || x.name || '?')}${x.slot ? `（${esc(x.slot)}）` : ''}`).join('、');
  return `<div class="other-matches">其他候选：${names}</div>`;
}

function makeFindCard(matches, d) {
  if (!Array.isArray(matches) || !matches.length) return null;
  const p = matches[0];
  const ledIndex = Number.isFinite(Number(p.led_index)) ? Number(p.led_index) : Number(d.led_index);
  const ledApplied = !!d.led_applied;
  const ledMissing = !ledApplied && !(ledIndex >= 0);
  const warn = !ledApplied;
  let ledLine = '设备屏幕已显示 <span>·</span> 灯带命令已发送';
  if (ledApplied) ledLine = '设备屏幕已显示 <span>·</span> 灯带绿光已点亮';
  else if (ledMissing) ledLine = '设备屏幕已显示 <span>·</span> 该格尚未分配灯带像素';
  else ledLine = `设备屏幕已显示 <span>·</span> 灯带命令异常：${esc(d.led_error || '未知错误')}`;
  const card = document.createElement('div');
  card.className = 'find-card';
  card.innerHTML =
    `<div class="slot-tile"><span class="slot-cap">格位</span><strong class="slot-code">${esc(p.slot || '—')}</strong><span class="slot-pos">${esc(slotPosition(p.slot))}</span></div>` +
    `<div class="find-info"><div class="find-top"><div><h3>${esc(p.name || p.model || '未命名物料')}</h3>` +
    `<div class="find-sub">${esc(p.model || '—')} <span>·</span> ${esc(p.package || '—')}</div></div>` +
    `<span class="found-badge${warn ? ' is-warn' : ''}"><i></i>${warn ? '屏幕已显示' : '已定位'}</span></div>` +
    `<div class="stat-row"><div class="stat-box"><span>库存</span><strong>${esc(p.quantity)}<small> 件</small></strong></div>` +
    `<div class="stat-box"><span>最低</span><strong>${esc(p.min_quantity)}<small> 件</small></strong></div>` +
    `<div class="stat-box"><span>LED</span><strong>${ledIndex >= 0 ? '#' + esc(ledIndex) : '—'}</strong></div></div>` +
    `<div class="locate-line${warn ? ' is-warn' : ''}"><i></i>${ledLine}</div>` +
    otherMatchesHtml(matches) +
    `</div>`;
  return card;
}

function addFallbackLink(content) {
  const link = document.createElement('button');
  link.type = 'button';
  link.className = 'fallback-link';
  link.innerHTML = '去本地找料 <svg class="icon"><use href="#i-arrow"/></svg>';
  link.addEventListener('click', () => {
    go('inventory');
    $('#inventorySearch').focus();
  });
  content.appendChild(link);
}

async function sendAssistant(inputText) {
  const message = String(inputText ?? composerInput.value).trim();
  if (!message || chatBusy) return;
  chatBusy = true;
  chatSend.disabled = true;
  composerInput.value = '';
  const history = chatHistory.slice(-8).map(m => ({ role: m.role, content: m.content }));
  addBubble('user', message);
  const pending = addBubble('assistant', 'AI 正在思考…', false);
  const { bubble, content } = pending;
  try {
    const res = await fetch('/api/assistant', {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ message, history })
    });
    let d;
    try { d = await res.json(); } catch (_) { throw new Error('设备返回无法解析的响应（HTTP ' + res.status + '）'); }
    if (!d.reply && !d.error) throw new Error('AI 返回空响应');
    const finalText = d.reply || d.error;
    bubble.textContent = finalText;
    if (d.success) {
      appendHistory('assistant', finalText);
      if (d.action === 'find' && d.matches && d.matches.length) {
        locatedSlot = slotKey(d.matches[0].slot);
        const card = makeFindCard(d.matches, d);
        if (card) content.appendChild(card);
        renderInventory();
      }
      if (d.requires_confirmation && d.pending_delete_id) {
        bubble.classList.add('is-pending');
        const actions = document.createElement('div');
        actions.className = 'chat-actions';
        const confirm = document.createElement('button');
        confirm.type = 'button'; confirm.className = 'confirm-delete'; confirm.textContent = '确认删除';
        const cancel = document.createElement('button');
        cancel.type = 'button'; cancel.className = 'cancel'; cancel.textContent = '取消';
        confirm.addEventListener('click', async () => {
          confirm.disabled = true; cancel.disabled = true;
          try {
            const r = await fetch('/api/assistant/confirm-delete', {
              method: 'POST', headers: { 'Content-Type': 'application/json' },
              body: JSON.stringify({ id: d.pending_delete_id })
            });
            let x;
            try { x = await r.json(); } catch (_) { throw new Error('设备返回无法解析的响应（HTTP ' + r.status + '）'); }
            if (!r.ok || !x.success) throw new Error(x.error || '删除失败');
            bubble.classList.remove('is-pending');
            actions.remove();
            addBubble('assistant', x.reply || '已删除。');
            await loadInventory(true);
          } catch (e) {
            confirm.disabled = false; cancel.disabled = false;
            toast('删除失败：' + (e.message || e), true);
          }
        });
        cancel.addEventListener('click', () => {
          actions.remove();
          bubble.classList.remove('is-pending');
          addBubble('assistant', '好的，已取消删除。');
        });
        actions.append(confirm, cancel);
        content.appendChild(actions);
      }
      if (d.changed) await loadInventory(true);
    } else {
      bubble.classList.add('is-error');
      appendHistory('assistant', finalText);
      if (d.fallback === 'manual') addFallbackLink(content);
    }
  } catch (e) {
    bubble.classList.add('is-error');
    bubble.textContent = 'AI 请求失败：' + (e.message || e) + '\n请稍后重试，或到“本地找料”直接搜索设备里的库存。';
    const link = document.createElement('button');
    link.type = 'button'; link.className = 'fallback-link'; link.textContent = '去本地找料';
    link.addEventListener('click', () => { go('inventory'); $('#inventorySearch').focus(); });
    content.appendChild(link);
  } finally {
    chatBusy = false;
    chatSend.disabled = false;
    composerInput.focus();
    chatBody.scrollTop = chatBody.scrollHeight;
  }
}

function bindAssistant() {
  $('#composer').addEventListener('submit', event => {
    event.preventDefault();
    sendAssistant();
  });
  $('#chatBody').addEventListener('click', event => {
    const chip = event.target.closest('[data-fill]');
    if (!chip) return;
    composerInput.value = chip.dataset.fill;
    composerInput.focus();
    composerInput.setSelectionRange(composerInput.value.length, composerInput.value.length);
  });
  $('#clearChat').addEventListener('click', () => {
    chatHistory = [];
    saveHistory();
    mountConversation();
    composerInput.focus();
    toast('对话已清空');
  });
}

/* ───────────────────────── settings and network ───────────────────────── */

function setPill(el, text, kind = '') {
  if (!el) return;
  el.innerHTML = `<i></i>${esc(text)}`;
  el.classList.remove('is-warn', 'is-offline');
  if (kind) el.classList.add(`is-${kind}`);
}

function updateOnlineUi(d) {
  const online = !!d.connected;
  const ssid = d.wifi_ssid || '未连接';
  const ip = d.wifi_ip || '—';
  const modelName = d.model || '—';
  for (const el of [$('#sideOnline'), $('#mobileOnline'), $('#topOnline'), $('#settingsOnlineChip')]) {
    if (!el) continue;
    el.innerHTML = `<i></i>${online ? '设备在线' : '设备离线'}`;
    el.classList.toggle('is-offline', !online);
    if (el.classList.contains('status-chip')) el.classList.toggle('is-offline', !online);
  }
  $('#sideSsid').textContent = ssid;
  $('#sideIp').textContent = ip;
  $('#sideApi').textContent = savedKeySet ? '已设置' : '未设置';
  $('#sideModel').textContent = modelName;
  $('#topModel').textContent = modelName;
  $('#deviceSsid').textContent = ssid;
  $('#deviceIp').textContent = ip;
  setPill($('#devicePill'), online ? '在线' : '离线', online ? '' : 'offline');
  setPill($('#modelConfigPill'), savedKeySet ? '已配置' : '未配置', savedKeySet ? '' : 'warn');
  $('#keyStateLabel').textContent = savedKeySet ? '已保存' : '未设置';
}

async function loadConfig() {
  try {
    const res = await fetch('/api/config', { cache: 'no-store' });
    if (!res.ok) throw new Error('HTTP ' + res.status);
    const d = await res.json();
    $('#baseUrl').value = d.base_url || '';
    $('#model').value = d.model || '';
    savedKeySet = !!d.api_key_set;
    $('#apiKey').value = '';
    $('#apiKey').placeholder = savedKeySet ? '已保存（留空保持当前 Key）' : '尚未设置';
    $('#clearKey').checked = false;
    updateOnlineUi(d);
  } catch (e) {
    for (const el of [$('#sideOnline'), $('#mobileOnline'), $('#topOnline')]) {
      if (!el) continue;
      el.innerHTML = '<i></i>状态读取失败';
      el.classList.add('is-offline');
    }
    setMessage($('#message'), '读取设备状态失败：' + (e.message || e), 'error');
  }
}

function setTestResult(text, kind = 'neutral') {
  const el = $('#testResult');
  if (!el) return;
  el.classList.remove('is-ok', 'is-error', 'is-neutral');
  el.classList.add(`is-${kind}`);
  el.querySelector('span').textContent = text;
}

function bindSettings() {
  $('#modelForm').addEventListener('submit', async event => {
    event.preventDefault();
    const save = $('#save');
    save.disabled = true;
    setMessage($('#message'), '正在保存…', 'neutral');
    const payload = {
      base_url: $('#baseUrl').value.trim(),
      model: $('#model').value.trim(),
      api_key: $('#apiKey').value
    };
    if ($('#clearKey').checked) payload.clear_api_key = true;
    try {
      const res = await fetch('/api/config', {
        method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(payload)
      });
      let d;
      try { d = await res.json(); } catch (_) { throw new Error('设备返回无法解析的响应（HTTP ' + res.status + '）'); }
      if (!res.ok || !d.success) throw new Error(d.error || '保存失败');
      $('#apiKey').value = '';
      setMessage($('#message'), d.message || '已保存', 'ok');
      await loadConfig();
    } catch (e) {
      setMessage($('#message'), '保存失败：' + (e.message || e), 'error');
    } finally {
      save.disabled = false;
    }
  });

  $('#testModel').addEventListener('click', async () => {
    const button = $('#testModel');
    button.disabled = true;
    setTestResult('正在向模型发送测试请求（最多约 25 秒）…', 'neutral');
    try {
      const res = await fetch('/api/test', { method: 'POST' });
      let d;
      try { d = await res.json(); } catch (_) { throw new Error('设备返回无法解析的响应（HTTP ' + res.status + '）'); }
      if (!d.success) throw new Error(`${d.error || '连接失败'}${d.http_status ? '（HTTP ' + d.http_status + '）' : ''}`);
      setTestResult(`模型连接成功 · ${d.latency_ms} ms · 返回：${d.reply}`, 'ok');
    } catch (e) {
      setTestResult(e.message || String(e), 'error');
    } finally {
      button.disabled = false;
    }
  });

  $('.eye').addEventListener('click', () => {
    const key = $('#apiKey');
    const showing = key.type === 'text';
    key.type = showing ? 'password' : 'text';
    $('.eye').setAttribute('aria-label', showing ? '显示 API Key' : '隐藏 API Key');
  });

  $('#wifiReset').addEventListener('click', async () => {
    if (!confirm('确定重启进入配网模式吗？已保存的 Wi-Fi、AI 配置和库存都会保留。')) return;
    setMessage($('#wifiMessage'), '正在进入配网模式…', 'neutral');
    try {
      const res = await fetch('/api/wifi/reset', { method: 'POST' });
      const d = await res.json();
      setMessage($('#wifiMessage'), d.message || '设备正在重启进入配网模式', d.success === false ? 'error' : 'ok');
    } catch (e) {
      setMessage($('#wifiMessage'), '请求已发送；设备可能正在重启进入配网模式。', 'neutral');
    }
  });

  $('#saveInventory').addEventListener('click', async () => {
    const msg = $('#inventoryMessage');
    setMessage(msg, '正在校验并保存库存…', 'neutral');
    try {
      let payload;
      try { payload = JSON.parse($('#inventoryJson').value); } catch (_) { throw new Error('JSON 格式无效，请检查括号、引号和逗号'); }
      const res = await fetch('/api/inventory', {
        method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(payload)
      });
      let d;
      try { d = await res.json(); } catch (_) { throw new Error('设备返回无法解析的响应（HTTP ' + res.status + '）'); }
      if (!res.ok || !d.success) throw new Error(d.error || '保存失败');
      await loadInventory(true);
      setMessage(msg, `已保存 ${d.count} 项到设备`, 'ok');
    } catch (e) {
      setMessage(msg, '保存失败：' + (e.message || e), 'error');
    }
  });
}

async function loadInventory(fillTextarea = false) {
  try {
    const res = await fetch('/api/inventory', { cache: 'no-store' });
    if (!res.ok) throw new Error('HTTP ' + res.status);
    const d = await res.json();
    if (!d || !Array.isArray(d.items)) throw new Error(d.error || '库存返回格式无效');
    inventoryItems = adaptInventory(d.items);
    if (fillTextarea) $('#inventoryJson').value = JSON.stringify(d, null, 2);
    setMessage($('#inventoryMessage'), `当前本地库存：${inventoryItems.length} 项`, 'neutral');
    renderInventory();
    renderQuickExamples();
  } catch (e) {
    setMessage($('#inventoryMessage'), '读取库存失败：' + (e.message || e), 'error');
    $('#resultCount').textContent = '读取库存失败';
    toast('读取库存失败：' + (e.message || e), true);
  }
}

/* ───────────────────────── boot ───────────────────────── */

const chatBody = $('#chatBody');
const composerInput = $('#composerInput');
const chatSend = $('#chatSend');
if (chatBody && composerInput && chatSend) {
  mountConversation();
  bindAssistant();
  bindLocalFind();
  bindSettings();
  go(location.hash.slice(1) || 'assistant');
  loadConfig();
  loadInventory(true);
} else {
  // Keep a visible error if an older cached HTML and newer JS ever get mixed.
  const el = document.createElement('pre');
  el.textContent = 'BOX/56 UI 初始化失败：页面元素缺失。请刷新页面。';
  document.body.appendChild(el);
}
