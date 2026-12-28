# ESP32元器件收纳盒 V1.1 固件（基础驱动 + AI 找料闭环）

当前包含：屏驱动、背光、灯带、按键、电池采样、Wi-Fi 配网、局域网 AI 控制台、
**UI V2**（待机/找料中/找到/未找到/失败/配网六状态），以及
**AI 助手 + 本地库存**：可以自然语言找料、报入库/用量、移格位，AI 不在线时网页仍可
本地手动搜索并定位。模型只负责理解和给出结构化动作/库存 id；格位、数量、封装由
ESP32 本地校验、保存和显示，随后发出 WS2812 定位命令。首版**不使用触摸和音频**。
J3 灯带尚未接线，定位命令路径已验证，但灯珠实际发光需要接线后确认。

硬件版本：ESP32元器件收纳盒 V1.1（ESP32-S3-WROOM-1-N16R8，16 MB Flash + 8 MB PSRAM）。

## 网页端 UI v3（BOX/56，2026-12-28）

已把网页控制台从原来的单列深蓝卡片重做成 BOX/56 工作台：

- **AI 助手**：对话为主，找料结果是带格位牌的卡片；右侧 56 格柜位快照。
- **本地找料**：不调用 AI；直接显示完整 8×7 柜位快照，输入关键词后匹配格位用灯带
  同色系的亮绿色高亮，其余淡出；点击格位/定位按钮沿真实 `/api/locate` 点亮设备。
- **设备设置**：模型配置/测试、网络状态/配网、库存 JSON 备份修复分到独立页。
- 设计稿、样张和说明在 `docs/web-redesign-v3/`；正式页源逻辑在 `tools/admin_ui/`，
  由 `tools/build_admin_page.py` 内联生成 `main/assets/admin.html`（单文件，无外部 CDN）。
- 固件构建通过；**尚未烧录到设备**（开发板当前未接串口），还需接上 11401 后烧录实测。

## 已选择的官方/托管组件

依赖写在 `main/idf_component.yml` 和 `components/box_bsp/idf_component.yml`，
版本由 `dependencies.lock` 锁定，下载后的源码在 `managed_components/`。
没有自己重写这些组件已经提供的协议栈/时序/控件：

| 层 | 使用组件 | 版本 | 用途与依据 |
|---|---|---|---|
| LCD 面板 | ESP-IDF 内置 `esp_lcd` / `esp_lcd_panel_st7789` | IDF v5.5.3 | SPI + DMA、面板命令序列；官方文档要求先建 SPI bus / panel IO，再建 panel |
| LCD → LVGL | `espressif/esp_lvgl_port` | 2.9.3 | LVGL task、timer、显示 buffer 与锁；支持 LVGL 9 |
| UI | `lvgl/lvgl` | 9.6.1 | 六状态界面、spinner/进度条、QR Code、Snapshot；中文字体为项目内生成的子集 |
| LED 灯带 | `espressif/led_strip` | 3.1.1 | 官方 RMT 后端；WS2812、GRB、800 kbps 时序由组件生成 |
| 按键 | `espressif/button` | 4.2.3 | GPIO 消抖、单击/长按事件；SW1=BOOT、SW3=USER |
| 背光 PWM | ESP-IDF 内置 LEDC | IDF v5.5.3 | 20 kHz PWM，低有效；不用手写 PWM |
| 电池 ADC | ESP-IDF `esp_adc` oneshot + curve calibration | IDF v5.5.3 | GPIO1 / ADC1_CH0，32 次平均；R53=R54=470 kΩ 二分压 |
| 电源/复位 | ESP-IDF GPIO + FreeRTOS | IDF v5.5.3 | U13 轨、共享 LCD 复位、LED 升压/开关使能、状态读取 |
| Wi-Fi 配网 | `78/esp-wifi-connect` | 2.6.2 | 小智同款软件：无已保存 Wi-Fi 时开 `Box-XXXX` 热点、 captive portal (192.168.4.1)、扫描/选择 Wi‑Fi 并把凭据存入 NVS；已保存则 STA 连接 |

触摸驱动 `esp_lcd_touch_ft5x06` 在验证阶段可正常初始化，但按产品首版范围已经
**从依赖、CMake 和初始化中移除**。FT6336U 留在硬件上不做 I²C 访问。

## 已实现的基础驱动 API

