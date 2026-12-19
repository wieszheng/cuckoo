# Cuckoo 时钟 HTTP API

设备版本 **0.1.0** ｜ 文档最后更新 **2026-12-05**

> **维护约定**：路由的唯一真源是 `src/ServerManager.cpp` 的 `kRoutes[]`（`ROUTES_BEGIN..ROUTES_END`）。增删/改名路由只改那里，然后运行 `python tools/gen_api_routes.py` 重新生成 §2 端点总览（`--check` 只比对，可接 CI）；**不要手工编辑 §2 表格**。**请求体字段、响应结构、错误码**的变更仍必须手工同步本文档对应章节，并在文末 [变更记录](#变更记录) 追加一条。文档是唯一的对外契约，不要只改代码。

---

## 1. 基本约定

| 项目       | 说明                                                                        |
| -------- | ------------------------------------------------------------------------- |
| Base URL | `http://<host>/api/v1`                                                    |
| `<host>` | mDNS 名 `NeoClock_xxxxxx.local`（xxxxxx 是 MAC 后 3 字节）或设备 IP                 |
| 端口       | 80                                                                        |
| 请求体      | JSON（`Content-Type: application/json`），图标上传除外（`application/octet-stream`） |
| 响应体      | JSON，UTF-8                                                                |
| 鉴权       | 可选，见下节                                                                    |
| CORS     | 所有响应带 `Access-Control-Allow-Origin: *` / `-Methods: *` / `-Headers: *`    |

### 1.1 鉴权

默认关闭（同网段任何人都能调）。开启后**所有** `/api/v1/*` 都要带令牌，两种写法任选：

```http
X-Auth-Token: 0123456789abcdef
```



```
GET /api/v1/display?token=0123456789abcdef
```

- 令牌长度 8..32 字符，用 `PUT /api/v1/system` 设置
- 未通过 → `401 {"error":{"code":"unauthorized",...}}`
- 图标上传的鉴权在收 body **之前**完成，未授权不会消耗上传流量
- 忘记令牌只能恢复出厂（`ServerManager::erase()`）

### 1.2 错误格式

所有失败的响应体结构一致：

```json
{"error":{"code":"validationFailed","message":"brightness must be 0..255","field":"brightness"}}
```

`field` 只在能定位到具体字段时出现。通用错误码：

| HTTP | code               | 含义                    |
| ---- | ------------------ | --------------------- |
| 400  | `invalidJson`      | 请求体不是合法 JSON 对象       |
| 400  | `validationFailed` | 参数校验失败，`message` 说明原因 |
| 400  | `uploadAborted`    | 上传中途断开                |
| 401  | `unauthorized`     | 缺少或错误的令牌              |
| 404  | `notFound`         | 路由 / app 不存在          |
| 404  | `iconNotFound`     | 绑定的图标不存在（需先上传）        |
| 413  | `payloadTooLarge`  | 图标超过 32 KB            |
| 500  | `storageError`     | LittleFS / NVS 写入失败   |

### 1.3 跨域预检

ESP32 WebServer 不做 OPTIONS 分发，固件用 `onNotFound` 统一兜底：任何路径的 `OPTIONS` 都返回 **204**，并带：

- `Access-Control-Max-Age: 600`（10 分钟内不重复预检）
- `Access-Control-Allow-Private-Network: true`（仅当请求带了 `Access-Control-Request-Private-Network`）

浏览器 `fetch()` 默认只能读 CORS 白名单响应头；`GET /api/v1/display/screen` 的自定义头需服务端显式暴露，该端点在 **200 / 304 响应都带** `Access-Control-Expose-Headers: ETag, X-Frame-Seq, Cache-Control`，否则客户端读不到 `ETag`、无法做条件请求（详见 §5.3）。

## 2. 端点总览

> 本表由 `tools/gen_api_routes.py` 从 `src/ServerManager.cpp` 的 `kRoutes[]` **自动生成，请勿手工编辑**。增删路由改 `kRoutes[]` 后运行 `python tools/gen_api_routes.py`；`--check` 模式只比对、可接入 CI 校验一致性。非 `/api/v1` 的页面路由（`/ui/notify`、`/update`）见 §11。

<!-- ROUTES_TABLE_BEGIN -->
| 方法   | 路径                           | 用途                                                |
| ------ | ------------------------------ | --------------------------------------------------- |
| GET    | `/api/v1/version`              | 固件版本                                            |
| GET    | `/api/v1/capabilities`         | 能力探测（尺寸 / 图标上限 / 过渡名表 / 鉴权状态）   |
| GET    | `/api/v1/system`               | 鉴权配置状态                                        |
| PUT    | `/api/v1/system`               | 设置令牌 / 开关鉴权                                 |
| GET    | `/api/v1/device`               | 设备与网络信息                                      |
| GET    | `/api/v1/display`              | 显示配置与运行状态                                  |
| PATCH  | `/api/v1/display`              | 增量修改显示配置                                    |
| GET    | `/api/v1/display/screen`       | 当前屏幕帧缓冲（逐像素）                            |
| GET    | `/api/v1/notifications`        | 通知状态（active + 待播队列）                       |
| POST   | `/api/v1/notifications`        | 发送滚动通知（入队）                                |
| DELETE | `/api/v1/notifications/active` | 关闭当前通知（自动弹下一条）                        |
| DELETE | `/api/v1/notifications/queue`  | 清空待播队列（`?name=` 定点删同名）                 |
| GET    | `/api/v1/apps`                 | 应用列表、开关状态与图标绑定                        |
| POST   | `/api/v1/apps/next`            | 切到下一个应用                                      |
| POST   | `/api/v1/apps/previous`        | 切到上一个应用                                      |
| PUT    | `/api/v1/apps/active`          | 按名字切到指定应用                                  |
| PUT    | `/api/v1/apps/order`           | 设置轮换顺序与开关（全量语义）                      |
| PUT    | `/api/v1/apps/{name}/icon`     | 绑定 / 解绑应用图标                                 |
| PUT    | `/api/v1/apps/{name}/enabled`  | 单个应用开关                                        |
| PUT    | `/api/v1/apps/{name}/duration` | 单个应用显示时长覆盖（0/null=跟随全局）             |
| GET    | `/api/v1/apps/{name}/settings` | 该应用的个性化设置（颜色等）                        |
| PATCH  | `/api/v1/apps/{name}/settings` | 增量修改该应用的设置                                |
| GET    | `/api/v1/apps/Weather`         | 天气配置 + 当前数据 + 拉取诊断                      |
| PUT    | `/api/v1/apps/Weather/config`  | 设置经纬度 / 自动拉取 / 周期                        |
| PUT    | `/api/v1/apps/Weather/data`    | 手动推送一条天气数据                                |
| PUT    | `/api/v1/apps/Weather/icons`   | 按天气类型绑定图标                                  |
| POST   | `/api/v1/apps/Weather/refresh` | 立即触发一次拉取                                    |
| GET    | `/api/v1/apps/Wind/icons`      | 回读 8 方位图标绑定表（所有单位通用）               |
| PUT    | `/api/v1/apps/Wind/icons`      | 按 8 方位绑定图标（所有单位通用）                   |
| GET    | `/api/v1/icons`                | 图标库（内置 + 已上传）                             |
| PUT    | `/api/v1/icons/{name}`         | 上传图标（原始 NCI2 字节流；鉴权在 RAW_START 自验） |
| DELETE | `/api/v1/icons/{name}`         | 删除图标并自动解绑                                  |
<!-- ROUTES_TABLE_END -->

---

## 3. 系统

### 3.1 GET /api/v1/version

```json
{"version":"0.1.0"}
```

### 3.2 GET /api/v1/capabilities

客户端启动时调一次，用来决定可选值范围，避免把设备不支持的配置发过去。

```json
{
  "version": "0.1.0",
  "width": 32,
  "height": 8,
  "icons": {
    "maxBytes": 32768,
    "maxNameLength": 31,
    "formats": ["nci2-rgb565", "nci2-rgb565-vartime"]
  },
  "transitions": ["random", "slide", "dim", "zoom", "rotate", "pixelate", "curtain", "ripple",
                  "blink", "reload", "fade", "cover", "uncover", "split", "blinds", "blocks",
                  "flash", "diamond", "wave", "rain", "melt", "interlace", "none"],
  "preview": {
    "layers": ["output", "content"],
    "formats": ["json"],
    "conditional": true,
    "maxPollMs": 100
  },
  "auth": {
    "apiAuthEnabled": false,
    "apiTokenSet": false,
    "authHeader": "X-Auth-Token"
  }
}
```

`preview` 为实时画面预览的能力声明（详见 §5.3）：`layers` 是 `?layer=` 允许的取值，`formats` 表示当前只支持 JSON（`bin` 属 P1），`conditional:true` 表示客户端**可以**发 `If-None-Match` 走 304，`maxPollMs` 是建议的最快探测间隔。旧固件无此段，客户端应缺省视为「不支持条件请求」。

### 3.3 GET /api/v1/system

```json
{"apiAuthEnabled":false,"apiTokenSet":false,"authHeader":"X-Auth-Token"}
```

`apiTokenSet` 只表示"设置过"，**不会回显令牌**。

### 3.4 PUT /api/v1/system

两个字段都可选，至少要有一个。

| 字段               | 类型     | 说明                      |
| ---------------- | ------ | ----------------------- |
| `apiToken`       | string | 8..32 字符                |
| `apiAuthEnabled` | bool   | 置 `true` 前必须已有令牌，否则 400 |

```json
{"apiToken":"0123456789abcdef","apiAuthEnabled":true}
```

返回更新后的 `systemJson`。注意：**修改立刻生效**，当前请求本身仍按旧状态判断。

---

## 4. 设备

### 4.1 GET /api/v1/device

```json
{
  "id": "NeoClock_a1b2c3",
  "hostname": "NeoClock_a1b2c3",
  "ip": "192.168.1.42",
  "apIp": "192.168.4.1",
  "wifiConnected": true,
  "rssi": -58,
  "uptimeMs": 3600000,
  "freeHeap": 180000,
  "ntpTz": "CST-8",
  "ntpServer": "ntp.aliyun.com"
}
```

`apIp` 是配网热点地址；`wifiConnected=false` 时 `rssi` 为 0。

---

## 5. 显示

### 5.1 GET /api/v1/display

```json
{
  "width": 32, "height": 8,
  "brightness": 64, "actualBrightness": 64,
  "power": true,
  "pin": 32, "layout": "progressive-8x8-tiles-horizontal",
  "currentApp": "Time",
  "appDurationMs": 7000,
  "transition": "slide", "transitionDirection": "normal", "transitionDurationMs": 450,
  "transitionEffects": ["random", "slide", "..."],
  "timeFormat": "HH:mm", "dateFormat": "MM-DD", "showWeekday": true,
  "textColor": "#FFFFFF",
  "nightMode": false, "nightBrightness": 8, "nightStartHour": 23, "nightEndHour": 7,
  "gamma": 2.2,
  "autoBrightness": false, "ldrAdcDark": 500, "ldrAdcBright": 3500,
  "ldrGamma": 2.2, "ldrSmoothingMs": 1500, "ldrRaw": 1200,
  "provisioning": false, "provisioningStatus": 0, "provisioningMessage": ""
}
```

| 字段                   | 类型 / 取值                    | 读写 | 默认    | 说明                                                          |
| -------------------- | -------------------------- | -- | ----- | ----------------------------------------------------------- |
| `width` / `height`   | int                        | 只读 | 32 / 8 | 矩阵尺寸，编译期固定                                                  |
| `brightness`         | 0..255                     | 读写 | 64    | **用户亮度**，不去管夜间时段                                            |
| `actualBrightness`   | 0..255                     | 只读 | —     | 真正写进 LED 的亮度 = 夜间时段内 `nightBrightness`，否则 `brightness`；关屏不改它 |
| `power`              | bool                       | 读写 | true  | 面板电源；`false` 时每帧清屏，HTTP 照常服务                                |
| `pin`                | int                        | 只读 | 32    | 数据引脚，编译期常量                                                  |
| `layout`             | string                     | 只读 | —     | 见下方 `layout` 取值表                                            |
| `currentApp`         | string                     | 只读 | —     | 当前应用名                                                       |
| `appDurationMs`      | `0` 或 `>=1000`             | 读写 | 7000  | **全局**轮换间隔；`0` = 不自动轮换                                      |
| `transition`         | string                     | 读写 | slide | 过渡效果名，§8 的表                                              |
| `transitionDirection` | `normal` / `reverse`      | 读写 | normal | 只影响方向敏感的效果                                                  |
| `transitionDurationMs` | 0..3000                  | 读写 | 450   | `0` = 硬切                                                    |
| `transitionEffects`  | string[]                   | 只读 | —     | 全部可选过渡名，**顺序即内部 ID**                                       |
| `timeFormat`         | string                     | 读写 | HH:mm | 见 §5.2 取值表                                                 |
| `dateFormat`         | string                     | 读写 | MM-DD | 见 §5.2 取值表                                                 |
| `showWeekday`        | bool                       | 读写 | true  | 日期页底部 7 点星期条的开关                                             |
| `textColor`          | `#RRGGBB`                  | 读写 | #FFFFFF | **全局文字颜色**。`Time` / `Countdown` 会回落到它，其余应用用自己的颜色（§6.0）      |
| `nightMode`          | bool                       | 读写 | false | 夜间调光开关                                                      |
| `nightBrightness`    | 0..255                     | 读写 | 8     | 夜间时段用的亮度                                                    |
| `nightStartHour`     | 0..23                      | 读写 | 23    | 夜间起点（含）                                                     |
| `nightEndHour`       | 0..23                      | 读写 | 7     | 夜间终点（不含）；`start > end` 表示跨零点                                |
| `gamma`              | 0.5..4.0                   | 读写 | 2.2   | 出帧 gamma 曲线，见下方「调光模型」                                |
| `autoBrightness`     | bool                       | 读写 | false | 光敏电阻自动亮度开关（LDR 分压 → GPIO34），见下方「自动亮度」            |
| `ldrAdcDark`         | 0..4095                    | 读写 | 500   | 校准端点：暗室时的 ADC 原始值（对应**最低**亮度 `nightBrightness`）        |
| `ldrAdcBright`       | 0..4095                    | 读写 | 3500  | 校准端点：亮室时的 ADC 原始值（对应**最高**亮度 `brightness`）；与 `ldrAdcDark` 不能相等，反向接线（dark>bright）自动适配 |
| `ldrGamma`           | 0.5..4.0                   | 读写 | 2.2   | 光照→亮度映射曲线指数（`1.0` = 线性）；暗段展开、亮段压缩，对齐 awtrix-ng |
| `ldrSmoothingMs`     | 0..10000                   | 读写 | 1500  | 光照指数平滑的时间常数 tau（`0` = 不平滑即时跟随）                  |
| `ldrRaw`             | 0..4095                    | 只读 | —     | 最近一次 LDR 原始采样，校准 `ldrAdcDark`/`ldrAdcBright` 的参考       |
| `provisioning`       | bool                       | 只读 | —     | 是否处于配网提示画面                                                  |
| `provisioningStatus` | 0..4                       | 只读 | —     | 0=等待 1=连接中（已不产生）2=成功（已不产生）3=校验失败 4=凭据已保存、重启中 |
| `provisioningMessage`| string                     | 只读 | —     | 最近一次配网校验失败原因（`ssid_required` / 空串）；回到等待态时清空，屏幕上滚动显示 |

`layout` 的三种取值：

| 值                                  | 物理含义                       |
| --------------------------------- | -------------------------- |
| `progressive-8x8-tiles-horizontal` | 4 块 8×8 面板横向并排（当前硬件，默认）    |
| `progressive-horizontal`          | 单条 32 灯带正向                 |
| `zigzag-horizontal`               | 逐行蛇形（横向折返）                 |

夜间判定：只看 `nightMode` 为真且系统时间落在 `[nightStartHour, nightEndHour)` 内。`start > end` 时按跨零点处理——`[23,7)` = 23:00–06:59。时间还没同步（未拿到 NTP）时**不做**夜间降亮。

**自动亮度**（`autoBrightness`，光敏电阻分压 → **GPIO34**，ADC1 与 WiFi 不冲突）：开启后亮度不再按时间段切换，而是跟随环境光——ADC 每 200ms 采样一次，按**时间常数 `ldrSmoothingMs` 做指数平滑**（`alpha = 1-exp(-dt/tau)`，tick 抖动不影响收敛速度）；平滑值在 `[ldrAdcDark, ldrAdcBright]` 归一化后**先过 `ldrGamma` 曲线**（人眼对暗部敏感，线性映射暗段会跳档）、再映射到 `[nightBrightness, brightness]`；变化 ≥2 档才生效，避免环境光微抖导致亮度闪烁。**校准**：开启后看 `GET /display` 的 `ldrRaw`——盖住传感器读一次填 `ldrAdcDark`，台灯直射读一次填 `ldrAdcBright`。接线方向（LDR 在上拉侧还是下拉侧）不影响，`dark > bright` 时映射自动反向。夜间模式的时段判定此时不再生效（`nightBrightness` 只充当映射下限）。映射曲线与平滑模型对齐 awtrix-ng（`src/core/sensing/AutoBrightness.cpp`），校准方式保留本项目的两点实测端点（ng 是固定满量程 + 灵敏度系数，对传感器个体差异不如两点校准直观）。

**调光模型**：面板驱动层亮度恒为 255，`brightness` / `nightBrightness` 由固件在出帧前用**软件分级**实现——每像素先过 gamma 曲线（16-bit 中间值）、再乘亮度、四舍五入回 8-bit，且"点亮的通道永不归零"。效果：

- 低亮度（如夜间 8/255）下暗色不再偏色：通道比例（色相）按 1/65535 分辨率缩放，而不是 8-bit 直除
- `0x001525` 这类暗 UI 色在低亮度下仍可见（至少输出 1 档）
- gamma 补偿 LED 的非线性响应，中低亮度颜色更饱满；`1.0` = 关闭曲线（等价旧固件的线性缩放，但仍保留 16-bit 调光与保底）

### 5.2 PATCH /api/v1/display

增量修改：只传要改的字段，返回完整 `display` 对象。

| 字段                     | 类型     | 范围 / 取值                                                              | 非法时 | 说明                         |
| ---------------------- | ------ | -------------------------------------------------------------------- | --- | -------------------------- |
| `brightness`           | int    | 0..255                                                               | 400 | 用户亮度，立即下发                  |
| `power`                | bool   | —                                                                    | —   | 关屏只是每帧清屏，HTTP 服务不受影响       |
| `appDurationMs`        | uint   | `0`（不自动轮换）或 `>=1000`                                                 | 400 | 全局间隔；单应用可覆盖（§6.7）          |
| `transition`           | string | 见 §8                                                                 | 400 | 名字大小写不敏感                   |
| `transitionDirection`  | string | `normal` / `reverse`                                                 | 400 |                            |
| `transitionDurationMs` | int    | 0..3000                                                              | 400 | `0` = 硬切                  |
| `timeFormat`           | string | `HH:mm` / `HH:mm:ss` / `H:mm` / `h:mmA` / `h:mm:ssA` / `24h` / `12h` | 400 | `24h`=`HH:mm`、`12h`=`h:mmA` 的别名 |
| `dateFormat`           | string | `MM-DD` / `DD.MM` / `YY-MM-DD` / `MM/DD`                             | 400 |                            |
| `showWeekday`          | bool   | —                                                                    | —   | 日期页底部星期条                   |
| `textColor`            | color  | `#RRGGBB` / `RRGGBB` / `[r,g,b]` / `0xRRGGBB`                          | 400 | 改完立即广播给所有应用（含禁用的）          |
| `nightMode`            | bool   | —                                                                    | —   | 关掉后不做夜间降亮                   |
| `nightBrightness`      | int    | 0..255                                                               | 400 | 仅夜间时段生效                    |
| `nightStartHour`       | int    | 0..23                                                                | 400 |                            |
| `nightEndHour`         | int    | 0..23                                                                | 400 |                            |
| `gamma`                | float  | 0.5..4.0                                                             | 400 | 出帧 gamma 曲线；`1.0` = 关闭曲线 |
| `autoBrightness`       | bool   | —                                                                    | 400 | 自动亮度开关；开启后 `brightness`/`nightBrightness` 变为映射区间的**上限/下限** |
| `ldrAdcDark`           | int    | 0..4095，且 ≠ `ldrAdcBright`                                            | 400 | 暗室端点（先开 `autoBrightness` 再看 `ldrRaw` 校准） |
| `ldrAdcBright`         | int    | 0..4095，且 ≠ `ldrAdcDark`                                              | 400 | 亮室端点                         |
| `ldrGamma`             | float  | 0.5..4.0                                                             | 400 | 光照→亮度映射曲线指数（`1.0` = 线性）    |
| `ldrSmoothingMs`       | int    | 0..10000                                                             | 400 | 光照平滑时间常数 tau（`0` = 不平滑）      |

> **行为变更（2026-11-08）**：`nightBrightness` / `nightStartHour` / `nightEndHour` 越界过去是**静默忽略**（返回 200 但值没改），现在统一返回 `400 validationFailed`，`message` 里带键名（该接口不返回 `field`）。"改了没生效"不会再被当成成功。

> ⚠️ 逐字段应用、**没有事务**：如果第 3 个字段校验失败返回 400，前两个字段已经生效。批量修改前请自行保证参数合法。

```http
PATCH /api/v1/display
Content-Type: application/json

{"brightness": 96, "transition": "wave", "transitionDurationMs": 600}
```

### 5.3 GET /api/v1/display/screen

读当前屏幕快照（`32×8 = 256` 个像素），用于 App / 网页实时预览。**默认读「输出帧」——即 `colorGrade` 之后、与物理 LED 同源的画面**（含 gamma、软件调光、夜间模式、自动亮度），不再读分级前的内容帧。

#### 请求

| 参数 / 头 | 取值 | 默认 | 说明 |
| --- | --- | --- | --- |
| `layer`（query） | `output` / `content` | `output` | `output` 所见即所得；`content` 为分级前的原始内容帧，仅供图标布局 / 颜色调试。未知值按 `output` 处理 |
| `If-None-Match`（头） | `"<seq>"` / `W/"<seq>"` / `*` / 逗号分隔多值 | — | 条件请求，命中且帧未变时返回 304，见下 |

> `format=bin` 属 P1，P0 未实现，未知 `format` 一律按 `json` 返回。
> 此端点在 `kRoutes[]` 里 `auth:true`，**304 同样走鉴权**。

#### 200 响应

```json
{"width":32,"height":8,"pixels":[0,0,16711680, ...],"seq":427,"layer":"output"}
```

`pixels` 行优先（`y*width+x`），值是 `0xRRGGBB` 的**十进制**整数（示例 `16711680` = `0xFF0000` 红）。响应约 2.3 KB。

新增字段：

- `seq`：本次快照对应的**出帧序号**。只在 `presentFrame()` 真正推了一帧（`memcmp` 判定输出帧变化）时自增；静态画面序号不变。
- `layer`：实际采用的图层（`output` / `content`）。

旧客户端忽略未知字段即可；**行为变更**：默认图层由内容帧改为输出帧，低亮度 / 夜间模式下预览颜色现在与实物一致（旧版偏亮且色相不符）。

响应头（200 / 304 都带）：

| 头 | 值 | 说明 |
| --- | --- | --- |
| `ETag` | `"427"` | 双引号包住帧序号；200 时取 body 的 `seq`，与像素同源 |
| `X-Frame-Seq` | `427` | 同上，便于不便解析 `ETag` 的客户端 |
| `Cache-Control` | `no-store` | 禁止任何中间缓存 |
| `Access-Control-Expose-Headers` | `ETag, X-Frame-Seq, Cache-Control` | 浏览器 `fetch()` 读自定义头必须显式暴露（见 §1.3） |

#### 304 条件请求

客户端把上次 200 的 `ETag` 原样放进 `If-None-Match` 再请求：

```
GET /api/v1/display/screen HTTP/1.1
If-None-Match: "427"
```

若当前 `screenFrameSeq()` 与之一致 → **`304 Not Modified`，无 body**（固件侧连 JSON 都不拼），仍带上述四个响应头。画面一变化序号自增，下次请求即返回新的 200 与新的 `ETag`。解析兼容 `"427"` / `W/"427"`（弱校验）/ `*`（视为命中）/ 逗号分隔多值，任一值等于当前序号即命中。

> `304` 由 `WebServer::send(304)` 直接发出，会附一个默认的 `Content-Type: text/html`（无 body，客户端忽略即可）。真机实测：`W/` 弱校验、`*`、逗号多值均命中 304，错误 ETag 回 200；无 token 时返回 401 而非 304。

#### 实现约束与轮询建议

- 快照在**唯一出帧点** `presentFrame()` 发布：seqlock（`std::atomic<uint32_t>`，低位 1 = 写入中，`>>1` 为对外帧序号）同时拷出 `previewLeds` / `previewContentLeds` 两份只读快照；HTTP 侧先拷进稳定缓冲再拼 JSON，避免 `RenderScheduler` 独立任务在另一 core 写 `canvas` 时读到半帧。
- 客户端间隔建议 100~250ms 自适应：静态画面（连续 304）退避到 250ms、页面隐藏时暂停（对齐 awtrix-ng `poller()`）；上限 ≤10~12 FPS，避免同步 `WebServer` 每 loop 只处理一次 `handleClient()` 时挤占其它 API 与 `DisplayManager.tick()`。
- 以 `capabilities.preview`（§3.2）为准做能力探测：**`conditional:true` 才发** `If-None-Match`，按 `layers` 决定是否允许切 `content`。
- 设计依据与 SSE / WebSocket 否决理由见 `docs/实时画面预览设计方案.md`。

---

## 6. 应用管理

### 6.0 配置模型（先读这一节）

固件里有一组**槽位（slot）**（当前注册 7 个应用，槽位上限 8），每个槽位挂一个应用实例。槽位只有两个可变属性：**是否启用**、**显示时长覆盖**。所有"应用级"配置都是围绕槽位的这四类数据：

| 数据        | 含义                          | 存在哪                                       | 怎么改                                       |
| --------- | --------------------------- | ----------------------------------------- | ----------------------------------------- |
| **顺序表**   | 轮换顺序（槽位排列）                  | NVS `appsorder/order`（逗号分隔应用名）            | `PUT /apps/order` 的 `order`               |
| **停用表**   | 哪些槽位不参与轮换（全量语义）             | NVS `appsorder/disabled`                  | `PUT /apps/order` 的 `disabled`、`PUT /apps/{name}/enabled` |
| **时长覆盖**  | 该槽位停多久，`0` = 跟随全局           | NVS `appdurs/<app>`                       | `PUT /apps/{name}/duration`               |
| **图标绑定**  | 该槽位用哪个图标（只存名字，不存图）          | NVS `appicons/<app>`                      | `PUT /apps/{name}/icon`                   |
| **应用设置**  | 颜色等，键由应用自己声明                | 各应用自己的 namespace（`dateapp` / `timeapp` / `weather` / `counter` / `countdown`） | `PATCH /apps/{name}/settings`             |

图标文件本身是**另一层**：`/ICONS/<name>.nci`（上传的）+ PROGMEM（内置的）。上传、删除图标不动任何绑定；绑定只存名字，所以"换一套图标"= 换个名字重新绑定，随时能换回去。

**三条解析优先级**（都是逐级回退，永不空指针）：

| 解析对象 | 链路                                                                          |
| ---- | --------------------------------------------------------------------------- |
| 图标   | 绑定名 → `/ICONS/<name>.nci` → 同名内置图标 → 该应用的出厂默认图标 → `ICON` 占位                   |
| 文字颜色 | 应用自己设的颜色 → （**仅 `Time` / `Countdown`**）全局 `textColor` → 该应用出厂色                            |
| 显示时长 | 当前槽位的 `durationMs` → 全局 `appDurationMs`；全局为 `0` 时**不自动轮换**，单应用时长也就无从生效          |

> 只有 `Time` 和 `Countdown` 会跟随全局 `textColor`，因为它们没有自己的主题色。`Date` / `Weather` / `Counter` 都有自己的出厂色，`PATCH /display` 的 `textColor` 不会影响它们——想改它们就改 §6.8 的逐应用设置。

**典型状态组合**：想让 `Cuckoo` 停用但保留图标绑定，`Weather` 单独停 15s —— 这是三个独立请求，不是一次性提交的文档：

```http
PUT /api/v1/apps/order             {"order":["Time","Date","Cuckoo","Weather","Counter"],"disabled":["Cuckoo"]}
PUT /api/v1/apps/Weather/duration  {"durationMs":15000}
PUT /api/v1/apps/Cuckoo/icon       {"icon":"fox_boot"}
```

效果：轮换走 `Time → Date → Weather → Counter`，`Cuckoo` 既不显示也切不过去，但它的图标绑定还在；`Weather` 每次停 15s，其余按全局 7s。

内置应用（当前 7 个）：

| 应用        | 内容                        | 可绑定图标 | 可按键交互     |
| --------- | ------------------------- | --- | --------- |
| `Time`    | 时钟（5 种格式 + 2 个别名）        | 否   | 否         |
| `Date`    | 日期 + 底部 7 点星期条            | 否（页面左侧固定内置图标） | 否         |
| `Cuckoo`  | 全屏动画图标（可绑定任意上传图标）         | 是   | 否         |
| `Counter` | 按键计数器 0..9999            | 否   | **是**：左/右短按 ±1，长按 ±10 |
| `Weather` | 天气图标 + 温度/状况多屏文字          | 是（7 种天气类型各一） | 否         |
| `Countdown` | 目标时刻倒计时（天数 / 小时两种模式）   | 是（无出厂默认，图标固定左侧） | 否         |
| `Wind`    | 风速（kmh/ms/风级/阵风/风向文字）  | 是（8 方位映射表所有单位通用；单图标通道仅无风向时回退；未绑回退内置箭头/出厂飘线） | 否         |

`Counter` 是"应用消费按键"的参考实现：它所在的页面，左右键不再切应用；离开时（`onExit`）把数值落盘。按键优先级见 §12。

`Timer`（倒计时器）**不是轮换名单里的应用**，而是**长按 `SELECT` 进入的模态页面**：不参与轮播/排序/开关，不出现在 `GET /apps` 里；颜色设置仍走 `GET/PATCH /apps/Timer/settings`。页面激活时替代轮换画面，自动轮换暂停，通知覆盖层仍在最上层。

- **进入/退出**：任意页面长按 `SELECT` 进入；页面内**设值态**再长按 `SELECT` 退出回轮换
- **设值**：左/右短按 ±1 分钟、长按 ±10 分钟（范围 1..99），`SELECT` 短按启动；设定的分钟数持久化（NVS `timer`），下次打开沿用
- **倒计时**：`SELECT` 短按暂停/继续，`SELECT` 长按取消回设值；其余键吞掉。暂停时整字闪烁（700ms 亮/300ms 灭），走时冒号**呼吸**（2s 一周期余弦渐变，见下）
- **到时**：发出 `hold` 通知（`TIME UP`，橙色），常驻屏幕直到 `SELECT` 关闭；状态自动回设值页

画面布局：左侧 8×8 **沙漏动画**（5px 宽白色外框，沙色 `#00DFFF`）——8 帧一个漏沙循环（上室沙逐行消减 → 沙粒穿颈 → 下室堆满），倒计时中按 333ms/帧循环播放，设值态定格满沙帧，暂停时冻结当前帧；右侧 `MM:SS` 白色大字。

**冒号呼吸**（时钟页与计时器页共用，实现在 `src/render/ColonBreath.h`）：冒号亮度按余弦曲线 2s 一周期平滑渐暗再渐亮（替代旧的 1Hz 亮/灭硬闪），峰值对齐整秒；缩放前做了 `1/2.2` gamma 预补偿，抵消出帧时 ColorGrade 的 gamma，让观感线性平滑。计时器页的相位锁到剩余时长（整秒剩余时最亮），时钟页锁到真实时刻（`gettimeofday`）。呼吸期间页面以 40 FPS 高刷（`wantsFastRefresh`），带秒的时钟格式（`HH:mm:ss` 等）冒号常亮、维持 10 FPS。

计时跑在 `tick()` 里与页面是否打开无关：退出页面（或开着页面切不动）都挡不住到点通知。

`Countdown`（目标时刻倒计时）是**普通轮换应用**，面向长周期场景（跨年、节假日、deadline），与分钟级的 `Timer` 互补：

- **目标**：本地时间 `"YYYY-MM-DD"` 或 `"YYYY-MM-DDTHH:MM[:SS]"`（`PATCH /apps/Countdown/settings` 的 `target`，`null` 清除），持久化在 NVS `countdown`
- **两种模式**：`"days"` 显示 `"12D"`（剩余天数，向上取整：剩 0.5 天也显示 1D），`"hours"` 显示 `"36H"`；数字最多 3 位（上限 999）
- **画面**：图标（`PUT /apps/Countdown/icon` 绑定，无出厂默认）固定左侧 8px，数字在**剩余 24px（x=8..31）里居中**；没绑图标时数字按整屏 32px 居中
- **状态提示**：未设目标显示 `SET`；目标已设但 NTP 未同步显示 `NTP`；到时后 `END` 以 1Hz 闪烁
- 3×5 字体为此新增了 `D`、`H` 字形

`Wind`（风速）是**普通轮换应用**，数据复用 `Weather` 的拉取链路（Open-Meteo 同一请求带回 `wind_speed_10m` / `wind_gusts_10m` / `wind_direction_10m`），自己不单独发请求：

- **数据源**：`Weather` 自动拉取成功即更新；手动推送走 `PUT /apps/Weather/data` 的可选字段 `windKmh` / `gustKmh` / `windDir`；`Weather` 没数据时本页也显示 `NO DATA`
- **五种单位**（`PATCH /apps/Wind/settings` 的 `unit`）：

| `unit` | 显示示例 | 说明 |
| --- | --- | --- |
| `"ms"`（默认） | `3.4m/s` | 米/秒，一位小数；**出厂默认单位** |
| `"kmh"` | `12km/h` | Open-Meteo 原生单位（10 分钟平均风速） |
| `"beaufort"` | `6F` | 蒲福风级 0..12（WMO 阈值表），"几级风" |
| `"gust"` | `18G` | **阵风**（3s 滑动窗口最大风速）；无阵风数据时回退平均风速 |
| `"dir"` | 方位图标 + `NE` | **风向文字模式**：右侧显示 8 方位缩写 `N`/`NE`/`E`/`SE`/`S`/`SW`/`W`/`NW`（按来向量化，与左侧图标同一扇区）；左侧图标与其他单位一致；无风向数据显示 `NO DIR` |

- **方位图标常驻（所有单位）**：左侧 8px 图标不再区分 `dir` / 非 `dir`——只要 `Weather` 有风向数据（`windDir`），就按来向 `(windDir+22)%360/45` 量化到 8 扇区选图标：该方位绑定图标优先（NCI2 动画逐帧播放），未绑定或绑定文件失效回退固件内置 8 方位箭头（指吹向）；**没有风向数据时**才回退到通用单图标绑定 `PUT /apps/Wind/icon`，仍未绑定则画出厂"三条飘线"位图。两套绑定配置独立保存在 NVS、互不覆盖（详见下方「8 方位图标映射」）
- **紧凑格式**：数字紧跟单位、不带空格；小数点 `.` 用**窄步进 2px**（1 列点 + 1 列间隔），左右各只空 1 列而非默认的 2 列。`3.4m/s` 宽 **21px**，落在右侧 24px 文字区静态居中；带空格的旧写法 `3.4 M/S` 宽 25px，仍会触发滚动。**3x5 字体只有大写字形**，小写单位符号会被自动渲染成大写（`m/s` 实际显示 `M/S`），这是点阵限制而非配置错误
- **画面**：图标固定左侧 8px，文字在剩余 24px 里居中；超宽（如三位数 km/h）自动滚动
- 通用单图标绑定 `PUT /apps/Wind/icon` 现在是**无风向数据时的回退**（有风向时优先走 8 方位映射）；出厂程序位图"三条飘线"是最后的兜底
- `textColor` 出厂青蓝 `#66CCFF`，`null` 回落出厂色；配置持久化在 NVS `wind`

##### 8 方位图标映射（`GET/PUT /api/v1/apps/Wind/icons`，所有单位通用）

所有单位模式下，左侧图标按**风向来向**在 8 个方位间选择（只要 `Weather` 有 `windDir`）；每个方位可绑定图标库里的任意图标（上传的 NCI2 动画或内置图标）。绑定优先，未绑定（或绑定文件被删）回退到**固件内置 8 方位箭头**（箭头指**吹向** = 来向 +180°）。**无风向数据时不走本表**，改由通用单图标 `PUT /apps/Wind/icon` → 出厂飘线兜底。

方位键按气象来向（与 `windDir` 一致），`(windDir + 22) % 360 / 45` 居中量化到 8 扇区：

| 键 | 来向度数 | 含义 | 键 | 来向度数 | 含义 |
| --- | --- | --- | --- | --- | --- |
| `N` | 337.5–22.5 | 北风 | `S` | 157.5–202.5 | 南风 |
| `NE` | 22.5–67.5 | 东北风 | `SW` | 202.5–247.5 | 西南风 |
| `E` | 67.5–112.5 | 东风 | `W` | 247.5–292.5 | 西风 |
| `SE` | 112.5–157.5 | 东南风 | `NW` | 292.5–337.5 | 西北风 |

**GET** 返回完整绑定表：
```json
{"N":null,"NE":"wind_ne","E":null,"SE":null,"S":null,"SW":null,"W":null,"NW":null}
```

**PUT** 部分更新，`null` 或 `""` 解绑该方位回内置箭头；图标必须已在图标库（先上传 `/api/v1/icons/{name}`）：

```json
{"N":"wind_n","SE":"wind_se","SW":null}
```

| 错误 | 状态码 | 说明 |
| --- | --- | --- |
| `invalidJson` / `validationFailed` | 400 | body 非对象 / 空对象 / 未知方位名 / 值不是字符串或 null |
| `iconNotFound` | 404 | 图标名在库里不存在（先上传） |
| `storageError` | 500 | NVS 写入失败 |

返回完整绑定表（同 GET）。绑定表存 NVS `wind/dirIcons`。**优先级**：有风向数据时 8 方位映射先生效（绑定优先、内置箭头回退）；无风向数据才轮到通用 `PUT /apps/Wind/icon`（单图标）、再回退出厂飘线。两套配置独立保留、互不覆盖。

### 6.1 GET /api/v1/apps

```json
{
  "current": "Cuckoo",
  "currentIndex": 2,
  "durationMs": 7000,
  "transition": "slide",
  "transitionDirection": "normal",
  "transitionDurationMs": 450,
  "enabledCount": 4,
  "apps": [
    {"name": "Time",    "enabled": true,  "durationMs": 5000, "icon": null,      "defaultIcon": null},
    {"name": "Date",    "enabled": true,  "durationMs": null, "icon": null,      "defaultIcon": null},
    {"name": "Cuckoo",  "enabled": true,  "durationMs": null, "icon": "fox_boot","defaultIcon": "cuckoo_connected"},
    {"name": "Counter", "enabled": false, "durationMs": null, "icon": null,      "defaultIcon": null},
    {"name": "Weather", "enabled": true,  "durationMs": 15000,"icon": null,      "defaultIcon": null}
  ]
}
```

| 字段             | 说明                            |
| -------------- | ----------------------------- |
| `enabled`      | 是否参与轮换 / 可被切换；禁用的应用保留位置和图标绑定  |
| `enabledCount` | 当前启用的应用数，恒 `>= 1`（不允许全禁）      |
| `durationMs`   | 该应用自己的显示时长；`null` = 跟随顶层 `durationMs`（全局） |
| `icon`         | 用户绑定；`null` = 未绑定             |
| `defaultIcon`  | 出厂默认图标名；`null` = 该 app 没有图标概念 |

> **破坏性变更（2026-11-08）**：`apps` 从 `["Time","Date","Cuckoo"]` 字符串数组改为对象数组。旧客户端需同步修改。

### 6.2 POST /api/v1/apps/next · /api/v1/apps/previous

无请求体。沿启用列表切换一个应用（禁用的自动跳过，带过渡动画），返回完整 `apps` 对象。

### 6.3 PUT /api/v1/apps/active

```json
{"name":"Cuckoo","fast":false}
```

| 字段     | 说明                             |
| ------ | ------------------------------ |
| `name` | 应用名，大小写不敏感；**禁用的应用不能被切换**（404） |
| `fast` | 可选，`true` = 不播过渡直接硬切           |

失败：`404 notFound`（"no such app or app is disabled"）。返回完整 `apps` 对象。

### 6.4 PUT /api/v1/apps/order

一次性写**顺序表 + 停用表**。这是唯一能改顺序的接口；只改开关时用 6.5 更省事。

| 字段         | 类型       | 必填 | 缺省时的行为                    |
| ---------- | -------- | -- | ------------------------- |
| `order`    | string[] | 否  | 不传 = 顺序不变；传了节点必须至少 1 个名字 |
| `disabled` | string[] | **是** | 必须显式给（可以为空数组 `[]`，表示全部启用） |

```json
{"order":["Time","Cuckoo","Counter"],"disabled":["Date"]}
```

语义：

- `order` 是**部分排序**：列在前面的先排，没提到的应用按**当前顺序**追加到末尾。所以 `{"order":["Weather"],"disabled":[]}` = 把 `Weather` 提到第一位，其余不动
- `disabled` 是**全量名单**：只有列进来的被禁用，其余一律启用。`{"disabled":[]}` = 全部启用
- 名字大小写不敏感（`time` = `Time`），必须是 §6.0 表里的 5 个应用之一。报错时 `field` 指向出错的那一侧（`order` 或 `disabled`）
- 同一个名字在 `order` 里出现两次 → 第二次匹配不到未使用的槽位 → `400 validationFailed`（`unknown app in order: X`）
- `order` 给空数组 `[]` → `400 validationFailed`（`order must name at least one app`）。想"只改开关不动顺序"就别传 `order` 这个键
- 不允许把应用全禁 → `400 validationFailed`（"cannot disable all apps"，`field: disabled`）
- **all-or-nothing**：`order` 里有一个名字不认识，或者 `disabled` 触发全禁保护，整个请求回滚——顺序和开关都保持请求前的样子，不会出现"排好了一半"
- 被禁用的当前应用：立即过渡到下一个启用的应用
- 成功后两份名单一起落 NVS（`appsorder` namespace），重启恢复。固件升级多出新应用时，它会追加到顺序末尾并默认启用；NVS 里的旧名单如果含已不存在的应用名，顺序表整表作废（退回固件默认顺序）、停用表只忽略该名字，不会卡死

失败示例：

```json
{"error":{"code":"validationFailed","message":"unknown app in order: Foo","field":"order"}}
```

成功返回完整 `apps` 对象（含新的 `currentIndex`）。

### 6.5 PUT /api/v1/apps/{name}/enabled

只改一个应用的开关，不影响其他应用和顺序。请求体是**裸 JSON 布尔**（不是对象）：

```http
PUT /api/v1/apps/Date/enabled
Content-Type: application/json

false
```

被禁用的应用保留位置和图标绑定，重新启用后一切照旧。禁用最后一个启用的应用 → `400 validationFailed`（"cannot disable the last enabled app"）。成功返回完整 `apps` 对象。

### 6.6 PUT /api/v1/apps/{name}/icon

把**已有**图标绑定到某个 app。这个接口不创建图标，只做引用；图标必须先上传。

路径里的 `{name}` 是 app 名，大小写不敏感（`cuckoo` 也能命中 `Cuckoo`）。

```http
PUT /api/v1/apps/Cuckoo/icon
Content-Type: application/json

{"icon":"fox_boot"}
```

| 请求体                             | 效果                                 |
| ------------------------------- | ---------------------------------- |
| `{"icon":"fox_boot"}`           | 绑定（文件或内置图标都行，如 `{"icon":"Heart"}`） |
| `{"icon":null}` 或 `{"icon":""}` | 解除绑定，回到 `defaultIcon`              |

成功返回完整 `apps` 对象，且画面立即按当前过渡效果切换。

| 失败                     | 状态  | code               |
| ---------------------- | --- | ------------------ |
| app 名不存在               | 404 | `notFound`         |
| 图标没上传过 / 名字非法          | 404 | `iconNotFound`     |
| app 不支持图标（如 Time/Date） | 400 | `validationFailed` |
| NVS 写失败                | 500 | `storageError`     |

### 6.7 PUT /api/v1/apps/{name}/duration

给**单个应用**设置自己的停留时长，覆盖全局 `appDurationMs`。

```http
PUT /api/v1/apps/Weather/duration
Content-Type: application/json

{"durationMs": 15000}
```

请求体也接受裸值：`15000` 或 `null`（与 `{"durationMs":null}` 等价）。

| 值                | 含义                 |
| ----------------- | ------------------ |
| `1000`..`60000`   | 该应用每次停这么久          |
| `0` / `null`      | 清除覆盖，回到跟随全局        |

规则：

- 落 NVS `appdurs/<应用名>`；未设置过的应用启动时按"继承全局"处理
- 轮换计时取 **当前槽位的覆盖 ?? 全局**。全局 `appDurationMs = 0`（不自动轮换）时，再设单应用时长也不会自动切换——手动切页（§6.2/6.3）照常可用
- 改的正好是**当前正在显示**的应用时，计时从这一刻重新开始，不会因为"早就超时"而立刻被切走
- 时长只影响自动轮换节奏，不影响过渡动画时长（那是 `transitionDurationMs`）

| 结果                    | 状态码 |
| --------------------- | --- |
| 成功（返回完整 `apps` 对象）    | 200 |
| 应用不存在                 | 404 `notFound` |
| 值不是 `0`/`null`，也不在 1000..60000 | 400 `validationFailed`（`field: durationMs`） |
| NVS 写失败                | 500 `storageError` |

### 6.8 GET · PATCH /api/v1/apps/{name}/settings

应用的**自身设置**通道：键由各应用自己声明，固件不认识应用的 `{}` 就代表它没有可配置项（目前 `Cuckoo` 如此）。

- `GET` 返回该应用**当前生效的键值**。可能回 `null` —— 含义是"没设过，用回退值"，不是错误
- `PATCH` 是增量：只改传进来的键，其余保持
- 颜色写法（与通知接口一致）：`"#RRGGBB"` / `"RRGGBB"` / `[r,g,b]` / `0xRRGGBB`；`null` = 清除这项覆盖

```http
PATCH /api/v1/apps/Date/settings
Content-Type: application/json

{"textColor":"#00AAFF","weekdayActiveColor":[255,170,0]}
```

#### 各应用支持的键

| 应用        | 键                                                                                                   | 类型    | 可 `null` | `null` 的含义            |
| --------- | ---------------------------------------------------------------------------------------------------- | ----- | ------- | --------------------- |
| `Time`    | `textColor`                                                                                          | color | ✅       | 跟随全局 `display.textColor` |
| `Date`    | `textColor` / `weekdayActiveColor` / `weekdayInactiveColor` / `weekendActiveColor` / `weekendInactiveColor` | color | ✅       | 回到该键的出厂色              |
| `Weather` | `textColor`（温度页 + 手动推送的文字）/ `conditionColor`（状况页）                                                       | color | ✅       | `textColor`→`#FFAA33`；`conditionColor`→按天气类型着色 |
| `Counter` | `textColor`                                                                                          | color | ✅       | 回到 `#00FFAA`          |
| `Timer`   | `textColor`                                                                                          | color | ✅       | 回到 `#FFFFFF`          |
| `Countdown` | `target`（本地时间字符串 `"YYYY-MM-DD"` / `"YYYY-MM-DDTHH:MM[:SS]"`）                                   | string | ✅      | 清除目标（显示 `SET`）   |
| `Countdown` | `mode`（`"days"` / `"hours"`）                                                                        | string | ❌      | —                      |
| `Countdown` | `textColor`                                                                                          | color | ✅       | 跟随全局 `display.textColor` |
| `Wind`    | `unit`（出厂默认 `"ms"`；可选 `"kmh"` / `"ms"` / `"beaufort"` / `"gust"` / `"dir"`）                                         | string | ❌      | —                      |
| `Wind`    | `textColor`                                                                                          | color | ✅       | 回到出厂青蓝 `#66CCFF`     |

> `Countdown` 的 `GET` 响应额外带实时 `remainingSec`（未设目标或 NTP 未同步时为 `null`），前端不用自己算。

出厂色（`null` 回退到这里）：

| 应用        | 键                                          | 出厂色       |
| --------- | ------------------------------------------ | --------- |
| `Time`    | `textColor`                                | 全局 `textColor`（默认 `#FFFFFF`） |
| `Date`    | `textColor`                                | `#00AAFF` |
| `Date`    | `weekdayActiveColor` / `weekendActiveColor` | `#FFAA00` |
| `Date`    | `weekdayInactiveColor` / `weekendInactiveColor` | `#001525` |
| `Weather` | `textColor`                                | `#FFAA33` |
| `Weather` | `conditionColor`                           | 按状况着色：晴 `#FFB000` / 少云 `#D8C070` / 多云 `#9AA4B0` / 雾 `#7A8288` / 雨 `#4499FF` / 雪 `#E8F4FF` / 雷 `#FFDD33` |
| `Counter` | `textColor`                                | `#00FFAA` |
| `Timer`   | `textColor`                                | `#FFFFFF` |
| `Countdown` | `textColor`                              | 全局 `textColor`（默认 `#FFFFFF`） |
| `Wind`    | `textColor`                                | `#66CCFF` |

#### `Date` 的星期条怎么画

日期页底部第 7 行（`y=7`）是 7 组灯珠，**每天占 2 个灯珠、组间空 1 个**，总宽 20 px，居中。颜色由两维决定：

| 位置     | 今天      | 非今天      |
| ------ | ------- | -------- |
| 周一..周五 | `weekdayActiveColor` | `weekdayInactiveColor` |
| 周六、周日  | `weekendActiveColor` | `weekendInactiveColor` |

- 今天是按**周一为起点**算的（内部把 `tm_wday` 的周日=0 转成周一=0），所以周日是最后一组
- `showWeekday=false` 时整条不画，此时这 4 个颜色看不出效果
- 日期文字放得下小图标（≤22 px）时，图标占左侧 8 px，星期条跟着右移居中；否则日期和星期条各自居中占满 32 px

#### 失败语义

| 结果                       | 状态码 |
| ------------------------ | --- |
| 成功（返回该应用**最新**设置）       | 200 |
| 应用不存在                    | 404 `notFound` |
| 键未知 / 颜色格式非法             | 400 `validationFailed`（`message` 里带具体键名，如 `weekdayActiveColor must be #RRGGBB, [r,g,b], 0xRRGGBB or null`；该接口不返回 `field`） |
| NVS 写失败                  | 500 `storageError` |

> ⚠️ 与 `PATCH /api/v1/display` 不同，这个接口**先整体校验再写入**：任何一个键非法，本次请求的所有改动都不生效（含合法的那些）。

### 6.9 天气应用（Weather）

32×8 分左右两半：**左侧 8×8 是天气图标**，**右侧 24 px（x=8..31）是文字**。

| 区域       | 内容                                                     |
| -------- | ------------------------------------------------------ |
| 图标（x 0..7） | 按 WMO 天气码选 8×8 程序位图；绑定了该类型的图标就用绑定图标（可以是 NCI2 动画，按自己的延时表播） |
| 文字（x 8..31） | 多屏：温度页 `12℃` → 状况页 `RAIN`，循环                      |

多屏时序（只有两页时）：

```
温度 2.6s ── 0.6s 上滑 ──> 状况 2.6s ── 0.6s 上滑 ──> 温度 …（周期 6.4s）
```

当前页向上滑出、下一页从底部滑入（位移 8 px）。滑动这 0.6s 内自动把刷新率提到 40 FPS，停留段回落到静态省电。页序固定：**有温度就先温度，状况永远在后**。

单页的情况：只有温度、只有状况，或手动推送了 `text`（`text` 会**完全接管**文字，不再拼温度/状况）。单页放得下（宽度 ≤ 24 px）就居中静态显示，放不下（自定义长文字）退回横向滚动。

温度固定**摄氏度**，取整显示（`12.4 → 12`，`-3.6 → -4`）。`℃` 是合成出来的：数字 + 2×2 实心度圈 + `C`（3×5 小字体没有 ℃ 字形），整体宽 7 px，滑动时单位跟着数字一起动，不会拆开。

两种兜底画面：完全没数据 → 滚动 `NO DATA`（暗色 `#332211`）；有数据但既没温度也没状况码 → 滚动 `N/A`。

图标按 7 种天气类型分别绑定：`sun` / `suncloud` / `cloud` / `fog` / `rain` / `snow` / `storm`。每种可以指向图标库里的任意图标（上传的 NCI2 动画，或内置的 `weather_rain` 等），未绑定的类型用固件内置程序位图；绑定的文件被删掉也会自动回退，不会黑屏。

WMO 天气码 → 类型映射（`code` 不在下表的一律按 `cloud` 处理）：

| 类型        | 显示词      | WMO 码                                      |
| --------- | -------- | ------------------------------------------ |
| `sun`     | `CLEAR`  | 0, 1                                       |
| `suncloud` | `PCLOUDY` | 2                                         |
| `cloud`   | `CLOUDY` | 3（以及所有未列出的码）                               |
| `fog`     | `FOG`    | 45, 48                                     |
| `rain`    | `RAIN`   | 51, 53, 55, 56, 57, 61, 63, 65, 66, 67, 80, 81, 82 |
| `snow`    | `SNOW`   | 71, 73, 75, 77, 85, 86                     |
| `storm`   | `STORM`  | 95, 96, 99                                 |

数据来源两条，可以混用：

- **自动拉取**：Open-Meteo（免费、无需 API key）。需要先写入经纬度并打开 `autoUpdate`，之后按 `intervalMin`（默认 10 分钟）周期 HTTPS 拉取；**失败后 60s 就重试**，不等完整周期
- **手动推送**：`PUT .../data` 立即生效，适合已有 HA / 脚本聚合天气的场景；下一次自动拉取成功后会覆盖它

数据本身不持久化（重启后等下一次拉取/推送），配置持久化在 NVS `weather` namespace。拉取是**非阻塞**的：HTTPS 请求（含 TLS 握手）跑在独立 FreeRTOS 任务里（钉 core 0、上限 4s、同一时刻只允许一个请求在飞），画面渲染与 HTTP 服务器全程不受影响。

#### GET /api/v1/apps/Weather

```json
{
  "lat": 39.9042, "lon": 116.4074,
  "autoUpdate": true, "intervalMin": 10,
  "temp": 12.4, "code": 61, "condition": "RAIN",
  "windKmh": 14.2, "gustKmh": 21.0, "windDir": 225,
  "text": null,
  "source": "fetch",
  "updatedAgoSec": 125,
  "lastFetchOk": true, "lastError": null,
  "icons": {
    "sun": null, "suncloud": null, "cloud": "cloud_anim",
    "fog": null, "rain": "rain_drop", "snow": null, "storm": null
  }
}
```


| 字段                            | 说明                                                                                     |
| ----------------------------- | -------------------------------------------------------------------------------------- |
| `temp` / `code` / `condition` | 无数据时为 `null`；`condition` 是英文短词（`CLEAR`/`PCLOUDY`/`CLOUDY`/`FOG`/`RAIN`/`SNOW`/`STORM`） |
| `windKmh`                     | 风速 km/h（Open-Meteo `wind_speed_10m`，10 分钟平均），无数据为 `null`；`Wind` 应用读这个字段       |
| `gustKmh`                     | 阵风 km/h（Open-Meteo `wind_gusts_10m`，3s 滑动窗口最大值），无数据为 `null`                        |
| `windDir`                     | 风向角度 0..360（Open-Meteo `wind_direction_10m`，气象惯例 = 风的**来向**，0=北 90=东），无数据为 `null` |
| `text`                        | 手动推送的自定义文字（覆盖自动拼接的显示内容），无则 `null`                                                      |
| `source`                      | `none` / `manual` / `fetch`                                                            |
| `updatedAgoSec`               | 数据距现在多少秒，无数据为 `null`                                                                   |
| `lastFetchOk` / `lastError`   | 最近一次自动拉取结果与失败原因（诊断用）。取值：`begin failed`、`http <状态码>`、`empty body`、`json:<错误> len=<字节数>`（解析失败）、`no temp field len=<字节数>`（解析成功但缺字段） |
| `icons`                       | 7 种天气类型 → 绑定的图标名；`null` = 未绑定，用内置程序位图 |

#### PUT /api/v1/apps/Weather/config

部分更新：只改传进来的键，返回完整天气对象。

```json
{"lat": 39.9042, "lon": 116.4074, "autoUpdate": true, "intervalMin": 10}
```

| 字段            | 类型      | 默认    | 约束与语义                                               |
| ------------- | ------- | ----- | --------------------------------------------------- |
| `lat` / `lon` | number  | —     | 必须**成对**出现（只给一个 → 400）；lat -90..90、lon -180..180 |
| `autoUpdate`  | bool    | false | 打开后**立刻**排一次拉取，不等 `intervalMin`                     |
| `intervalMin` | int     | 10    | 1..180 分钟；只影响成功后的下一次拉取；失败固定 60s 后重试                  |

"已配置位置"的判定：`lat`/`lon` 有任意一个非 0 且都在合法范围内。所以 `(0, 0)`（几内亚湾）会被当成**未配置**，不会去拉——想用该坐标只能配个 `0.0001`。

失败一律 `400 validationFailed`（`message` 为 `lat -90..90 / lon -180..180 (paired), intervalMin 1..180`），包括：类型不对、经纬度孤单、范围越界、NVS 写失败。

#### PUT /api/v1/apps/Weather/data

手动推一条数据，立即成为当前显示（`source` 变 `manual`，`updatedAgoSec` 归零）：

```json
{"temp": 12.5, "code": 61, "text": "RAIN 12C"}
```

| 字段     | 类型     | 说明                                                          |
| ------ | ------ | ----------------------------------------------------------- |
| `temp` | number | 摄氏度，可负/可小数；显示时取整（`12.4 → 12`、`-3.6 → -4`）                   |
| `code` | int    | WMO 天气码 0..99，决定图标与状况词；越界按"无状况"处理（只显示温度）                     |
| `text` | string | **≤48 字节**（UTF-8，中文约 16 字）。给了它就给完全接管文字，温度/状况都不再拼；显式给空串 `""` 表示清掉自定义文字 |
| `windKmh` | number / null | 风速 km/h（≥0），供 `Wind` 应用显示；`null` 清除（Wind 回落 `NO DATA`） |
| `gustKmh` | number / null | 阵风 km/h（≥0），`Wind` 的 `"gust"` 单位读它；`null` 清除 |
| `windDir` | number / null | 风向角度 0..360（风的来向，0=北 90=东），`Wind` 的 `"dir"` 模式读它；`null` 清除 |

字段至少给一个，否则 `400 validationFailed`（`at least one of temp/code/text/windKmh/gustKmh/windDir required`）。推送**不改**经纬度、`autoUpdate`、`intervalMin`，也不影响下一次自动拉取（成功后会覆盖这次的手动数据）。

#### POST /api/v1/apps/Weather/refresh

立即触发一次自动拉取。异步语义：接口立刻返回 `200`（完整天气对象），真正的 HTTPS 请求在下一次主循环 tick 发出，随后用 `GET /apps/Weather` 轮询 `updatedAgoSec` / `lastFetchOk` 看结果。

未开 `autoUpdate` 或没配经纬度 → `400 validationFailed`。同一时刻只允许一个请求在飞，重复调不会叠加。

#### PUT /api/v1/apps/Weather/icons

按天气类型绑定图标。部分更新，键是 7 种类型之一，值是图标名或 `null`（解绑回内置位图）：

```json
{"rain": "rain_drop", "sun": null}
```

| 失败 | 状态 | code |
|---|---|---|
| 类型名不认识（不是 sun/suncloud/cloud/fog/rain/snow/storm） | 400 | `validationFailed` |
| 值不是字符串或 null | 400 | `validationFailed` |
| 图标库里没有这个图标（须先上传，或用内置名如 `weather_rain`） | 404 | `iconNotFound` |
| NVS 写失败 | 500 | `storageError` |

成功返回完整天气对象（含新的 `icons`）。注意与 `PATCH /display` 一样**逐项应用、没有事务**：批量提交时若某一项失败，前面已生效的不会回滚。

### 6.10 GET /api/v1/icons

```json
{
  "builtin": {"icons": [
    {"name": "Heart",      "width": 8, "height": 8, "frames": 1},
    {"name": "SpinnerGIF", "width": 8, "height": 8, "frames": 6}
  ]},
  "stored": {"icons": [
    {"name": "fox_boot", "width": 32, "height": 8, "frames": 12,
     "frameMs": 80, "vartime": true, "format": "nci2-rgb565-vartime"}
  ]}
}
```

- `builtin` 是烧在 PROGMEM 里的，删不掉。当前共 10 个：`Heart`、`SpinnerGIF`、`boot`（内置开机动画，32×8×20 帧 VARTIME，~1.5s），以及 7 个天气图标 `weather_sun` / `weather_suncloud` / `weather_cloud` / `weather_fog` / `weather_rain` / `weather_snow` / `weather_storm`（单帧 8×8，可作为天气绑定的默认值）
- **保留名 `boot`**：上传名为 `boot` 的图标（`PUT /api/v1/icons/boot`）会**替换开机动画**——开机时按 `/ICONS/boot.nci` → 内置 `boot` 动画 → 程序动画 三层解析播放，删除该文件即回到内置动画。开机动画的规则与正常显示不同：
  - **循环播放直到网络就绪**：动画一直循环，WiFi 连上后**先把当前这一轮播完**，再**滚一遍 IP 地址**（15 px/s 从右向左滚出屏；放得下则居中停 2s），随后进入正常显示；连接失败进配网时动画直接停止
  - **固定亮度 60、不做 gamma**：开机画面绕过颜色分级管线（夜间模式、亮度设置、gamma 设置一律不生效），灯珠看到的就是 NCI 里直写的颜色
  - **动画在独立任务播放**：WiFi 连接（最长 ~10s）等 setup 阻塞段画面不会冻住
- `stored` 是按目录实时扫描的，头部损坏的文件会被跳过（不报错）
- 绑定图标时把 `builtin` 和 `stored` 的名字合起来给用户选

### 6.11 PUT /api/v1/icons/{name}

上传原始 NCI2 字节流。**这是整个 API 里唯一非 JSON 的请求**。

```http
PUT /api/v1/icons/fox_boot
Content-Type: application/octet-stream

<binary NCI2 data>
```

| 约束 | 值                                           |
| -- | ------------------------------------------- |
| 名字 | 1..31 字符，只允许 `A-Z a-z 0-9 _ -`，不带 `.nci` 后缀 |
| 体积 | ≤ 32768 字节                                  |
| 内容 | 必须是合法 NCI2（见 §7），头部 / 长度校验不过会被拒             |

成功：

```json
{"ok":true,"name":"fox_boot"}
```

行为说明：

- **同名上传 = 覆盖内容**。如果该图标正被某个 app 绑定，绑定关系不变、缓存自动失效，下一帧就是新画面。
- **上传期间画面持续刷新（双层防护）**：framework 的 `WebServer` 收 raw body 时阻塞在 `client.readBytes(1436)`（body 凑不满缓冲区要等满 Stream 超时，默认 1s；`send()` 会把连接超时改成 5s，keep-alive 复用时更长），期间主循环不跑、逐块 `pump()` 也插不进帧。① 派生 `RawWebServer` 在 `RAW_START` 把 socket 读超时压到 **120ms**、`RAW_END` / `RAW_ABORTED` 恢复 `HTTP_MAX_SEND_WAIT`（对齐 awtrix-ng 的做法，必须用 `Stream::setTimeout` 限定名，因为 `WiFiClient::setTimeout` 的单位是**秒**）；② `RAW_START`..`RAW_END` 由独立渲染任务以 40 FPS 托管出帧，托管期间 `pump()` 让位避免并发写画布；收完后先恢复超时、归还画布所有权再做落盘校验，避免与 `IconCache` 失效并发。任务创建失败时自动退回逐块 `pump()` 兜底。
- 校验在收完整个文件后一次性做（magic / 尺寸 / 帧数 / 声明长度），失败则临时文件丢弃、旧文件不受影响。

错误：`413 payloadTooLarge`、`400 validationFailed`（含 `NCI file size mismatch` 等具体原因）、`500 storageError`。

```bash
curl -X PUT --data-binary @fox_boot.nci \
     -H "X-Auth-Token: $TOKEN" \
     http://NeoClock_a1b2c3.local/api/v1/icons/fox_boot
```

### 6.12 DELETE /api/v1/icons/{name}

```json
{"ok":true}
```

只删 `stored`（内置图标删不掉）。**删除会自动解绑**：绑定了这个图标的 app 立即回到 `defaultIcon`，NVS 里的绑定一并清掉，不会留下解析不到的名字。不存在 → `404 notFound`。

---

## 7. 图标文件格式（NCI2）

只有 NCI2，NCI1 已废弃（旧文件会报 `bad NCI magic (NCI2 required)`，需重新上传）。

```
┌─────────────── 12 字节 Header ───────────────┐┌─ 可选延时表 ─┐┌──── 像素数据 ────┐
" N C I 2 " w  h  fc flags  frameMs  reserved  d0 d1 ... dN      px...
```

| 偏移 | 类型      | 字段         | 说明                                                   |
| -- | ------- | ---------- | ---------------------------------------------------- |
| 0  | char[4] | magic      | `"NCI2"`                                             |
| 4  | u8      | width      | 1..32                                                |
| 5  | u8      | height     | 1..8                                                 |
| 6  | u8      | frameCount | 1..60                                                |
| 7  | u8      | flags      | bit0 `0x01` RGB565（必须置位）、bit1 `0x02` 有逐帧延时表（VARTIME） |
| 8  | u16 LE  | frameMs    | 非 VARTIME 时的帧间隔；`0` = 默认 200ms；否则必须 `>= 30`          |
| 10 | u16 LE  | reserved   | 填 0                                                  |

- **延时表**（仅 `flags & 0x02`）：`frameCount` 个 `u16 LE`，每帧停留毫秒数
- **像素**：`frameCount × width × height` 个 `u16 LE` RGB565，行优先
  - 位布局 `RRRRRGGGGGGBBBBB`，即 `r=(v>>11)&31`、`g=(v>>5)&63`、`b=v&31`
  - **`0x0000` 表示透明**（不画这个像素，保留底色）
- 文件总长度必须精确等于 `12 + 延时表 + 像素`，否则上传被拒

单帧最大字节数：`32 × 8 × 2 = 512`；60 帧 + 延时表约 30.8 KB，刚好在 32 KB 上限内。

生成工具：`tools/icon-converter/index.html`（浏览器本地转换 PNG/GIF → NCI2，可直接上传）。

---

## 8. 过渡效果

`transition` 字段取值（也是 `capabilities.transitions` 数组的顺序，索引即内部 ID）：

| ID | 名称         | ID | 名称        | ID | 名称          |
| -- | ---------- | -- | --------- | -- | ----------- |
| 0  | `random`   | 8  | `blink`   | 16 | `flash`     |
| 1  | `slide`    | 9  | `reload`  | 17 | `diamond`   |
| 2  | `dim`      | 10 | `fade`    | 18 | `wave`      |
| 3  | `zoom`     | 11 | `cover`   | 19 | `rain`      |
| 4  | `rotate`   | 12 | `uncover` | 20 | `melt`      |
| 5  | `pixelate` | 13 | `split`   | 21 | `interlace` |
| 6  | `curtain`  | 14 | `blinds`  | 22 | `none`      |
| 7  | `ripple`   | 15 | `blocks`  |    |             |

- `random`：每次切换随机挑一个，切换开始时解析一次，不会中途跳变
- `none`：直接硬切
- `transitionDirection: reverse` 只影响方向敏感的效果（slide / cover / uncover / wave / rain / melt / rotate / interlace）

---

## 9. 通知

滚动文字覆盖层，优先级高于应用内容，不打断应用轮换。

**队列模型**：1 条在播（active）+ 最多 6 条待播（FIFO）。

- 默认新通知**排队**，当前播完（时长到 / 滚动完 / `DELETE` / `SELECT` 短按关闭）自动接下一条
- `priority:"high"` 打断当前**非 hold** 通知：被打断的回**队首**，之后续播；当前是 `hold` 时高优先级排**队首**
- `name` 非空时**去重更新**：active 或队列里已有同名 → 原位更新（active 重启滚动，队列保持位置），不新增条目。定时推送"最新值"类消息（如每 5 分钟推一次天气）不会越堆越多
- `ttlMs`：排队最长存活时间（从入队起算），过期丢弃；`0` = 不过期。在播的 active 不受 ttl 影响
- 队列满（6 条）再发 → `409 queueFull`

> ⚠️ 与旧版的差异：旧版新通知**立即替换**当前通知；现在默认排队，要旧行为请加 `priority:"high"`。

### 9.1 GET /api/v1/notifications

```json
{
  "active": true,
  "name": "天气", "text": "今天有雨", "durationMs": 5000, "hold": false,
  "priority": "normal",
  "queuedCount": 2,
  "queue": [
    {"name":"", "text":"第二个", "durationMs":5000, "hold":false, "priority":"normal", "ttlMs":0, "ageMs":1200},
    {"name":"timer", "text":"TIME UP", "durationMs":5000, "hold":true, "priority":"normal", "ttlMs":0, "ageMs":3000}
  ]
}
```

未激活时 `active:false`（active 相关字段不返回）；`queue` 恒存在（可能为空数组）。队列项的 `ageMs` 是已排队时长。

### 9.2 POST /api/v1/notifications

| 字段           | 类型                   | 必填 | 说明                                           |
| ------------ | -------------------- | -- | -------------------------------------------- |
| `text`       | string               | ✅  | 1..160 字节（UTF-8，中文约 53 字）                    |
| `name`       | string               |    | 通知名称；非空时用于**去重更新**（同名原位替换）           |
| `durationMs` | uint                 |    | 显示时长；`0` = 滚动完自动结束；`>=500`，默认 5000，上限 600000 |
| `textColor`  | string / array / int |    | `"#RRGGBB"` / `[r,g,b]` / `0xRRGGBB`，默认白色    |
| `hold`       | bool                 |    | `true` = 一直显示直到 DELETE，忽略 `durationMs`       |
| `priority`   | string               |    | `"normal"`（默认）/ `"high"`；`"high"` 打断非 hold 的当前通知 |
| `ttlMs`      | uint                 |    | 排队过期毫秒数；`0` = 不过期（默认）；非零须 `>= 1000`         |

```json
{"text":"今天有雨","name":"天气","durationMs":5000,"textColor":"#FFCC00"}
```

返回与 `GET` 相同的状态对象。队列满返回 `409 queueFull`。

### 9.3 DELETE /api/v1/notifications/active

关闭当前通知（自动弹出下一条），`{"ok":true}`。没有活动通知也返回成功（幂等）。

### 9.4 DELETE /api/v1/notifications/queue

清空待播队列（不影响在播的 active）：`{"ok":true,"removed":2}`。

带 `?name=xxx` 只删队列里同名的条目：`DELETE /api/v1/notifications/queue?name=weather`，`removed` 为实际删除条数。

---

## 10. 典型流程

```
① GET  /api/v1/capabilities        → 确认尺寸、图标上限、过渡名表
② PUT  /api/v1/icons/fox_boot      → 上传图标进库
③ GET  /api/v1/icons               → 列表里看到 fox_boot
④ PUT  /api/v1/apps/Cuckoo/icon    → {"icon":"fox_boot"} 绑定
⑤ GET  /api/v1/apps                → 确认 icon 字段已生效（重启后依然在）
```

换一套图标：重复 ②（换个名字）→ ④ 指向新名字。想同时保留两套，两份文件都留着，只改绑定即可。

---

## 11. 配网页路由（非 /api）

由 `lib/esp-webserver` 提供，供设备自身配网页面使用，不受 `/api/v1` 鉴权保护：

| 方法   | 路径           | 说明                                                                                               |
| ---- | ------------ | ------------------------------------------------------------------------------------------------ |
| GET  | `/`          | 配网页面（gzip 内嵌）                                                                                    |
| GET  | `/scan`      | 扫描附近 WiFi：`{"networks":[{"ssid":..,"rssi":..},...]}`；**同步扫描期间由独立渲染任务托管出帧，画面不冻结** |
| POST | `/connect`   | `{"ssid":..,"password":..}` → 保存凭据并重启，成功 `200 {"ok":1,"rebootRequired":true}`，失败 400 `ssid_required`。**不做运行时连接**，详见下方「凭据生效方式」 |
| GET  | `/status`    | 连接状态：`{"state":0..3,"ip":"...","message":"...","rebooting":true}`；`message` 仅在校验失败时有值（`ssid_required`），`rebooting` 仅在重启倒计时内出现 |
| GET  | `/restart`   | 重启设备                                                                                             |
| GET  | `/ipaddress` | 返回当前 IP                                                                                          |
| GET  | `/ui/notify` | **通知推送卡片**（内嵌网页）：表单发通知、实时查看 active/队列、关闭/清空；页面无鉴权，API 调用在页内填 token 完成 |
| GET  | `/update`    | **OTA 固件升级页**（内嵌网页）：上传 PlatformIO 产物 `firmware.bin`，页内进度条，屏幕同步显示 OTA 进度，完成后自动重启；页面无鉴权，POST 上传走 `X-Auth-Token` |
| POST | `/update`    | OTA 固件上传（multipart 字段名任意），成功 `200 {"ok":true}` 后自动重启。镜像头预检（魔数 / chipId / app-desc，对齐 awtrix-ng）：不是 ESP32 OTA 固件返回 `400 wrongImage`（一个字节都不写 flash）；写入失败 `500 updateFailed` |

`state`：0=空闲/未连接 1=连接中 2=已连接 3=失败。改凭据流程重启后生效，`/connect` 只产生 3（`ssid_required`）；1 与 2 不再由 `/connect` 触发，保留枚举兼容。

#### 凭据生效方式（对齐 awtrix-ng）

**改 WiFi 凭据必须重启才生效**，不在运行时做 `WiFi.begin()` 热切换。完整时序：

1. 网页 `POST /connect {"ssid","password"}` → 只校验 `ssid` 非空（开放网络允许空密码），把凭据写入 **ESP-IDF 的 STA NVS 配置**（`esp_wifi_set_config(WIFI_IF_STA, ...)`）。
2. 设备返回 `200 {"ok":1,"rebootRequired":true}`，同时触发屏幕 `REBOOT` 提示；主循环继续正常出帧，**约 1.5s 后** `ESP.restart()`（留出 HTTP 响应发完 + 屏幕刷出提示的时间）。倒计时内重复提交幂等返回、不重置计时器。
3. 重启走既有开机流程：`startWiFi()` 用 `esp_wifi_get_config()` 读回新凭据 → `WiFi.begin()` → 连上后播完开机动画、滚一遍新 IP；连不上（超时 10s）则回到 AP 配网态，屏幕 `SETUP` 可重新配，凭据不回滚、不清空。
4. 前端配网页提交成功后**不再轮询 `/status` 等连接结果**（设备重启时 AP 会消失、轮询必然失败），直接显示「配置已保存 / 设备正在重启」，提示用户重启后到路由器网络下访问设备。

配套说明：

- `persistent` 请求字段已移除：重启模型下「不保存凭据」没有意义，一律持久化。
- `/connect` 的 `202` 改为 `200`（不再是「连接中」而是「已保存待重启」）；`rebootRequired:true` 是新增的成功标志。
- 与 awtrix-ng 的差异：ng 提交后既不立即连也不立即重启，靠 AP 后台每 30s 用新凭据重连、连上才重启（或用户手动 Reboot）；本项目按「保存后立即重启」实现，**不做后台自愈重试**，也不加 AP 态准入白名单，配网路由保持开放。
- 顺带修三个会让该流程失效的边界：① 开放网络（空密码）在 `startWiFi()` 曾被 `strlen(_pass)` 判断跳过、永远连不上，现在只校验 ssid、空密码传 `nullptr`；② 凭据拷贝 `memcpy` 预留 1 字节结尾 `0`，避免恰好填满 32/64 字节时开机 `strlen` 越界；③ `setAPmode()` 调过 `WiFi.persistent(false)`，而凭据全靠 `esp_wifi_set_config()` 写 NVS 才能在重启后读回——`persistStationConfig()` 显式调用 `esp_wifi_set_storage(WIFI_STORAGE_FLASH)` 兜底，不依赖「`persistent(false)` 只在 `wifiLowLevelInit()` 首次执行时切 `WIFI_STORAGE_RAM`」这一隐晦时序，杜绝凭据只写 RAM、重启即丢。

#### 配网屏幕显示反馈

配网画面只有一行 3×5 文字可用（底行留给扫描灯），所以**短状态字与详细信息分时复用**：进入某状态先停留 1.4s 显示状态字，之后循环滚动补充信息（22 px/s，放得下则居中常显）。

| 状态 | 状态字 | 滚动补充信息 | 底行 |
| --- | --- | --- | --- |
| 等待配网（AP） | `SETUP`（橙蓝交替闪烁） | `softAPIP` + 空格 + AP SSID，例如 `192.168.4.1 NeoClock_a1b2c3` | 蓝色扫描灯慢速游走 |
| 凭据已保存 / 重启中 | `REBOOT`（绿） | `SAVED RESTARTING` | 整行绿色，约 1.5s 后设备重启（不自动切回） |
| 校验失败（ssid 为空） | `FAIL`（红闪） | `ssid_required`→`NO SSID`、其它→原始 message、无→`RETRY` | 整行红色虚线，5.2s 后回等待态 |

说明：改凭据改为「保存即重启」后，运行时**不再产生** `CONN`（连接中）与 `OK`（成功 + 滚新 IP）两态——连接结果由开机流程承担（播完动画滚一遍 IP）。对应枚举值 1/2 保留兼容但不再触发。

补充行为：

- 配网画面同样走 `updateActualBrightness()`，跟随自动亮度 / 夜间模式 / gamma，不再固定亮度。
- `GET /api/v1/display` 的只读字段 `provisioning` / `provisioningStatus` / `provisioningMessage` 可回读当前状态，便于脚本判断（`provisioningStatus` 现为 0..4）。
- **不再有运行时热切换**：连接成功不再同步 `ServerManager.isConnected` / `myIP`、AP 也不会在成功后 2s 关闭——这些由重启后的开机流程统一处理（`setup()` 重新赋值并滚 IP）。
- 运行中 WiFi 断开且不在配网画面时，右下角 `(31,7)` 显示呼吸红点；左右键同时按住 3s 可擦除 WiFi 配置并重启进配网（§12）。
- 开机阶段仍按既有流程：独立动画任务循环播放，连上后滚一遍 IP 再收尾；这段画布归动画任务独占，不显示上述配网状态。

---

## 12. 物理按键

三个键，低电平有效（GPIO 到 GND，`INPUT_PULLUP`）：

| 键       | GPIO | 短按（<1s）           | 长按（≥1s）              |
| ------- | ---- | ------------------ | --------------------- |
| Left    | 25   | 上一个应用（跳过已禁用的）      | 亮度 `-25`（最低到 10）      |
| Select  | 26   | 开关屏幕（`power` 取反）   | 进入计时器页（页内空闲时再长按退出） |
| Right   | 27   | 下一个应用（跳过已禁用的）      | 亮度 `+25`（最高 255）      |

分发优先级（`DisplayManager::handleButton`，从上到下，命中即停）：

1. **通知**：有滚动通知时 `Select` 短按 = 关掉通知（其余键继续往下走）
2. **关屏态**：`power=false` 时只认 `Select`（短按开屏、长按开屏并进计时器页），其他键忽略，避免黑屏下误操作
3. **计时器页**：页面激活时按键全归它——`SELECT` 长按两级语义：计时/暂停中 = 取消，设值态 = 退出页面。未消费的键吞掉，不切页
4. **当前应用**：应用可以消费按键（`Counter` 就靠这条：左右短按 ±1、长按 ±10，不切页）。消费了就不再往下
5. **全局默认**：上表动作

组合键：**左右同时按住 3 秒** → 擦掉 WiFi 配置并重启进配网（屏幕先显示 `RST`）。防抖 35ms，长按阈值 1s。

---

## 13. 全量配置快照

一次拿全设备状态（三个 GET 拼起来），适合做备份/迁移脚本：

```bash
curl -s http://NeoClock_a1b2c3.local/api/v1/display   > display.json
curl -s http://NeoClock_a1b2c3.local/api/v1/apps      > apps.json
curl -s http://NeoClock_a1b2c3.local/api/v1/apps/Weather > weather.json
```

典型设备的完整状态（省略图标库与屏幕帧）：

```json
{
  "display": {
    "brightness": 64, "actualBrightness": 8, "power": true,
    "appDurationMs": 7000, "textColor": "#FFFFFF",
    "transition": "slide", "transitionDirection": "normal", "transitionDurationMs": 450,
    "timeFormat": "HH:mm", "dateFormat": "MM-DD", "showWeekday": true,
    "nightMode": true, "nightBrightness": 8, "nightStartHour": 23, "nightEndHour": 7
  },
  "apps": {
    "current": "Time", "enabledCount": 4,
    "apps": [
      {"name": "Time",    "enabled": true,  "durationMs": null,   "icon": null,      "defaultIcon": null},
      {"name": "Date",    "enabled": true,  "durationMs": null,   "icon": null,      "defaultIcon": null},
      {"name": "Cuckoo",  "enabled": false, "durationMs": null,   "icon": "fox_boot","defaultIcon": "cuckoo_connected"},
      {"name": "Counter", "enabled": true,  "durationMs": null,   "icon": null,      "defaultIcon": null},
      {"name": "Weather", "enabled": true,  "durationMs": 15000,  "icon": null,      "defaultIcon": null}
    ]
  },
  "weather": {
    "lat": 39.9042, "lon": 116.4074, "autoUpdate": true, "intervalMin": 10,
    "temp": 12.4, "code": 61, "condition": "RAIN",
    "icons": {"rain": "rain_drop"}
  }
}
```

这份快照还原成配置（注意顺序：先图标、再绑定、再轮换、最后逐应用设置）：

```bash
B=http://NeoClock_a1b2c3.local/api/v1
curl -X PUT --data-binary @fox_boot.nci $B/icons/fox_boot
curl -X PUT -H 'Content-Type: application/json' -d '{"icon":"fox_boot"}'        $B/apps/Cuckoo/icon
curl -X PUT -H 'Content-Type: application/json' -d '{"disabled":["Cuckoo"]}'     $B/apps/order
curl -X PUT -H 'Content-Type: application/json' -d '{"durationMs":15000}'        $B/apps/Weather/duration
curl -X PUT -H 'Content-Type: application/json' -d '{"textColor":"#FFAA33"}'    $B/apps/Weather/settings
curl -X PUT -H 'Content-Type: application/json' -d '{"rain":"rain_drop"}'        $B/apps/Weather/icons
curl -X PUT -H 'Content-Type: application/json' -d '{"N":"wind_n","SE":"wind_se"}' $B/apps/Wind/icons
curl -X PATCH -H 'Content-Type: application/json' -d '{"unit":"dir"}'           $B/apps/Wind/settings
curl -X PATCH -H 'Content-Type: application/json' -d '{"nightMode":true,"nightBrightness":8}' $B/display
```

---

## 变更记录

| 日期         | 变更                                                                                                                                                                                                                              |
| ---------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| 2026-12-07 | **实时画面预览 P0（方案 C 落地，行为变更）**：`GET /api/v1/display/screen` 数据源由内容帧 `contentLeds` 改为**输出帧** `leds`（与物理屏同源，含 gamma / 软件调光 / 夜间 / 自动亮度）。`presentFrame()` 唯一出帧点用 seqlock（`std::atomic<uint32_t> previewSeq`，低位 1 = 写入中，`>>1` 为对外帧序号）发布两份只读快照 `previewLeds` / `previewContentLeds`；`getScreenJson(layer, seqOut)` 先拷进 `snapshotBuf` 再经同布局 `previewCanvas.toJson()` 输出，避免独立渲染任务在另一 core 写 `canvas` 时读到半帧。新增 `?layer=output\|content`（默认 `output`，`content` 供调试）；200 体追加 `seq` / `layer`，响应头带 `ETag: "<seq>"` / `X-Frame-Seq` / `Cache-Control: no-store` / `Access-Control-Expose-Headers`；带 `If-None-Match` 且序号未变 → **304 无 body**（兼容 `W/` 弱校验 / `*` / 逗号多值），静态画面固件侧不再拼 2.3 KB JSON。`collectHeaders` 补登记 `If-None-Match`（否则条件请求静默退化为全量 200）；`/capabilities` 追加 `preview` 声明段（`layers` / `formats` / `conditional` / `maxPollMs`）。**不新增路由**，`kRoutes[]` 不变，304 仍走 `requireAuth`；`format=bin` 留 P1。设计依据与硬否决 SSE / WebSocket（同步 WebServer 每 loop 仅一次 `handleClient()`，长连接会饿死其它 API 与 `tick()`）见 `docs/实时画面预览设计方案.md` |
| 2026-12-06 | **文档整理 + Android App 设计交付（固件代码与 API 契约不变）**：① 修复 §1「基本约定」表格误插入的 19 行变更记录副本（文末变更记录已有完整条目，直接删除重复内容，所有约定字段逐条不变）；② §6.0「当前注册 5 个应用」按 `src/DisplayManager.cpp` 实际注册的 7 个应用更正为 **7**；③ 新增 `docs/android/`：Android 控制 App 的需求文档（`01-需求文档.md`）、设计稿（`02-设计稿.md`）、高保真原型（`prototype.html`）与验收标准及自检报告（`03-验收标准与自检报告.md`）。决策：**不做 Web 统一配置后台**，改由原生 Android App 控制，`docs/config.html` 与 `tools/config/index.html` 冻结为历史参考 |
| 2026-12-05 | **F1 渲染所有权收口（纯内部结构重构，行为等价）**：新增 `src/render/RenderScheduler.h/.cpp`，把原来开机动画（`bootAnimRunning/Exited` + `bootAnimTaskEntry`）与阻塞托管（`blockingRenderRunning/Exited` + `blockingRenderTaskEntry`）**两套重复的独立任务状态**合并为单一显式状态机：`enum class RenderOwner { MainLoop, BootAnimation, BlockingRender }`，`startTask()` 用 `compare_exchange_strong` 抢占所有权（已有 owner 直接拒绝，杜绝两个任务并发写 `canvas`），`stopTask()` 统一等退出（500ms）并归还；任务体只有一份，帧内容差异通过 `RenderFrameFn` 回调注入（boot 33ms 画动画 / 托管 25ms 走 `renderOnce`）。`tick()` 出帧与 `pump()` 统一用 `mainLoopOwns()` 让位——重构前 `pump()` 只认托管任务、不认 boot，全靠「setup 阶段 loop 不跑」的时序巧合避免并发写画布。`RENDER_TASK_STOP_WAIT_MS` 移到 RenderScheduler.h 共用。**顺带修复一个遗留 bug**：`startBootAnimation()` 任务创建失败走阻塞播放兜底时，会把 gamma 设为 1.0、亮度 60，而 `stopBootAnimation()` 因 `bootAnimRunning=false` 直接返回不恢复，设备会一直跑在 gamma=1.0 直到重启；现在该兜底路径自行恢复。另：boot 帧源的 elapsed 起点由「任务实际启动时刻」改为 `bootAnimStartMs`，与 `stopBootAnimation()` 算周期边界用的时间统一（动画相位更准，无可见行为差异）。`DisplayManager` 公开接口不变 |
| 2026-12-05 | **F2 API 路由单一真源 + 文档自动生成（纯重构，35 条路由的 URL / 方法 / 鉴权 / 请求响应逐条不变）**：新增 `src/RouteTable.h` 定义 `RouteDef`（`HTTPMethod` / path / 主 handler / 上传 handler / `auth` / `summary`）；`ServerManager.cpp` 把 `addApiHandlers()` 里 35 行 `server.on(...)` 收进 `ROUTES_BEGIN..ROUTES_END` 的 `kRoutes[]`，`addApiHandlers()` 遍历注册，鉴权由 `auth` 字段统一包 `requireAuth()`（不再每条路由手写），含 `{}` 的走 `UriBraces`、其余走精确匹配 `Uri`，与重构前注册方式一致；`auth=false` 的 3 类（静态页 `/ui/notify`、`/update` GET，上传回调自验 token 的 `/update` POST 与 `/api/v1/icons/{}` PUT）语义保持不变。raw 上传的空 lambda 换成命名函数 `handleIconPutNoop()` 以保持路由表规整可解析。`RouteDef` 的 handler 用**普通函数指针**而非 `std::function`，避免静态表白占约 2KB RAM。新增 `tools/gen_api_routes.py`：解析 `kRoutes[]` 生成 §2 端点总览表（32 条 `/api/v1` 路由），`--check` 模式比对源码与文档、不一致退出码 1，并校验重复路由、缺 summary、页面路由是否从文档消失（`/ui/notify`、`/update` 见 §11）；`docs/API.md` §2 用生成标记包住表格区块（勿手工编辑），顶部维护约定同步改为「路由真源是 `kRoutes[]`」。编译 RAM 17.7% / Flash 37.9%，比 F1 后省约 1.3KB Flash |
| 2026-11-20 | **首次配网改为「改凭据必须重启」（对齐 awtrix-ng，取代 11-20 上一版热切换流程）**：`lib/esp-webserver` 的 `POST /connect` 不再 `beginConnect()` 做运行时 `WiFi.begin()` 热切换，改为「校验 ssid → `persistStationConfig()` 写 ESP-IDF STA NVS → `200 {"ok":1,"rebootRequired":true}` → `onBeforeReboot` 回调置屏幕 `Rebooting` → 1.5s 后 `ESP.restart()`」；开机 `startWiFi()` 用 `esp_wifi_get_config()` 读回新凭据连接、播动画滚 IP，连不上回 AP 且不回滚凭据。响应码 `202`→`200`；移除 `persistent` 字段；`state:1`/`2` 不再由 `/connect` 产生。**清理整套不可达的热切换状态机**（`beginConnect` / `finishConnectSuccess` / `closeApKeepSta`、`m_pending*` 成员、Connecting/Success 分支），只保留 `ssid_required` 校验失败反馈链路；`run()` 重连条件改为排除重启倒计时；`/status` 新增只读 `rebooting`。`DisplayManager` 新增 `ProvisioningDisplayStatus::Rebooting=4`（`REBOOT` + 滚动 `SAVED RESTARTING`，绿色底行），`display` 字段表 `provisioningStatus` 0..3→0..4。前端 `html/index.html`（v2.3）提交成功后不再轮询 `/status`、改为提示「已保存，正在重启」，步骤条改「写入配置 / 保存凭据 / 设备重启」，重新生成 `index.html.gz` 与 `index_html.h`。顺带修三个会让该流程失效的边界：① `startWiFi()` 原要求 ssid 与密码都非空，导致**开放网络保存后重启永远连不上**，改为只校验 ssid、空密码用 `nullptr`；② `persistStationConfig()` 的 `memcpy` 预留 1 字节结尾 0，避免恰好填满 32/64 字节时开机 `strlen` 越界；③ 查框架源码确认 `WiFi.persistent(false)`（`setAPmode()` 里调用）只改 Arduino 层 `_persistent`、且仅在 `wifiLowLevelInit()` 首次执行时切 `WIFI_STORAGE_RAM`，当前时序下 storage 仍是 FLASH，但为不依赖该隐晦时序，`persistStationConfig()` 显式 `esp_wifi_set_storage(WIFI_STORAGE_FLASH)` 兜底，确保凭据一定写 NVS、重启可读回。与 ng 的差异：ng 提交后不连接也不重启、靠 AP 后台 30s 重连连上才重启，本项目按「保存后立即重启」实现，不做后台自愈重试、不加 AP 准入白名单 |
| 2026-11-20 | **修复上传图标卡住画面（双层防护）**：查明根因是 framework `WebServer` 收 raw body 用 `client.readBytes(1436)`——`Stream::readBytes` 要凑满 1436 字节才返回，图标通常远小于此，最后一次读取必然白等满 Stream 超时（默认 1000ms，`send()` 后连接复用可达 5000ms），期间 `handleClient()` 不返回、`loop()` 不跑，旧有的逐块 `pump()` 完全插不进帧。① 对齐 awtrix-ng 新增 `RawWebServer : WebServer` 派生类（用 `using` 继承构造、访问 protected `_currentClient`），`RAW_START` 用 `_currentClient.Stream::setTimeout(120)` 压短读超时、`RAW_END`/`RAW_ABORTED` 恢复 `HTTP_MAX_SEND_WAIT`；注意 `WiFiClient::setTimeout` 单位是秒，必须限定 `Stream::`。② `DisplayManager` 新增 `beginBlockingRender()` / `endBlockingRender()` / `renderBlockingFrame()`，上传窗口内由独立短命任务以 40 FPS 持续出帧（与开机动画同一套所有权模型）；托管期间 `pump()` 让位避免并发写 `canvas`；`RAW_END` 先归还画布所有权再 `IconStore.commitUpload()`，避免与 `IconCache::invalidate` 并发；任务创建失败自动退回 `pump()` 兜底。§6.11 行为说明同步重写 |
| 2026-11-20 | **WiFi 配网流程与屏幕反馈优化**：`renderProvisioningFrame()` 改为「状态字 1.4s + 循环滚动详情」——AP 等待态滚动 `softAPIP` + SSID（用户不必猜热点/地址）、成功滚动新 IP（5.2s 后切 `Time`）、失败滚动原因（`connect_failed`→`CONNECT FAILED`、`ssid_required`→`NO SSID`）。`esp-webserver` 连接回调签名加 `message` 参数、`DisplayManager` 新增 `setProvisioningMessage()` 与 `GET /api/v1/display` 只读字段 `provisioningMessage`；`/scan` 同步扫描通过新增 `onBlockingWork()` 回调同样托管渲染；配网画面加 `updateActualBrightness()` 跟随自动亮度；连接成功同步 `isConnected` / `myIP`；失败态停留 3s→5.2s（与屏幕一致）。详见 §11「配网屏幕显示反馈」。顺带清掉 `display` 字段表里重复的 `ldrRaw` 行 |
| 2026-11-19 | **`Wind` 方位图标常驻 + `dir` 改方位文字**：`render()` 重构——左侧 8px 图标对所有单位统一：有 `windDir` 时按 `(deg+22)%360/45` 选 8 扇区，绑定图标优先（NCI2 动画）、未绑/失效回退内置箭头；无风向才回退通用单图标 `icon_`（`PUT /apps/Wind/icon`）→ 出厂"三条飘线"。**删去**原 `dir` 模式无风向时整页 `NO DATA` 的 early-return，现在照常显示风速数值。`unit:"dir"` 右侧文字由蒲福风级 `4F` 改为 8 方位缩写 `N` / `NE` / `E` / `SE` / `S` / `SW` / `W` / `NW`（与左侧同一扇区），无风向显示 `NO DIR`；`buildText()` 移除 `Unit::Dir` 分支。两套绑定配置（NVS `wind/dirIcons` 与通用单图标）独立保留、互不覆盖。此条取代 11-18 条目中"dir 模式专属 / 单图标作用于其他 4 种单位"的描述 |
| 2026-11-19 | **3x5 字体小数点窄步进（全局渲染层）**：`GLYPHS` 中 `.` 的点由中间列移到最左列（`0b010`→`0b100`），新增 `glyphAdvance()`——`.` 步进 2px、其余字符仍 4px；`drawSmallText3x5()` 与 `smallTextWidth()` 改为按字符累加步进（全常规字符时仍为 `4n-1`，完全兼容）。原因：等宽字体下 `.` 只有 1 列像素却占 4px 步进，导致左右各空 2 列，与普通数字间距（1 列）不一致。效果：所有含小数点的文本左右各收紧 1 列——`Wind` 的 `3.4m/s` 23px→**21px**、开机 IP 地址滚动更短、Weather 温度小数同样受益；`ColonBreath` 的 `:` 与温度页 `degX` 未改，均通过 `smallTextWidth` 自动对齐 |
| 2026-11-18 | **`Wind` 默认单位改为 `ms`、显示紧凑化**：出厂 `unit` 由 `"kmh"` 改为 `"ms"`（米/秒）；五种单位显示统一去掉数字与单位间的空格（`3.4 M/S`→`3.4m/s`、`12 KM/H`→`12km/h`、`6 F`→`6F`、`18 G`→`18G`），使 6 字符（23px）落在右侧 24px 内静态居中、不再触发滚动。3x5 字体仅大写字形，小写单位符号自动渲染为大写（`m/s`→`M/S`）。**注意**：已通过 `PATCH /apps/Wind/settings` 手动设过 `unit` 的设备仍保留原值，需显式改为 `"ms"`；此条取代 11-17 条目中 "kmh 默认" 的描述 |
| 2026-11-18 | **`Wind` 的 `dir` 模式支持绑定图标**：新增 **`GET /api/v1/apps/Wind/icons`** 与 **`PUT /api/v1/apps/Wind/icons`**，8 方位键 `N/NE/E/SE/S/SW/W/NW` 按气象来向 `(windDir+22)%360/45` 量化，各可绑定图标库任意图标（含 NCI2 动画），`null`/`""` 解绑；绑定优先，未绑或文件失效回退内置 8 方位箭头（指吹向）；绑定表持久化 NVS `wind/dirIcons`（csv）。与通用 `PUT /apps/{name}/icon`（作用于其他 4 种单位）相互独立。错误码 `iconNotFound`(404) / `storageError`(500) |
| 2026-11-18 | **`Wind` 扩展阵风与风向**：`unit` 新增 `"gust"`（阵风 `18 G`，无阵风数据回退平均风速）与 `"dir"`（风向模式：左侧按风向选 **8 方位箭头程序位图**、箭头指吹向 = 来向 +180°，文字显示蒲福风级；无风向数据显示 `NO DATA`）。Weather 拉取 URL 加 `wind_gusts_10m` / `wind_direction_10m`；`GET /apps/Weather` 响应与 `PUT /apps/Weather/data` 推送各加 `gustKmh` / `windDir` 字段（推送 `null` 清除，`windDir` 校验 0..360）。后续同日已支持 dir 模式改绑自定义图标（见上一条） |
| 2026-11-17 | 新增内置应用 **`Wind`**（第 7 个内置，普通轮换应用）：风速显示，三种单位（`"kmh"` 默认 / `"ms"` / `"beaufort"` 蒲福风级），出厂程序位图可用通用图标绑定替换，`textColor` 出厂青蓝 `#66CCFF`。数据源复用 Weather 拉取链路：Open-Meteo 请求加 `wind_speed_10m`，`GET /apps/Weather` 响应与 `PUT /apps/Weather/data` 推送各加 `windKmh` 字段（推送时 `null` 清除） |
| 2026-11-12 | **自动亮度与 OTA 对齐 awtrix-ng 优化**：① 光照映射加 `ldrGamma` 曲线（默认 2.2，替代线性映射，暗段不再跳档）+ 平滑改为时间常数指数平滑（新字段 `ldrSmoothingMs`，默认 1500，`0` = 即时），均存 NVS `display`；② `POST /update` 加镜像头预检——累积头 36 字节校验魔数 `0xE9` / chipId（ESP32）/ app-desc magic，非本机固件或 USB 整片镜像返回 **`400 wrongImage`** 且不写 flash，另有超大文件预检；错误响应细化（400 镜像不合法 / 500 写入失败） |
| 2026-11-12 | **自动亮度 + OTA 网页升级**：`display` 新增 `autoBrightness` / `ldrAdcDark` / `ldrAdcBright`（LDR 分压接 **GPIO34**，亮度在 `[nightBrightness, brightness]` 跟随环境光，校准端点支持反向接线）与只读 `ldrRaw`；新增 **`GET /update`** 内嵌升级页与 **`POST /update`** 固件上传（屏幕同步显示 OTA 进度条，成功自动重启） |
| 2026-11-11 | **通知队列化**：单槽位改为 1 在播 + 6 待播 FIFO 队列；`POST /notifications` 新增 `priority`（`"high"` 打断非 hold 的当前通知，被打断的回队首续播）与 `ttlMs`（排队过期）；`name` 非空时**去重更新**（同名原位替换）；队列满返回 **`409 queueFull`**；新增 `DELETE /api/v1/notifications/queue`（`?name=` 定点删）；`GET` 响应新增 `priority` / `queuedCount` / `queue[]`。新增网页推送卡片 **`GET /ui/notify`**。**行为变更**：新通知默认排队而非立即替换（旧行为用 `priority:"high"`） |
| 2026-11-11 | 新增内置应用 **`Countdown`**（目标时刻倒计时，普通轮换应用，第 6 个内置）：`PATCH /apps/Countdown/settings` 配置 `target`（本地时间 `"YYYY-MM-DD"` / `"YYYY-MM-DDTHH:MM[:SS]"`，`null` 清除）与 `mode`（`"days"` / `"hours"`），`GET` 响应带实时 `remainingSec`；支持通用图标绑定（`PUT /apps/Countdown/icon`，无出厂默认，未绑定时数字全宽居中）；到时后 `END` 1Hz 闪烁，未设目标显示 `SET`。3×5 字体新增 `D`、`H` 字形。配置持久化在 NVS `countdown` |
| 2026-11-11 | **冒号闪烁升级为呼吸**：时钟页（不带秒的格式，原先仅 `HH:mm` 硬闪，现在 `H:mm`/`h:mmA` 也生效）与计时器倒计时页的冒号改为 2s 余弦呼吸（gamma 预补偿 + 40 FPS 高刷，峰值对齐整秒）；带秒格式与暂停/设值态冒号常亮。纯显示行为变化，API 无改动 |
| 2026-11-10 | **开机动画改为独立任务循环播放**：动画与 setup 阻塞段并发（WiFi 连接期间画面不冻），一直循环到网络就绪；连上后**滚一遍 IP 地址**再进正常显示（放不下从右滚出屏，放得下居中停 2s）。删除 `ServerManager.setup()` 末尾无用的 `getLocalTime()` 阻塞调用（默认最长阻塞 5s 等 NTP） |\n| 2026-11-09 | **开机动画改为 NCI2 帧动画**：新增内置图标 `boot`（32×8×20 帧 VARTIME，~1.5s：彩虹擦入 → NEO 呼吸文字 → 擦出）；开机播放走 `/ICONS/boot.nci` → 内置 `boot` → 程序动画三层解析，**上传名为 `boot` 的图标即可自定义开机动画**（删除即回内置）。开机画面**只播一遍**（时长 = 动画自身总帧延时）且**固定亮度 60、不做 gamma**（不受夜间模式/亮度/gamma 设置影响）。分区表切到 `default_8MB.csv`（设备 8MB flash）：app 预算 1.31MB → 3.34MB，NVS 设置保留、LittleFS 里的图标需重传 |\n| 2026-11-09 | **移除功率限制**：删除 `display` 响应的 `powerLimitMa` 字段与 `PATCH /display` 的 `powerLimitMa` 键（继续发送会被当作未知键静默忽略），不再调用驱动层限流，供电余量由硬件保证 |
| 2026-11-09 | 新增 `gamma`（0.5..4.0，默认 2.2）显示设置：`GET/PATCH /display` 暴露、NVS 持久化。**调光重构**：亮度不再走驱动层 8-bit 缩放，改为软件分级（gamma 曲线 16-bit 中间值 × 亮度，点亮通道保底 1 档），修复夜间/低亮度下颜色发暗、偏色、暗色归零的问题 |
| 2026-11-08 | **文档重构**：新增 §6.0 配置模型（槽位 / 五份持久化数据 / 三条解析优先级 / 状态组合示例）、§6.8 逐键明细与星期条几何、§6.9 WMO 映射表与多屏时序、§12 物理按键分发、§13 全量配置快照；补齐 §5.1 / §5.2 全部字段的类型、默认值与生效规则。**行为变更**：`PATCH /display` 的 `nightBrightness` / `nightStartHour` / `nightEndHour` 越界从「静默忽略」改为 `400 validationFailed` |
| 2026-11-08 | 新增**逐应用显示时长** `PUT /api/v1/apps/{name}/duration`（`apps` 项新增 `durationMs`，`null`=跟随全局）；新增**逐应用颜色设置** `GET/PATCH /api/v1/apps/{name}/settings`（Time/Date/Weather/Counter 各自声明颜色键，Date 含星期条四色）；`PATCH /api/v1/display` 与 `display` 响应新增全局 `textColor` |
| 2026-11-08 | 天气应用：温度页单位改为 `℃`（数字 + 2×2 度圈 + C 合成，3×5 字体无 ℃ 字形）；多屏切换由逐像素溶解改为**上下滑动**（停留 2.6s / 滑动 0.6s，滑动段 40 FPS） |
| 2026-11-08 | 天气应用支持**按类型绑定图标**：新增 `PUT /api/v1/apps/Weather/icons`（7 种状况各绑一个，NVS 持久化），`GET` 响应新增 `icons` 对象；新增 7 个内置图标 `weather_sun`/`weather_suncloud`/`weather_cloud`/`weather_fog`/`weather_rain`/`weather_snow`/`weather_storm`；显示改为多屏溶解（`12C` → `RAIN`，溶解期间 40 FPS） |
| 2026-11-08 | 新增内置应用 `Weather`（8×8 天气图标 + 温度滚动文字）及四个端点：`GET /api/v1/apps/Weather`、`PUT .../config`（经纬度/自动拉取/周期，NVS 持久化）、`PUT .../data`（手动推送）、`POST .../refresh`；数据源为 Open-Meteo HTTPS 定时拉取或 API 推送                                            |
| 2026-11-08 | **破坏性**：`GET /api/v1/apps` 的 `apps` 项新增 `enabled`，顶层新增 `enabledCount`；新增 `PUT /api/v1/apps/order`（双名单，全量语义）与 `PUT /api/v1/apps/{name}/enabled`；`PUT /api/v1/apps/active` 新增 `fast` 字段；禁用应用不可被切换；新增内置应用 `Counter`（左右键计数，验证按钮消费链） |
| 2026-11-08 | **破坏性**：`GET /api/v1/apps` 的 `apps` 改为对象数组，新增 `icon` / `defaultIcon`；新增 `PUT /api/v1/apps/{name}/icon`；`DELETE /api/v1/icons/{name}` 现在会自动解绑引用了该图标的 app                                                                         |
| 2026-11-08 | 新增 `GET /api/v1/capabilities`、`GET/PUT /api/v1/system`；`X-Auth-Token` 鉴权；图标上传改流式写盘（上限 32 KB）；OPTIONS 预检统一 204 + `Max-Age: 600`                                                                                                  |
| 2026-11-05 | 图标格式统一为 NCI2（移除 NCI1），支持逐帧延时表                                                                                                                                                                                                   |
