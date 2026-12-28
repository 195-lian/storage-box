#!/usr/bin/env python3
"""Inline the approved BOX/56 CSS + production JS into the ESP32 admin page.

The standalone files under docs/web-redesign-v3 are the review prototype.  The
production HTML is deliberately a single embedded asset (no extra HTTP requests
or CDN dependencies on the ESP32).  Run this after editing tools/admin_ui/*.
"""
from pathlib import Path
import re
from urllib.parse import quote


ROOT = Path(__file__).resolve().parents[1]
PREVIEW = ROOT / "docs" / "web-redesign-v3"
UI = ROOT / "tools" / "admin_ui"
OUT = ROOT / "main" / "assets" / "admin.html"


def replace_once(html: str, old: str, new: str) -> str:
    count = html.count(old)
    if count != 1:
        raise SystemExit(f"expected exactly one occurrence, got {count}: {old[:100]!r}")
    return html.replace(old, new, 1)


def main() -> None:
    html = (PREVIEW / "preview.html").read_text(encoding="utf-8")
    css = (PREVIEW / "preview.css").read_text(encoding="utf-8")
    css += "\n" + (UI / "admin-extra.css").read_text(encoding="utf-8")
    js = (UI / "admin.js").read_text(encoding="utf-8")
    favicon = (PREVIEW / "favicon.svg").read_text(encoding="utf-8").strip()

    html = replace_once(html, "<title>BOX/56 · UI 预览</title>", "<title>BOX/56 · 元器件收纳盒</title>")
    html = replace_once(
        html,
        '<link rel="icon" href="favicon.svg" type="image/svg+xml">',
        '<link rel="icon" href="data:image/svg+xml,' + quote(favicon, safe="") + '" type="image/svg+xml">',
    )
    html = replace_once(
        html,
        '  <link rel="stylesheet" href="preview.css">',
        "  <style>\n" + css + "\n  </style>",
    )
    html = replace_once(html, '<script src="preview.js"></script>', "<script>\n" + js + "\n    </script>")

    # Brand & sidebar
    html = replace_once(
        html,
        '<a class="brand" href="#" aria-label="BOX/56">',
        '<a class="brand" href="#assistant" data-go="assistant" aria-label="BOX/56">',
    )
    html = replace_once(
        html,
        '<span class="online"><i></i>设备在线</span>',
        '<span class="online" id="sideOnline"><i></i>正在读取设备状态…</span>',
    )
    html = replace_once(
        html,
        '<div class="side-ssid"><svg class="icon"><use href="#i-wifi"/></svg><span>Jiumu-2.4G</span></div>',
        '<div class="side-ssid"><svg class="icon"><use href="#i-wifi"/></svg><span id="sideSsid">—</span></div>',
    )
    html = replace_once(html, '<div class="side-ip">192.168.110.71</div>', '<div class="side-ip" id="sideIp">—</div>')
    html = replace_once(
        html,
        '<div class="side-meta"><span>API KEY</span><b>已设置</b></div>',
        '<div class="side-meta"><span>API KEY</span><b id="sideApi">—</b></div>',
    )
    html = replace_once(
        html,
        '<div class="side-meta"><span>模型</span><b>deepseek-chat</b></div>',
        '<div class="side-meta"><span>模型</span><b id="sideModel">—</b></div>',
    )
    html = replace_once(
        html,
        '<div class="side-foot">UI PREVIEW <span>·</span> 示例数据</div>',
        '<div class="side-foot">LOCAL UI <span>·</span> ESP32-S3</div>',
    )
    html = replace_once(
        html,
        '<span class="mobile-online"><i></i>设备在线</span>',
        '<span class="mobile-online" id="mobileOnline"><i></i>读取中…</span>',
    )

    # Assistant chrome
    html = replace_once(
        html,
        '          <span class="status-chip"><i></i>设备在线</span>\n          <span class="head-chip">deepseek-chat</span>',
        '          <span class="status-chip" id="topOnline"><i></i>正在读取状态…</span>\n          <span class="head-chip" id="topModel">模型读取中…</span>',
    )
    html = replace_once(
        html,
        '<button class="icon-btn" type="button" title="清空对话" aria-label="清空对话">',
        '<button class="icon-btn" id="clearChat" type="button" title="清空对话" aria-label="清空对话">',
    )
    html, count = re.subn(
        r'          <div class="chat-body" id="chatBody">.*?          </div>\n\n          <div class="composer-area">',
        '          <div class="chat-body" id="chatBody" aria-live="polite"></div>\n\n          <div class="composer-area">',
        html,
        count=1,
        flags=re.S,
    )
    if count != 1:
        raise SystemExit("could not clear mock chat body")
    html = replace_once(
        html,
        '<button type="submit" aria-label="发送">',
        '<button id="chatSend" type="submit" aria-label="发送">',
    )
    html = replace_once(
        html,
        '<div><strong>12</strong><span>种物料</span></div>\n              <div><strong>446</strong><span>件库存</span></div>\n              <div class="warn-stat"><strong>2</strong><span>低库存</span></div>',
        '<div><strong id="statKinds">—</strong><span>种物料</span></div>\n              <div><strong id="statUnits">—</strong><span>件库存</span></div>\n              <div class="warn-stat"><strong id="statLow">—</strong><span>低库存</span></div>',
    )

    # Inventory view
    html = replace_once(html, '<span class="head-chip">12 种 · 446 件</span>', '<span class="head-chip" id="inventoryTotalChip">读取中…</span>')
    html = replace_once(html, '>全部 <span>12</span>', '>全部 <span id="filterAllCount">—</span>')
    html = replace_once(html, '>低库存 <span>2</span>', '>低库存 <span id="filterLowCount">—</span>')
    html = replace_once(html, '<span id="cabinetSummary">12 格有物料 · 44 格空位</span>', '<span id="cabinetSummary">正在读取库存…</span>')
    html = replace_once(
        html,
        '      <div class="inventory-meta">\n        <span id="resultCount">本地库存 12 种 · 446 件</span>\n        <span class="local-safe"><i></i>页面内数据来自设备，不经过云端</span>\n      </div>',
        '      <div class="inventory-meta">\n        <span id="resultCount">正在读取本地库存…</span>\n        <span class="local-safe"><i></i>页面内数据来自设备，不经过云端</span>\n      </div>\n      <div class="locate-status" id="locateStatus" role="status" aria-live="polite" hidden></div>',
    )
    html = replace_once(
        html,
        '<div class="empty-state" id="emptyState" hidden>没有找到匹配的物料。<button type="button" id="resetSearch">清除搜索</button></div>',
        '<div class="empty-state" id="emptyState" hidden><span id="emptyText">没有找到匹配的物料。</span><button type="button" id="resetSearch">清除搜索</button></div>',
    )

    # Settings view
    html = replace_once(
        html,
        '<div class="head-chips"><span class="status-chip"><i></i>设备在线</span></div>',
        '<div class="head-chips"><span class="status-chip" id="settingsOnlineChip"><i></i>正在读取状态…</span></div>',
    )
    html = replace_once(html, '<span class="connected-pill"><i></i>已配置</span>', '<span class="connected-pill" id="modelConfigPill"><i></i>读取中…</span>')
    html = replace_once(
        html,
        '<label for="previewBaseUrl">API 地址 <small>OpenAI 兼容接口</small></label>\n            <div class="input-shell"><input id="previewBaseUrl" type="url" value="https://api.deepseek.com/v1" spellcheck="false" autocomplete="off"></div>',
        '<label for="baseUrl">API 地址 <small>OpenAI 兼容接口</small></label>\n            <div class="input-shell"><input id="baseUrl" type="url" placeholder="https://api.deepseek.com/v1" spellcheck="false" autocomplete="off"></div>',
    )
    html = replace_once(
        html,
        '<label for="previewModel">模型名称</label>\n              <div class="input-shell"><input id="previewModel" type="text" value="deepseek-chat" spellcheck="false" autocomplete="off"></div>',
        '<label for="model">模型名称</label>\n              <div class="input-shell"><input id="model" type="text" placeholder="deepseek-chat" spellcheck="false" autocomplete="off"></div>',
    )
    html = replace_once(
        html,
        '<label for="previewKey">API Key <small>已保存</small></label>\n              <div class="input-shell key-shell"><input id="previewKey" type="password" value="preview-demo-key" placeholder="留空保持现有 Key" autocomplete="new-password"><button type="button" class="eye"><svg class="icon"><use href="#i-eye"/></svg></button></div>',
        '<label for="apiKey">API Key <small id="keyStateLabel">读取中…</small></label>\n              <div class="input-shell key-shell"><input id="apiKey" type="password" placeholder="正在读取配置…" autocomplete="new-password"><button type="button" class="eye" aria-label="显示或隐藏 API Key"><svg class="icon"><use href="#i-eye"/></svg></button></div>',
    )
    html = replace_once(html, '<label class="check-line"><input type="checkbox"><span>清除已保存的 API Key</span></label>', '<label class="check-line"><input id="clearKey" type="checkbox"><span>清除已保存的 API Key</span></label>')
    html = replace_once(html, '<button type="submit" class="btn btn-dark">保存配置</button>', '<button type="submit" class="btn btn-dark" id="save">保存配置</button>')
    html = replace_once(
        html,
        '<div class="test-result"><i></i><span>最近一次测试成功 <b>·</b> 328 ms</span></div>',
        '<p class="form-message" id="message" role="status" aria-live="polite"></p>\n          <div class="test-result is-neutral" id="testResult"><i></i><span>尚未测试模型连接</span></div>',
    )
    html = replace_once(html, '<span class="connected-pill"><i></i>在线</span>', '<span class="connected-pill" id="devicePill"><i></i>读取中…</span>')
    html = replace_once(html, '<div><span>Wi‑Fi</span><strong>Jiumu-2.4G</strong></div>', '<div><span>Wi‑Fi</span><strong id="deviceSsid">—</strong></div>')
    html = replace_once(html, '<div><span>局域网 IP</span><strong class="mono">192.168.110.71</strong></div>', '<div><span>局域网 IP</span><strong class="mono" id="deviceIp">—</strong></div>')
    html = replace_once(
        html,
        '<button type="button" class="btn btn-orange">进入配网</button>',
        '<button type="button" class="btn btn-orange" id="wifiReset">进入配网</button>\n              <p class="form-message" id="wifiMessage" role="status" aria-live="polite"></p>',
    )
    html, count = re.subn(
        r'          <details class="settings-panel advanced-panel">.*?          </details>',
        '''          <details class="settings-panel advanced-panel">
            <summary><span><span class="settings-eyebrow">DATA &amp; RECOVERY</span><strong>库存 JSON · 备份 / 修复</strong></span><svg class="icon chev"><use href="#i-arrow"/></svg></summary>
            <div class="advanced-body">
              <p>用于完整备份、恢复或修复库存数据。日常找料用上面的“本地找料”或 AI 助手。最多 32 项；<code>led_index</code> 为灯带像素（0–299，未分配填 -1）。</p>
              <textarea id="inventoryJson" spellcheck="false" aria-label="库存 JSON"></textarea>
              <button type="button" class="btn btn-dark" id="saveInventory">保存库存 JSON</button>
              <p class="form-message" id="inventoryMessage" role="status" aria-live="polite"></p>
            </div>
          </details>''',
        html,
        count=1,
        flags=re.S,
    )
    if count != 1:
        raise SystemExit("could not replace advanced JSON panel")

    OUT.write_text(html, encoding="utf-8")
    print(f"wrote {OUT} ({len(html.encode('utf-8'))} bytes)")
    for needle in ("previewBaseUrl", "previewModel", "previewKey", 'src="preview.js"', 'href="preview.css"'):
        if needle in html:
            raise SystemExit(f"preview-only reference remained: {needle}")


if __name__ == "__main__":
    main()