公共头文件：`components/box_bsp/include/box_bsp.h`（安装后为 `box_bsp.h`）。

| 模块 | API | 说明 |
|---|---|---|
| 板级 | `box_bsp_init()` | 把所有受控输出置安全低电平：屏关、共享复位拉低、背光高阻、LED 升压/开关关、BQ_EN1 低；并初始化电源监测/ADC |
| 显示 | `box_display_init()` | U13 上电 → GPIO16 共享复位 20 ms/120 ms → SPI2 40 MHz → ST7789 初始化 → 反色/横屏/镜像 → 开显示 → 背光关闭 |
| 显示 | `box_display_io()/box_display_panel()` | 暴露 `esp_lcd` 句柄给 `esp_lvgl_port` |
| 背光 | `box_backlight_set(0..100)` / `box_backlight_get()` | LEDC 10 bit, 20 kHz, GPIO14 低有效（Q10 P-MOS） |
| 灯带 | `box_led_init(count)`、`box_led_set_power()`、`box_led_set_pixel()`、`box_led_set_all()`、`box_led_show()`、`box_led_clear()` | 官方 led_strip RMT on GPIO4；U9 升压 EN=GPIO5，U10 限流 EN=GPIO21。亮度缩放/0.6 A 电流预算由调用方遵守 |
| 按键 | `box_input_init()`、`box_input_get_button(id)`、`box_input_is_down(id)` | 官方 button 组件注册 SW1(GPIO0) 与 SW3(GPIO6)；支持单击/长按回调 |
| 电源 | `box_power_lcd_enable(bool)`、`box_power_vbus_present()`、`box_power_charger_active()`、`box_power_read_battery_raw()`、`box_power_read_battery_mv()` | VBUS_VALID=GPIO2，CHRG_N=GPIO7（低=充电），BAT_SENSE=GPIO1 |

### 引脚与硬件依据

引脚全部来自 V1.1 原理图网表 `hardware-revisions/storage-box-v1.1-schematic/after/net.json`：

- LCD：SCLK=IO12、MOSI=IO11、CS=IO10、DC=IO9、共享复位=IO16（同时接屏 RESET 与 U25 RSTN）、背光=IO14、LCD 电源 EN=IO15（U13 TPS22919）。
- 屏控制器：原理图第 4 页只给 24P 焊盘，并注明“J5 沿用 V9 屏焊盘”。同机已有 V9
  固件把该屏初始化为 **ST7789 240×320（横屏 320×240，SPI 40 MHz，RGB565，
  invert=true，swap_xy=true，mirror_x=true）**；本驱动先按这组已验证参数实现。
  这条板没有 MISO，软件不能读屏 ID；最终“确实显示”需要肉眼确认。若屏型号不同，
  只需改 `box_display.c` 的 panel 构造和参数。
- 灯带：J3 pin1=5V_LED（U9 TPS61023 → U10 TPS2553）、pin2=DIN（IO4 经 U11
  74AHCT1G125 电平转换到 5 V）、pin3=GND。首版灯带未接，驱动已初始化但不点亮。
- 按键：SW1 低有效 GPIO0（同时 BOOT strap），SW3 低有效 GPIO6。**SW3 目前松开仍
  读到 0，疑似对地短路，是已知硬件问题**，不影响屏显示；固件保留驱动并在日志里报告原始电平。
- 电池：BAT → Q8 → R53 470 kΩ → BAT_SENSE（IO1 经 ADC）→ R54 470 kΩ → GND；
  所以 `battery_mv = pin_mv × 2`。当前未接电池，ADC 平均为 0 mV。

## 启动流程

`app_main()`：

1. `box_bsp_init()` → `box_power_init()`（VBUS/CHRG 输入、ADC 校准）
2. `box_display_init()`（ST7789 + backlight off）
3. `box_input_init()`（espressif/button）
4. `box_led_init(24)`（espressif/led_strip；暂定 24 像素演示值，实际灯珠数待定）
5. `app_ui_start()`：`lvgl_port_init` → `lvgl_port_add_disp`（双缓冲各 320×40×2 B，
   DMA 内部 RAM，RGB565，swap_bytes）→ 在 LVGL 锁内创建测试页
6. `box_backlight_set(60)` 点亮背光
7. `app_network_start()`：NVS → 无 Wi‑Fi 凭据则 `Box-XXXX` AP + 配网网页；
   有凭据则 STA 连接并启动 80 端口局域网配置网站
8. 主循环每 500 ms 读 ADC/电源状态、刷新电池/充电行和 Wi‑Fi/IP 状态行

测试页（320×240 横屏）：蓝底标题 `BOX V1.1 DRIVER BRING-UP`、四个大色块
RED/GREEN/BLUE/WHITE、BOOT 单击计数、Battery/VBUS/CHG 行、组件状态文字。
SW1 单击会依次把背光切到 60→30→100%；**SW1 长按 3 秒**保留已保存网络并重启进入
一次性的配网 AP（AI 配置和库存保留）。触摸不参与。

## Wi-Fi 配网与局域网 AI 配置网站

### 首次配网

1. 若 NVS 中没有保存的 Wi‑Fi，固件启动 `Box-XXXX` 开放热点（XXXX 取 SoftAP MAC 后两位）；
   当前设备实测为 **`Box-2315`**。
2. 手机连接该热点；DNS 捕获门户会把浏览器带到 `http://192.168.4.1`（也可手动打开）。
   页面由 `78/esp-wifi-connect` 提供：扫描附近的 2.4 GHz Wi‑Fi、输入密码、连接成功后
   保存凭据，3 秒后自动重启。
3. 重启后设备进入 STA 模式，自动连接已保存 Wi‑Fi；屏幕最后两行显示 SSID/IP 和
   `AI settings: http://<ip>/`。实测设备曾连上 `Jiumu-2.4G`，IP `192.168.110.99`。
4. 同一局域网内的手机/电脑浏览器打开 `http://<设备IP>/`，进入 AI 配置页。
   *配置为本地 HTTP、无登录口令*，只适合可信家庭局域网；任何同网段设备都能修改配置。
   这不是公网服务，请勿在路由器上把该端口暴露到外网。

设备保存的 Wi‑Fi 凭据在 NVS 的 `wifi` 命名空间，底层 `78/esp-wifi-connect` 的
`SsidManager` 最多保存 **10** 个网络。启动时只要已保存列表非空，固件只进入 STA 模式：
Wi‑Fi 组件扫描并按信号强弱把可见的已保存网络放入连接队列；一个网络连续失败 5 次后
尝试下一个，全部失败则每 10 秒重新扫描，**不会主动切回配网 AP**。

要新增/切换 Wi‑Fi（不清除旧网络）：

- 长按 **SW1 3 秒**，或在设备配置网页底部点击“进入 Wi‑Fi 配网（保留已保存网络）”；
- 固件把 NVS `box_net/force_ap=1`（一次性标志）写入后重启；下一次启动即使已有网络也
  临时进入 `Box-XXXX` 配网页；标志在启动时消费，所以成功添加网络自动重启后会回到 STA；
  若中途断电，再启动也会回到已有网络列表的 STA 模式；
- 手机连 `Box-XXXX` 打开 `http://192.168.4.1` 添加新网络；底层 `WifiConfigurationAp`
  的已保存网络列表也可删除/设默认。新网络 `AddSsid` 加入列表，最多 10 个。
- 不再用 `SsidManager::Clear()` 清空列表。只有启动时列表为空才会免手工直接进入常驻配网 AP。

### AI 配置（NVS `ai_cfg`，热更新）

| 配置项 | 默认值 | 说明 |
|---|---|---|
| `base_url` | `https://api.deepseek.com/v1` | OpenAI 兼容 API 根地址；必须 http:// 或 https:// |
| `model` | `deepseek-chat` | 模型名，后续请求每次读取此值 |
| `api_key` | 空 | 个人低额度 Key；明文保存在 NVS（用户已确认接受该风险）；页面/日志均不回显完整 Key |

接口：

- `GET /api/config` → 当前 base_url、model、api_key_set(布尔)、Wi‑Fi 状态/IP；不返回 Key。
- `POST /api/config` JSON：`{"base_url":"...","model":"...","api_key":"..."}`
  - `api_key` 省略或空字符串 = 保持原 Key；`clear_api_key:true` = 清除 Key；
  - 校验 URL 协议、长度、非空；保存到 NVS 并立即生效，无需重新烧录/重启。
- `POST /api/wifi/reset`（接口名保留兼容）→ 不清 Wi‑Fi 列表，写一次性配网标志后重启；
  已保存网络、AI 配置和库存都保留。
- `POST /api/test` → 用当前已保存的 base_url/model/API Key 向 OpenAI 兼容
  `chat/completions` 发送一次极短探针（`max_tokens=8`），返回 HTTP 状态、耗时、回复或错误；
  HTTPS 使用 ESP-IDF 证书束，不跳过证书校验；API Key 不写日志/不回显。
- `GET /` → 中文移动端网页（内置 HTML/CSS/JS，无外部 CDN），显示 Wi‑Fi/IP，编辑上述字段。

### AI 找料闭环（本地库存 NVS `inventory`）

- 库存数组 `items` 保存在 NVS，最多 32 项；未保存过时使用 6 个示例物料。字段：
  `id,name,model,package,value,slot,quantity,min_quantity,led_index`。
  `led_index` 是灯带像素下标（0..299，未分配 -1）；示例暂用 A1→0、A2→1、A3→2、
  B1→8、B2→9、C1→16，实际灯带格位映射需要按实物修改。
- `GET /api/inventory` → `{"items":[...]}`；`POST /api/inventory` 接收同结构 JSON，
  校验 id 唯一、长度、非负数量、LED 下标后写入 NVS（`inventory/items` blob）。
- `POST /api/find`，请求 `{"query":"帮我找 STM32F103C8T6"}`：
  1. ESP32 构造只含 id/name/model/package/value 的本地目录，用当前 `ai_cfg` 调
     OpenAI 兼容 `chat/completions`；模型按要求返回
     `{"matches":["inventory_id"],"message":"..."}`，最多 3 个候选；
  2. 设备校验返回的每个 id 必须存在于本地库存；槽位、数量、封装等**只从本地 item 取**，
     不采用模型生成的格位/数量；
  3. 主匹配结果通过 `app_ui_show_found()` 显示：名称、型号、封装、数量、格位、LED 像素；
     然后 `box_led_set_power(true)` → `box_led_clear()` → `box_led_set_pixel(led_index,0,48,0)`
     → `box_led_show()`。没有匹配时清空灯带并关闭灯带电源，屏幕显示 NOT FOUND。
- `POST /api/find` 返回 `success/found/match_count/matches[]/led_index/led_applied/
  http_status/latency_ms/ai_reply`；模型/网络失败返回 `success:false,error`。
- 网页顶部新增“AI 找料”输入框；库存 JSON 可直接编辑保存，便于使用真实物料替换示例。

**当前未做**：语音输入/ASR/TTS、库存自动导入 CSV、真实库存映射、灯珠电流/亮度视觉验证；
模型接口按 OpenAI 兼容 chat/completions 实现，未验证其他厂商的响应差异。

### UI V2（按审批效果图实现）

- `main/app_ui.c` 使用 6 个全屏容器做状态机：`IDLE / SEARCHING / FOUND / NOT_FOUND / ERROR / SETUP`；
  统一品牌头与状态胶囊（在线绿 / 配网中琥珀 / 离线红）。
- 字体：`tools/generate_ui_fonts.py` 从本地 HarmonyOS Sans SC Medium/Bold（小智项目已有字体）
  用 LVGL 官方 `lv_font_conv` 生成 10 个 4bpp 子集到 `main/ui_fonts/`。普通字号只带 UI 文案，
  `ui_font_common15` 收集 GB2312 一级 3755 个汉字并作为其他字体的 fallback，可显示常见中文查询/库存；
  全部字库需要 `CONFIG_LV_USE_FONT_COMPRESSED=y` 才能解码（缺它时文字为空，已实测并修正）。
  所有界面文案不再含 U+00B7 中点。
- `app_ui_show_searching()` 在 `/api/find` 调用模型前立即切换屏幕，并由内置 LVGL spinner 与
  `lv_anim` 进度条动画表示处理中；`app_ui_show_found()` 显示本地 item 的型号/名称/格位/封装/
  数量/最低库存/描述/LED 像素/模型耗时；未找到、模型错误分别进 `NOT_FOUND`、`ERROR`。
- `/api/config` 保存成功、`/api/inventory` 保存成功会刷新待机屏的库存种数/总数、AI 是否已配置。
- 配网屏用 LVGL 自带 `lv_qrcode`（已开 `CONFIG_LV_USE_QRCODE=y`）显示
  `http://192.168.4.1` 二维码，热点 SSID 来自 `WifiConfigurationAp::GetSsid()`。
- `GET /api/screenshot.bmp` 是本地调试接口：在 LVGL 锁内用 `lv_snapshot_take_to_draw_buf`
  对当前 320×240 帧渲染到 PSRAM（LVGL 默认 64 KiB heap 放不下整帧，所以使用显式 PSRAM
  draw buffer），返回 24-bit BMP。只读当前屏幕，不包含 API Key。
- 实机截图像素级记录（不是效果图）：`docs/ui-v2-actual/`（6 状态，320×240）。UI 设计原稿在
  `docs/ui-concept-v2/`。

### AI 对话管理库存 + 手动查找回退（2026-12-23 实现）

网页主入口现在是 `AI 助手` 对话，不再要求人工填库存表：

- `POST /api/assistant`，请求 `{"message":"...","history":[...]}`。ESP32 把本地
  `app_inventory_to_json()` 的完整目录、最近 8 条用户/助手历史和操作规则交给当前
  `ai_cfg` 模型，要求返回一个 JSON 动作；支持：
  - `find`：模型从本地目录选 `matches` id，固件校验、定位并显示 item；
  - `add`：新增 **不存在** 的物料，必须有名称、型号、数量、格位；可选 package/value/
    min_quantity/led_index；固件自动生成 `item-0001` 形式的 id（不信任模型给 id）；
  - `update`：按现有 id 改名称/型号/封装/参数/格位/最低库存/led_index 或
    `quantity_delta`（买入/使用）或 `quantity_set`；缺货扣成负数会拒绝且说明；
  - `delete`：只返回 `delete_confirm` 和 pending id，不立即删除；
  - `reply`：回答/追问（例如“新到 5 颗 STM32”但没说格位时反问）；
  - 模型不能提供找料结果里的格位/数量；这些只从本地 item 读取。新增、修改均写
    `inventory/items` NVS 并刷新待机汇总。
- `POST /api/assistant/confirm-delete`，`{"id":"..."}`：只有用户点网页上的“确认删除”
  才真正移除该 item 并写 NVS；保留 `取消` 按钮。
- `POST /api/locate`，`{"id":"..."}`：**不调用模型**，按本地 id 直接定位，屏幕显示
  `本地查找`（不再显示 AI 耗时），并执行灯带命令。网页手动查找通过
  `GET /api/inventory` 拉取数据后在浏览器本地按型号/名称/封装/参数/格位即时过滤。
- 网页 AI 助手使用聊天气泡、输入框、快捷示例，保留最近 20 条对话在浏览器
  `localStorage`；`清空对话` 会清掉。手动查找卡片在页面下方始终可用。
- 原 `POST /api/find` 保留作旧接口；`GET/POST /api/inventory` 仍保留，但 JSON 编辑现在
  收在“高级：库存数据（JSON 备份/修复）”，日常由 AI 对话管理。
- 一次瞬时模型网络错误（网页实测 `ESP_ERR_HTTP_FETCH_HEADER`，设备返回 502）可重试；
  `app_assistant_process()` 对传输/5xx 错误自动重试一次，再失败才显示错误并引导用手动查找。

## 构建与烧录

需要 ESP-IDF v5.5.3（本机唯一带完整 Python 环境的版本）：

```sh
~/.dsh/skills/esp-idf/scripts/idf.sh v5.5.3 "$PWD/storage-box-firmware" build
~/.dsh/skills/esp-idf/scripts/idf.sh v5.5.3 "$PWD/storage-box-firmware" \
    -p /dev/cu.usbmodem11401 flash
```

产物在 `storage-box-firmware/build/storage_box_firmware.bin`。
系统分区：自定义 `partitions.csv`，factory 4 MB（剩余 Flash 留给后续数据/OTA）。
PSRAM：8 MB octal 80 MHz；FreeRTOS tick 1 kHz。

## 2026-12-23 实机验证（11401）

- 编译成功：应用镜像 `0x9b360` 字节（约 635 KB），4 MB factory 分区余 85%。
- 烧录到 `/dev/cu.usbmodem11401` 成功，驱动阶段启动日志
  摘要见 `docs/bring-up-log-20261223.txt`：
  - `box_power: battery ADC GPIO1 ready (curve calibration=1)`
  - `box_display: ST7789 ready: native 240x320, landscape 320x240, SPI 40 MHz, backlight off`
  - `box_input: BOOT(SW1/GPIO0) and USER(SW3/GPIO6) registered with espressif/button`
  - `box_led: WS2812 strip ready: 24 pixels on GPIO4 via espressif/led_strip RMT`
  - `LVGL: Starting LVGL task`
  - `box_app: driver demo ready: display=ST7789 320x240, input=OK, LED=OK (touch not used)`
  - `box_app: BAT_SENSE: 0 mV (VBUS=1 CHRG_N=0)`
- 日志证明驱动初始化、SPI 配置、背光/LED/按键/ADC 服务启动，无 panic/断言。
  用户已在实机确认 **屏幕正常显示**（标题、四色色块和状态文字）。
- 2026-12-23 追加网络/配置验证（当时应用镜像约 1.5 MB，SHA-256
  `ddb08280012464fecc1e06e9a51a05e33daab094334b5b54c5895466fe3e4697`）：
  - 首次实测设备自动连接已有 Wi‑Fi 并取得 `192.168.110.99`；从 Mac 访问
    `http://192.168.110.99/` 返回 200（6103 字节前端页面），`/api/config` 返回默认值。
  - 通过 `/api/config` 动态改成测试 URL/模型/假 Key → 返回成功；`GET /api/config` 只显示
    `api_key_set:true`，不回显 Key；`ftp://` 地址被 HTTP 400 拒绝。
  - 复位设备后重新读取，仍是修改后的测试配置 → 证明 **NVS 持久化、无需重烧**。
  - 测试后已恢复默认 base_url/model 并清除假 Key；通过 `/api/wifi/reset` 清 Wi‑Fi 后
    实测进入 AP：`WifiConfigurationAp: Access Point started with SSID Box-2315`，
    配网 Web server 启动，`app_network: provisioning AP: SSID=Box-2315 URL=http://192.168.4.1`。
  - 当时（清理测试后）设备停在 `Box-2315` 配网 AP 模式，等待手机完成配网。
  - 用户随后用手机热点配网并填入真实 DeepSeek Key。设备回到 `192.168.110.99`，
    `/api/config` 返回 `base_url=https://api.deepseek.com/v1`、`model=deepseek-chat`、
    `api_key_set=true`、`connected=true`。
  - 首次 `/api/test` 暴露了 SNTP 启动时机问题（在拿到 IP 前启动导致未校时，因而
    HTTPS 证书时间校验失败）。改为 `WifiStation.OnConnected` 后调用
    `esp_netif_sntp_start()` 并重烧后，`POST /api/test` 实测 **HTTP 200、900 ms、
    reply="OK"**，API Key 未出现在日志或接口响应中。页面 `/` 返回 200（7228 字节）
    并包含“测试模型连接”按钮。
- 2026-12-23 15:45–15:48 AI 找料闭环验证（最终应用镜像约 1.5 MB，SHA-256
  `450ccef2f59689a01dcff6e584ae9fbe09f4eb5e704ec22dbd05ba06f695140e`）：
  - 烧录后 Wi-Fi/API Key 保留；`GET /api/inventory` 返回 6 个示例物料；
  - `POST /api/find {"query":"帮我找 STM32F103C8T6"}`：HTTP 200，模型约 1.24–1.28 s，
    返回 `matches=["stm32f103c8t6"]`，本地结果为 `LQFP-48 / qty 5 / slot A1 / led 0`，
    `led_applied:true`；
  - 模糊描述“找那个 3.3V 的稳压芯片”→ `ams1117-3v3`，`slot B1 / led 8`；
    “有没有555定时器”→ `ne555d`，`slot A3 / led 2`；
    “找 TPS61088 升压芯片”→ `found:false`，`matches:[]`，`led_applied:false`；
  - `POST /api/inventory` 保存 6 项后复位重读，库存 JSON 完全一致且 API 配置仍在；
    `quantity:-1` / `led_index:999` 的无效库存被 HTTP 400 拒绝；
  - 模型仅返回 id，格位/数量来自本地表；屏幕和网页显示路径、`led_applied:true` 已验证，
    **灯带尚未接线，实际灯珠发光/亮度/槽位对应未目视确认**；屏幕最终显示效果仍需用户
    目视确认（当前预期：`FOUND · STM32F103C8T6` / `STM32F103C8T6 Blue Pill` /
    `LQFP-48 | Qty 5 | Slot A1` / `LED pixel: 0 | Cortex-M3 72MHz 64KB Flash`）。
- 2026-12-23 16:22–16:39 UI V2 实机验证（最终应用镜像约 2.1 MB，SHA-256
  `29a45792e9f6ffb054428b899e5447ae10b0f785ca97a3c7b9bc2c2f6f2b00d0`）：
  - 用户确认的深色六状态界面；通过 `GET /api/screenshot.bmp` 拉取真实帧像素确认字体/布局，
    截图在 `docs/ui-v2-actual/`。第一次发现自生成字体默认压缩而 LVGL 没开
    `LV_USE_FONT_COMPRESSED`，导致所有 label 为空；开启后中文、英文、数字和标点均正常，
    不再出现中点乱码。
  - 待机屏实际显示 `等待找料`、`192.168.110.99`、`库存 6 种 / 42 件`、`AI 模型已配置`。
  - 真实 `/api/find` 找 STM32：屏幕切到 `FOUND · A1`，显示型号/封装/数量/最低库存/描述/
    灯带定位 #0、手机端 IP、`AI 1.2s`；用户再次看实物结果以最终屏幕为准。
  - 真实未命中查询显示 `没有找到匹配物料` 和原问题；用无效模型临时触发 HTTP 400 后
    屏幕显示 `AI 找料暂时不可用`（随后已恢复 `deepseek-chat`，API Key 不变）。
  - “正在找料”和“配网模式”通过临时 UI 预览入口实机截图验证后，该预览入口已删除并重烧，
    `/api/debug/preview` 返回 404；最终保留 `/api/screenshot.bmp` 作为只读调试接口。
- 2026-12-23 17:00–17:17 AI 对话库存管理/手动查找验证（最终应用镜像 SHA-256
  `00b7fe38908591a3940d546ee59c8cd417574863e26023a78a9a8edcc34a24f7`）：
  - 通过真实对话“新到 3 个 TPS61088 升压芯片，放在 C2，封装 VQFN-20”新增成功
    `item-0001`（数量 3、C2、VQFN-20）；发现并修复了 `app_inventory_parse_json`
    把合法 `led_index:-1`（未分配灯带）误判为非法、导致读取库存失败的问题。
  - “TPS61088 又买了 2 个”→数量 3→5；“用了 3 个”→5→2；“把刚才那个移到 C3”
    带上一轮历史→C2→C3；模型调用与本地回写成功。测试后恢复到原始 6 条示例库存。
  - “用了 99 个”被拒（当前只有 2 件），库存不变；“删除 TPS61088”先返回确认并
    不删除；调用 `/api/assistant/confirm-delete` / 网页确认按钮后才删除。
  - 网页实测：点击快捷问题 → 真实模型回复 + 找料卡片（AMS1117-3.3/B1/20 件）；
    手动查找框输入 `AMS1117` 即时过滤为 1 项；点“定位”走 `/api/locate` →
    屏幕显示 B1、`本地查找`，返回 `led_applied:true`。手动功能不调用模型。
  - 实测一次模型请求出现瞬时 `ESP_ERR_HTTP_FETCH_HEADER`（502，约 15 秒），同一请求
    重试即成功；已加代码自动重试一次，失败时网页提示使用本地手动查找。
  - 本页实测记录与截图：`docs/ui-v2-actual/08_assistant_page.png`、
    `09`（手动查找卡片）以及 `/tmp` 生成后拷入的实际屏幕截图 `07_manual_locate.png`。
- 2026-12-25 Wi‑Fi 多网络/非破坏性配网验证（最终应用镜像 SHA-256
  `53cae9bc01904cc1ce0648fae9d5ee8dc3b6ce38258e58fb489335e28a7dc72d`）：
  - 修改 `app_network_request_reprovision()`：不再 `SsidManager::Clear()`，而是写
    `box_net/force_ap=1` 的一次性标志；`app_network_start()` 仅列表为空或该标志为真时开 AP。
  - 实机有 1 个已保存 SSID 时：启动日志 `station mode started; saved SSID count=1`，
    自动连接 `Jiumu-2.4G` 并取得局域网地址（该次为 `192.168.110.71`）。
  - 调用新版 `/api/wifi/reset` 后重启日志：`provisioning AP: SSID=Box-2315 URL=... 
    saved_networks=1 (one-shot request, list kept)`；未重新提交 Wi‑Fi，直接复位后再次启动：
    `station mode started; saved SSID count=1` → 重新连上原 Wi‑Fi。证明配网入口保留旧网络，
    且标志不会让设备每次启动都进配网。
  - 本次没有第二组可用 Wi‑Fi 凭证做实机失败切换；10 份存储及“失败 5 次换下一个”来自
    `78/esp-wifi-connect 2.6.2` 的 `SsidManager`/`WifiStation` 已编译代码路径。
- 之前用自检测试固件已经验证（同一块 11401）：背光 25/50/100/0% 可见变化、
  触摸控制器 ACK、SW2 复位、SW4 断电重启。那套测试固件和结果保留在
  `storage-box-test/`，不作为首版产品代码。

## 限制 / 待确认

- 未做语音输入、OTA、库存批量导入；库存仅 NVS，上限 32 项。
- 触摸按用户要求不启用；相关依赖已移除。
- J3 灯带未接，`led_strip` RMT 初始化和定位命令路径返回成功不等于灯珠时序/亮度/电流已实测；
  当前默认 24 颗、示例槽位→像素映射只是演示值；接灯带前建议断电，避免带电插拔。
- 屏幕 UI 中文字体为子集：UI 文案完整，常见中文（GB2312 一级）查询/库存可显示；
  极生僻汉字或 emoji 可能缺字形。改动屏幕文案后需重跑 `tools/generate_ui_fonts.py` 并重烧。
- 当前界面不显示电池电量（无电池时读数为 0，避免干扰）；`app_ui_update_power()` 已移除。
- `GET /api/screenshot.bmp` 无鉴权，仅返回当前屏内容；如不需要可将该路由/调试功能去掉。
- AI 对话新增/修改目前是单人、单会话、无账本流水；同一时间只有 ESP32 HTTP server
  顺序处理。多个浏览器同时编辑时，`POST /api/inventory` 仍是整表替换，应避免并发编辑；
  对话历史只保存在当前浏览器的 localStorage。删除/大改库存会由模型决定是否要求确认，
  仍建议重要库存定期用 JSON 导出备份。
- SW3 松开持续低电平（已知硬件问题）不在本基线修复；SW4 为纯硬件电源开关，无固件驱动。
- 电源轨精度/纹波、充电电流、LED 电流、温升未测。
- ST7789/分辨率按 V9 屏资料推定，无 MISO 读取确认；若实际看到花屏/方向不对，应调整 `box_display.c` 初始化、mirror/swap、color endian 参数。
- 局域网配置页无鉴权；API Key 明文存 NVS；HTTP 配网页无 TLS，仅用于可信局域网个人开发原型。
- 已用真实 DeepSeek Key 验证模型连接探针和 AI 找料闭环；未验证其他厂商兼容性、
  无流式输出、无多轮对话；模型回复格式错误时接口报错，不做自动重试。

## 官方资料（2026-12-23 查阅）

- ESP-IDF v5.5 [SPI Interfaced LCD](https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32s3/api-reference/peripherals/lcd/spi_lcd.html)
- ESP-IDF [ADC Oneshot Mode Driver](https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32s3/api-reference/peripherals/adc_oneshot.html) 与 [ADC Calibration Driver](https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32s3/api-reference/peripherals/adc_calibration.html)
- [espressif/led_strip v3.1.1 文档](https://espressif.github.io/idf-extra-components/latest/led_strip/index.html)（官方托管组件；RMT 后端、WS2812 GRB 示例）
- [espressif/esp_lvgl_port v2.9.3 README](https://components.espressif.com/components/espressif/esp_lvgl_port/versions/2.9.3)（组件页面；本地 `managed_components/espressif__esp_lvgl_port/README.md`）
- [espressif/button v4.2.3 文档](https://docs.espressif.com/projects/esp-iot-solution/en/latest/input_device/button.html)
- [espressif/esp_lcd_touch_ft5x06 v1.1.1 README](https://components.espressif.com/components/espressif/esp_lcd_touch_ft5x06)（查阅后首版按范围移除）
- [lvgl/lvgl 9.6.1](https://components.espressif.com/components/lvgl/lvgl)
