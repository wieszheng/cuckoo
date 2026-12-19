#include "DisplayManager.h"
#include "AppHost.h"
#include "ColorUtil.h"
#include "Globals.h"
#include "IconStore.h"
#include "MatrixCanvas.h"
#include "NotificationManager.h"
#include "SettingsStore.h"
#include "apps/DateApp.h"
#include "apps/IconApp.h"
#include "apps/TimeApp.h"
#include "apps/CounterApp.h"
#include "apps/WeatherApp.h"
#include "apps/TimerApp.h"
#include "apps/CountdownApp.h"
#include "apps/WindApp.h"
#include "icons/IconPlayer.h"
#include "icons/NciIcon.h"
#include "render/ColorGrade.h"
#include "render/RenderScheduler.h"
#include "render/Transitions.h"

#include <ArduinoJson.h>
#include <FastLED.h>
#include <WiFi.h>
#include <atomic>
#include <cstring>
#include <time.h>

namespace
{
constexpr uint8_t MATRIX_PIN = 32;
constexpr uint8_t MATRIX_WIDTH = 32;
constexpr uint8_t MATRIX_HEIGHT = 8;
constexpr uint16_t NUM_LEDS = MATRIX_WIDTH * MATRIX_HEIGHT;
constexpr EOrder COLOR_ORDER = GRB;
constexpr uint8_t DEFAULT_BRIGHTNESS = 64;

// 动态刷新间隔：静态显示 100ms (10 FPS)，动画/过渡期间 25ms (40 FPS)
constexpr uint16_t FRAME_INTERVAL_IDLE_MS = 100;
constexpr uint16_t FRAME_INTERVAL_ACTIVE_MS = 25;

// 任务退出等待上限统一定义在 render/RenderScheduler.h（boot 与托管共用）

// 配网画面：短状态字停留时长、滚动速度、成功/失败态总停留时长
constexpr uint32_t PROV_HINT_HOLD_MS = 1400;
constexpr uint32_t PROV_SCROLL_SPEED_PX_S = 22;
constexpr uint32_t PROV_SUCCESS_HOLD_MS = 5200; // "OK" + 滚完一遍 IP
constexpr uint32_t PROV_FAIL_HOLD_MS = 5200;    // "FAIL" + 滚完一遍原因

// NVS Flash 延迟写入防抖间隔 (毫秒)
constexpr uint32_t DEBOUNCE_SAVE_MS = 2000;

// 两级缓冲：app/画布往 contentLeds 写"内容帧"（原始颜色），
// presentFrame 经 colorGrade（gamma + 软件调光）映射进 leds（FastLED 输出帧）。
// 这样亮度变化不动内容帧，且暗色用 16-bit 中间值缩放，低亮度下不丢色相。
CRGB contentLeds[NUM_LEDS];
CRGB leds[NUM_LEDS];
ColorGrade colorGrade;
MatrixCanvas canvas(contentLeds, MATRIX_WIDTH, MATRIX_HEIGHT, MatrixCanvas::Layout::Progressive8x8TilesHorizontal);
TimeApp timeApp;
DateApp dateApp;
// 全屏图标应用：播 LittleFS 里上传的 NCI2 图标，未上传时显示占位文字
IconApp cuckooApp("Cuckoo", "cuckoo_connected", nullptr);
CounterApp counterApp;
WeatherApp weatherApp;
CountdownApp countdownApp;
WindApp windApp(&weatherApp); // 风速数据复用 weatherApp 的拉取结果
TimerApp timerApp;
AppHost appHost;

uint8_t brightness = DEFAULT_BRIGHTNESS;
bool powerEnabled = true;
// 计时器模态页面：长按 SELECT 进入/退出，激活时替代轮换画面、暂停自动轮换
bool timerPageActive = false;

// 上一帧真正推给 LED 的输出帧：变了才调 FastLED.show()（省掉一次 RMT 传输）。
// 亮度变化会体现在分级后的输出帧里，memcmp 自然能发现，不用单独记录亮度。
CRGB lastShownLeds[NUM_LEDS];
bool lastShownValid = false;

// ---- 实时画面预览：输出帧只读快照 ----
// canvas 绑定 contentLeds（内容帧·原始色），而物理屏显示的是 colorGrade 之后的
// leds（输出帧）。旧 getScreenJson() 直接读 canvas → 跳过 gamma / 软件调光 /
// 夜间 / 自动亮度，与实物不一致；且 canvas 会被独立渲染任务在另一 core 写，
// HTTP handler 直接读可能拿到半帧。这里在唯一出帧点 presentFrame() 发布两份
// 只读快照：output = leds（与物理屏同源）、content = contentLeds（调试用）。
CRGB previewLeds[NUM_LEDS];
CRGB previewContentLeds[NUM_LEDS];
// seqlock：低位 1 = 快照正在写入；对外帧序号 = previewSeq >> 1（每次真正出帧 +1）。
// 用 atomic 而非 portENTER_CRITICAL：无 FreeRTOS / IRAM 约束，读侧不必长时间关中断。
std::atomic<uint32_t> previewSeq{0};

// HTTP 侧的稳定副本 + 同布局画布。WebServer 单 client 串行，不会并发调用；
// 拼 2.3KB JSON 期间不能再被另一 core 的渲染任务改写，故先拷到这里。
// 布局必须与 canvas 一致，toJson() 才会按同一套 xy() 映射输出逻辑坐标顺序。
CRGB snapshotBuf[NUM_LEDS];
MatrixCanvas previewCanvas(snapshotBuf, MATRIX_WIDTH, MATRIX_HEIGHT,
                           MatrixCanvas::Layout::Progressive8x8TilesHorizontal);

// 夜间模式
bool nightModeEnabled = false;
uint8_t nightBrightness = 8;
uint8_t nightStartHour = 23;
uint8_t nightEndHour = 7;
uint8_t currentAppliedBrightness = 0;

// 光敏电阻自动亮度（LDR 分压输出 → GPIO34，ADC1 与 WiFi 不冲突）。
// 亮度在 [nightBrightness, brightness] 区间跟随环境光映射；
// ldrAdcDark/ldrAdcBright 为校准端点（GET /display 的 ldrRaw 是实测参考），
// 支持任一接线方向（dark > bright 时映射自动反向）。
// 对齐 awtrix-ng（src/core/sensing/AutoBrightness.cpp）的两点：
// ① 归一化光照先过 gamma 曲线再映射（人眼对暗部敏感，线性映射暗段会跳档）；
// ② 平滑用真实时间常数 tau 的指数平滑（alpha = 1-exp(-dt/tau)），tick 间隔
//    波动不影响收敛速度。保留我们的两点校准与 ≥2 档迟滞（防 LUT 频繁重建）。
constexpr uint8_t LDR_PIN = 34;
constexpr uint16_t LDR_SAMPLE_MS = 200; // 采样周期
bool autoBrightnessEnabled = false;
uint16_t ldrAdcDark = 500;
uint16_t ldrAdcBright = 3500;
float ldrGamma = 2.2f;           // 光照→亮度映射曲线指数（1.0 = 线性）
uint16_t ldrSmoothingMs = 1500;  // 平滑时间常数 tau（0 = 不平滑）
uint16_t ldrLastRaw = 0;      // 最近一次原始采样（供 API 校准参考）
float ldrSmooth = 0.0f;       // 指数平滑后的光照值
bool ldrSmoothReady = false;
uint32_t lastLdrSampleMs = 0;

// 全局文字颜色：app 没设自己的 textColor 时用它
uint32_t globalTextColor = 0xFFFFFF;

// 全局 Toast 状态覆盖层
String toastMessage = "";
uint32_t toastUntilMs = 0;
uint32_t toastColor = 0x00FFAA;

// Flash 延迟保存标记
bool displayDirty = false;
uint32_t displayDirtyMs = 0;

bool provisioningMode = false;
ProvisioningDisplayStatus provisioningStatus = ProvisioningDisplayStatus::Waiting;
uint32_t provisioningStatusSinceMs = 0;
String provisioningMessage; // 失败原因（connect_failed / ssid_required ...）
uint32_t lastFrameMs = 0;

uint32_t rgb(const CRGB &color)
{
    return (static_cast<uint32_t>(color.r) << 16) | (static_cast<uint32_t>(color.g) << 8) | color.b;
}

void markDisplaySettingsDirty()
{
    displayDirty = true;
    displayDirtyMs = millis();
}

void saveDisplaySettings()
{
    DisplaySettings settings;
    settings.brightness = brightness;
    settings.power = powerEnabled;
    settings.appDurationMs = appHost.appDuration();
    settings.transition = appHost.transitionId();
    settings.transitionDirection = appHost.reverseDirection() ? 1 : 0;
    settings.transitionDurationMs = appHost.transitionDuration();
    settings.timeFormat = static_cast<uint8_t>(timeApp.format());
    settings.dateFormat = static_cast<uint8_t>(dateApp.format());
    settings.showWeekday = dateApp.showWeekday();
    settings.textColor = globalTextColor;

    settings.nightMode = nightModeEnabled;
    settings.nightBrightness = nightBrightness;
    settings.nightStartHour = nightStartHour;
    settings.nightEndHour = nightEndHour;
    settings.gamma = colorGrade.gamma();
    settings.autoBrightness = autoBrightnessEnabled;
    settings.ldrAdcDark = ldrAdcDark;
    settings.ldrAdcBright = ldrAdcBright;
    settings.ldrGamma = ldrGamma;
    settings.ldrSmoothingMs = ldrSmoothingMs;

    SettingsStore.saveDisplay(settings);
    displayDirty = false;
}

void flushDisplaySettingsIfDirty(uint32_t now, bool force = false)
{
    if (displayDirty && (force || (now - displayDirtyMs >= DEBOUNCE_SAVE_MS)))
    {
        saveDisplaySettings();
    }
}

bool isCurrentNightTime()
{
    if (!nightModeEnabled)
        return false;
    struct tm timeInfo;
    if (!getLocalTime(&timeInfo, 0))
        return false;
    const int hour = timeInfo.tm_hour;
    if (nightStartHour > nightEndHour)
        return (hour >= nightStartHour || hour < nightEndHour);
    else
        return (hour >= nightStartHour && hour < nightEndHour);
}

// LDR 平滑值 → 目标亮度：raw 在 [ldrAdcDark, ldrAdcBright] 归一化后先过
// gamma 曲线（暗段展开、亮段压缩，ng 同款），再映射到
// [nightBrightness, brightness]。接线方向任意（dark>bright 自动反向）。
uint8_t ldrTargetBrightness()
{
    const int32_t lo = min(nightBrightness, brightness);
    const int32_t hi = max(nightBrightness, brightness);
    float n = 0.0f; // 归一化 0..1
    if (ldrAdcBright != ldrAdcDark)
    {
        const float rawLo = min(ldrAdcDark, ldrAdcBright);
        const float rawHi = max(ldrAdcDark, ldrAdcBright);
        const float raw = constrain(ldrSmooth, rawLo, rawHi);
        n = (raw - static_cast<float>(ldrAdcDark)) /
            (static_cast<float>(ldrAdcBright) - static_cast<float>(ldrAdcDark));
        n = constrain(n, 0.0f, 1.0f);
    }
    if (ldrGamma > 0.0f && ldrGamma != 1.0f)
        n = powf(n, ldrGamma);
    return static_cast<uint8_t>(lroundf(lo + (hi - lo) * n));
}

void updateActualBrightness()
{
    const uint8_t target = autoBrightnessEnabled
                               ? ldrTargetBrightness()
                               : (isCurrentNightTime() ? nightBrightness : brightness);
    if (currentAppliedBrightness != target)
    {
        currentAppliedBrightness = target;
        // 软件调光：重建 gamma×亮度 LUT（值没变时是 no-op）。
        // 下一帧 presentFrame 的分级输出会跟着变，memcmp 自动推新帧。
        colorGrade.setBrightness(target);
    }
}

// 统一出口：内容帧经颜色分级后与上次推送的输出比较，没变就不重复推帧
// （静态画面下省掉 ~7.7ms 的 RMT 传输）
void presentFrame(bool force = false)
{
    colorGrade.apply(contentLeds, leds, NUM_LEDS);
    if (!force && lastShownValid && memcmp(lastShownLeds, leds, sizeof(leds)) == 0)
        return;

    FastLED.show();
    memcpy(lastShownLeds, leds, sizeof(leds));
    lastShownValid = true;

    // 发布预览快照：只在「真正推了一帧」时更新，静态画面序号不变 → 条件请求
    // 直接 304。seqlock 写侧：序号先变奇数（写入中），拷完两份再变偶数（稳定）。
    // leds 是分级后的输出帧，与物理屏同源；contentLeds 是原始内容帧，供调试。
    previewSeq.fetch_add(1, std::memory_order_release);
    memcpy(previewLeds, leds, sizeof(leds));
    memcpy(previewContentLeds, contentLeds, sizeof(contentLeds));
    previewSeq.fetch_add(1, std::memory_order_release);
}

void renderBootFrame(uint32_t elapsedMs)
{
    canvas.clear();

    // 开机动画三层解析链（与 app 图标同一套 IconPlayer）：
    //   /ICONS/boot.nci（用户上传的任意帧动画）→ 内置 boot 动画 → 程序动画兜底。
    // 上传的动画色按屏幕观感直写即可，gamma 管线会正确还原。
    if (IconPlayer::draw(canvas, "boot", nullptr, 0, 0))
        return;

    const uint8_t phase = static_cast<uint8_t>(elapsedMs / 8);
    for (uint8_t x = 0; x < canvas.width(); ++x)
    {
        const uint8_t hue = phase + x * 7;
        const uint8_t height = 1 + ((x + elapsedMs / 70) % 4);
        // 颜色按 gamma 2.2 后的目标观感反推：饱和度和数值预补偿，
        // 否则中间通道被 gamma 压没，彩虹会坍缩成红/绿/蓝纯色块
        const uint32_t color = rgb(CHSV(hue, 150, 190));
        for (uint8_t y = 0; y < height; ++y)
            canvas.pixel(x, canvas.height() - 1 - y, color);
    }

    const String text = "NEO";
    const int x = max(0, (static_cast<int>(canvas.width()) - canvas.smallTextWidth(text)) / 2);
    const uint32_t textColor = rgb(CHSV(phase + 96, 110, 255));
    canvas.drawSmallText3x5(text, x, 1, textColor);
}

// 配网画面只有一行 5px 高的文字可用（底行留给扫描灯），所以短状态字与
// 详细信息分时复用：先停留 PROV_HINT_HOLD_MS 显示状态字，再滚动显示补充信息。
void drawProvisioningScroll(const String &text, uint32_t elapsedMs, uint32_t color)
{
    const int textW = canvas.smallTextWidth(text);
    const int w = canvas.width();
    if (textW <= w)
    {
        canvas.drawSmallText3x5(text, (w - textW) / 2, 1, color);
        return;
    }
    // 滚完一轮 = 从右侧进到完全滚出 + 尾部停顿，之后循环
    const uint32_t travel = (static_cast<uint32_t>(w + textW) * 1000UL / PROV_SCROLL_SPEED_PX_S) + 500;
    const uint32_t t = elapsedMs % travel;
    const int x = w - static_cast<int>(t * PROV_SCROLL_SPEED_PX_S / 1000UL);
    canvas.drawSmallText3x5(text, x, 1, color);
}

void renderProvisioningFrame(uint32_t nowMs)
{
    canvas.clear();

    const uint32_t since = nowMs - provisioningStatusSinceMs;
    String headline;
    uint32_t headColor = 0x00AAFF;
    String detail;
    uint32_t detailColor = 0x00E5FF;

    switch (provisioningStatus)
    {
    case ProvisioningDisplayStatus::Connecting:
        headline = "CONN";
        // 饱和度按 gamma 2.2 预补偿（同 renderBootFrame 的说明）
        headColor = rgb(CHSV((nowMs / 8) & 0xFF, 140, 255));
        break;
    case ProvisioningDisplayStatus::Success:
        headline = "OK";
        headColor = 0x00FF66;
        detail = "IP ";
        detail += WiFi.localIP().toString();
        break;
    case ProvisioningDisplayStatus::Failed:
        headline = "FAIL";
        headColor = ((nowMs / 220) & 1) ? 0xFF0000 : 0x401000;
        detailColor = 0xFF8040;
        if (provisioningMessage == "connect_failed")
            detail = "CONNECT FAILED";
        else if (provisioningMessage == "ssid_required")
            detail = "NO SSID";
        else if (provisioningMessage.length())
            detail = provisioningMessage;
        else
            detail = "RETRY";
        break;
    case ProvisioningDisplayStatus::Rebooting:
        // 凭据已写 NVS，设备马上重启用新配置连接。不给"连接中/失败"的假反馈，
        // 直接告诉用户保存成功、正在重启
        headline = "REBOOT";
        headColor = 0x00FF66;
        detailColor = 0x00FF66;
        detail = "SAVED RESTARTING";
        break;
    case ProvisioningDisplayStatus::Waiting:
    default:
        headline = "SETUP";
        headColor = ((nowMs / 350) & 1) ? 0xFFAA00 : 0x00AAFF;
        // AP 模式下把"连哪个热点 / 打开哪个地址"直接摆到屏幕上，
        // 用户不必去翻手机热点列表猜 SSID
        detail = WiFi.softAPIP().toString();
        if (WiFi.softAPSSID().length())
        {
            detail += " ";
            detail += WiFi.softAPSSID();
        }
        break;
    }

    if (detail.length() && since >= PROV_HINT_HOLD_MS)
    {
        drawProvisioningScroll(detail, since - PROV_HINT_HOLD_MS, detailColor);
    }
    else
    {
        const int x = max(0, (static_cast<int>(canvas.width()) - canvas.smallTextWidth(headline)) / 2);
        canvas.drawSmallText3x5(headline, x, 1, headColor);
    }

    // 底行扫描灯：让 AP/配网模式在网页操作期间也有"活着"的视觉反馈
    for (uint8_t x = 0; x < canvas.width(); ++x)
        canvas.pixel(x, 7, 0x001020);

    if (provisioningStatus == ProvisioningDisplayStatus::Success ||
        provisioningStatus == ProvisioningDisplayStatus::Rebooting)
    {
        for (uint8_t x = 0; x < canvas.width(); ++x)
            canvas.pixel(x, 7, 0x003000);
    }
    else if (provisioningStatus == ProvisioningDisplayStatus::Failed)
    {
        for (uint8_t x = 0; x < canvas.width(); x += 2)
            canvas.pixel(x, 7, 0xFF0000);
    }
    else
    {
        const uint8_t head = (nowMs / (provisioningStatus == ProvisioningDisplayStatus::Connecting ? 45 : 75)) % canvas.width();
        for (uint8_t i = 0; i < 5; ++i)
        {
            const int x = (head + canvas.width() - i) % canvas.width();
            const uint8_t v = 255 - i * 42;
            canvas.pixel(x, 7, rgb(CRGB(0, v / 2, v)));
        }
    }
}

void renderOverlay(MatrixCanvas &canvas, uint32_t now)
{
    // 1. 全局 Toast 提示图层（按键调光、系统动作等居中提示）
    if (toastUntilMs != 0 && now < toastUntilMs)
    {
        canvas.clear();
        const int w = canvas.smallTextWidth(toastMessage);
        const int x = max(0, (static_cast<int>(canvas.width()) - w) / 2);
        canvas.drawSmallText3x5(toastMessage, x, 1, toastColor);
        return;
    }

    // 2. WiFi 状态微标指示灯：未联网且未在配网模式时，右下角 (31, 7) 显示呼吸红点，不挡主内容
    if (WiFi.status() != WL_CONNECTED && !provisioningMode)
    {
        const uint8_t breath = (now / 4) & 0xFF;
        const uint8_t val = (breath > 128) ? (255 - breath) : breath;
        if (val > 25)
            canvas.pixel(31, 7, (static_cast<uint32_t>(val / 3) << 16));
    }
}

// 把 NVS 里的图标绑定套回 app。图标文件被删掉时顺手清掉脏绑定，
// 否则会一直绑定一个解析不到的名字（画面上只剩占位文字）。
void restoreAppIcon(IApp &app)
{
    const String icon = SettingsStore.loadAppIcon(app.name());
    if (!icon.length())
        return;
    if (IconStore.exists(icon) || IconData::find(icon))
        app.setIconName(icon);
    else
        SettingsStore.saveAppIcon(app.name(), "");
}

}

DisplayManager_ &DisplayManager_::getInstance()
{
    static DisplayManager_ instance;
    return instance;
}

DisplayManager_ &DisplayManager = DisplayManager.getInstance();

void DisplayManager_::setup()
{
    DisplaySettings defaults;
    defaults.brightness = DEFAULT_BRIGHTNESS;
    defaults.power = true;
    defaults.appDurationMs = 7000;
    defaults.transition = static_cast<uint8_t>(Transition::Slide);
    defaults.transitionDirection = 0;
    defaults.transitionDurationMs = 450;
    defaults.timeFormat = static_cast<uint8_t>(TimeApp::Format::HHMM);
    defaults.dateFormat = static_cast<uint8_t>(DateApp::Format::MMDD);
    defaults.showWeekday = true;
    defaults.nightMode = false;
    defaults.nightBrightness = 8;
    defaults.nightStartHour = 23;
    defaults.nightEndHour = 7;

    DisplaySettings settings = SettingsStore.loadDisplay(defaults);
    brightness = settings.brightness;
    powerEnabled = settings.power;
    globalTextColor = settings.textColor & 0xFFFFFF;

    nightModeEnabled = settings.nightMode;
    nightBrightness = settings.nightBrightness;
    nightStartHour = settings.nightStartHour;
    nightEndHour = settings.nightEndHour;
    autoBrightnessEnabled = settings.autoBrightness;
    ldrAdcDark = settings.ldrAdcDark;
    ldrAdcBright = settings.ldrAdcBright;
    ldrGamma = settings.ldrGamma;
    ldrSmoothingMs = settings.ldrSmoothingMs;
    ldrSmoothReady = false; // 首次采样直接到位，不从 0 慢慢爬
    analogSetPinAttenuation(LDR_PIN, ADC_11db); // 0..3.3V 满量程（GPIO34 输入专用脚）

    colorGrade.setGamma(settings.gamma);

    FastLED.addLeds<WS2812B, MATRIX_PIN, COLOR_ORDER>(leds, NUM_LEDS);
    // 驱动层亮度恒全开：调光由 ColorGrade 软件做（16-bit 中间值保色相），
    // 这里若设 <255 会双重缩放，暗部被二次量化。不做软件功率限制，供电余量由硬件保证。
    FastLED.setBrightness(255);
    updateActualBrightness();

    appHost.add(&timeApp);
    appHost.add(&dateApp);
    appHost.add(&cuckooApp);
    appHost.add(&counterApp);
    appHost.add(&weatherApp);
    appHost.add(&countdownApp);
    appHost.add(&windApp);
    // Timer 不注册进轮换名单：它是长按 SELECT 进入的模态页面（见 handleButton），
    // 不参与轮播/排序/开关，但 tick 与 settings 通道照常工作
    // 恢复用户绑定的图标（图标文件若已被删除，这里的 restore 会清掉脏绑定）
    restoreAppIcon(timeApp);
    restoreAppIcon(dateApp);
    restoreAppIcon(cuckooApp);
    restoreAppIcon(countdownApp);
    restoreAppIcon(windApp);

    // 恢复应用排序与开关名单（未知名静默跳过：应用可能随固件版本增删）
    const String savedOrder = SettingsStore.loadAppOrder();
    if (savedOrder.length())
    {
        String ignored;
        appHost.applyOrderCsv(savedOrder, ignored);
    }
    appHost.applyDisabledCsv(SettingsStore.loadAppDisabled(), false, nullptr);
    // 恢复每个 app 自己的显示时长（0/未存 = 继承全局）
    for (uint8_t i = 0; i < appHost.count(); ++i)
    {
        IApp *app = appHost.at(i);
        if (!app)
            continue;
        const uint32_t durationMs = SettingsStore.loadAppDuration(app->name());
        if (durationMs)
            appHost.setSlotDuration(app->name(), durationMs);
    }
    // 全局文字颜色广播：app 的 textColor 覆盖为空时回落到它
    appHost.broadcastGlobalTextColor(globalTextColor);
    // 顺序与开关就绪后再启动：onEnter 发给正确的初始应用
    appHost.begin(millis());
    timeApp.setFormat(static_cast<TimeApp::Format>(settings.timeFormat));
    dateApp.setFormat(static_cast<DateApp::Format>(settings.dateFormat));
    dateApp.setShowWeekday(settings.showWeekday);
    appHost.setAppDuration(settings.appDurationMs);
    appHost.setTransition(settings.transition, settings.transitionDurationMs);
    appHost.setReverseDirection(settings.transitionDirection != 0);

    canvas.clear();
    showBootMessage("BOOT");
}

// 渲染一帧。tick() 按动态帧率节流调用，pump() 在长阻塞路径里主动调用。
void DisplayManager_::renderOnce(uint32_t now)
{
    if (!powerEnabled)
    {
        canvas.clear();
        presentFrame();
        return;
    }

    if (provisioningMode)
    {
        // 配网画面同样跟随自动亮度 / gamma，别让 AP 态固定在一个亮度上
        updateActualBrightness();
        if (provisioningStatus == ProvisioningDisplayStatus::Success &&
            now - provisioningStatusSinceMs > PROV_SUCCESS_HOLD_MS)
        {
            provisioningMessage.clear();
            setProvisioningMode(false);
            switchToApp("Time");
        }
        else if (provisioningStatus == ProvisioningDisplayStatus::Failed &&
                 now - provisioningStatusSinceMs > PROV_FAIL_HOLD_MS)
        {
            provisioningMessage.clear();
            setProvisioningStatus(ProvisioningDisplayStatus::Waiting);
        }

        renderProvisioningFrame(now);
        presentFrame();
        return;
    }

    updateActualBrightness();
    if (!NotificationManager.render(canvas, now))
    {
        appHost.tick(now);
        // Timer 不在轮换名单里，tick 单独驱动：退出页面后到时通知照样弹
        timerApp.tick(now);
        // 计时器页是模态页面：激活时替代轮换画面，通知覆盖层仍在最上层
        if (timerPageActive)
            timerApp.render(canvas);
        else
            appHost.render(canvas, now);
    }

    // 图层化合成器：在基础画面上叠加全局覆盖层 (WiFi 状态灯 / Toast 等)
    renderOverlay(canvas, now);

    presentFrame();
}

uint8_t DisplayManager_::width() const
{
    return MATRIX_WIDTH;
}

uint8_t DisplayManager_::height() const
{
    return MATRIX_HEIGHT;
}

void DisplayManager_::tick()
{
    const uint32_t now = millis();

    // 自动亮度：周期性采样 LDR，指数平滑的时间常数 tau 可配
    // （alpha = 1-exp(-dt/tau)，ng 同款——按真实流逝时间算，tick 抖动不影响
    // 收敛速度）；变化 ≥2 档才触发分级更新，避免环境光微抖导致 LUT 频繁重建
    if (autoBrightnessEnabled && now - lastLdrSampleMs >= LDR_SAMPLE_MS)
    {
        const uint32_t dt = now - lastLdrSampleMs;
        lastLdrSampleMs = now;
        const uint16_t raw = analogRead(LDR_PIN);
        ldrLastRaw = raw;
        if (!ldrSmoothReady || ldrSmoothingMs == 0)
        {
            ldrSmooth = static_cast<float>(raw); // 首次采样直接到位，不从 0 爬
            ldrSmoothReady = true;
        }
        else
        {
            const float alpha = 1.0f - expf(-static_cast<float>(dt) /
                                            static_cast<float>(ldrSmoothingMs));
            ldrSmooth += (static_cast<float>(raw) - ldrSmooth) * alpha;
        }
        const uint8_t target = ldrTargetBrightness();
        if (abs(static_cast<int>(target) - static_cast<int>(currentAppliedBrightness)) >= 2)
            updateActualBrightness();
    }

    // 动态帧率：动画过渡中、配网动态中、或当前 app 请求高帧率（如天气溶解、
    // 时钟/计时器的呼吸冒号）时以 40 FPS (25ms) 高刷，平时静态以 10 FPS (100ms) 省电。
    // 计时器页是模态页面，Timer 不在轮换名单里，currentApp() 拿不到它，单独判
    IApp *currentApp = appHost.currentApp();
    const bool isActive = appHost.inTransition(now) || provisioningMode ||
                          (currentApp && currentApp->wantsFastRefresh(now)) ||
                          (timerPageActive && timerApp.wantsFastRefresh(now));
    const uint16_t frameInterval = isActive ? FRAME_INTERVAL_ACTIVE_MS : FRAME_INTERVAL_IDLE_MS;

    // 独立渲染任务持有所有权时主循环让位（LDR 采样 / NVS 防抖照常跑，
    // 只是不写 canvas）。重构前这一步全靠 setup 时序巧合保证，没有强制检查。
    if (RenderScheduler.mainLoopOwns() && now - lastFrameMs >= frameInterval)
    {
        lastFrameMs = now;
        renderOnce(now);
    }

    // 检查并合并写入 NVS Flash 防抖保存
    flushDisplaySettingsIfDirty(now);
}

// ---- 阻塞窗口的渲染托管（所有权由 RenderScheduler 统一管理）----
// 为什么需要它：framework 的 WebServer 收 raw body 时用的是
//   client.readBytes(buf, HTTP_RAW_BUFLEN /*1436*/)
// Stream::readBytes() 会一直读到"凑满 1436 字节"或超时才返回；图标文件通常
// 远小于 1436，浏览器发完就停，于是最后一次读取必然白等满 Stream 超时
// （默认 1000ms，若连接复用还可能被 send() 改成 5000ms）。这段时间
// handleClient() 不返回 -> loop() 不跑 -> 连 pump() 都没机会调用，画面冻住。
// 解决办法不是多插几帧，而是在这个窗口里把出帧整个交给独立任务。
// 任务体、所有权抢占、退出等待统一在 RenderScheduler 里，这里只提供帧源。

// 帧源：完整 renderOnce()，按高刷间隔节流。与 boot 帧源互斥——同一时刻
// RenderScheduler 只允许一个非 MainLoop owner 存在。
static void blockingFrameFn(uint32_t nowMs)
{
    if (nowMs - lastFrameMs < FRAME_INTERVAL_ACTIVE_MS)
        return;
    lastFrameMs = nowMs;
    DisplayManager.renderBlockingFrame(nowMs);
}

void DisplayManager_::beginBlockingRender()
{
    // 抢占失败（已有 owner 或任务创建失败）时所有权仍是 MainLoop，
    // pump() 自动恢复逐块插帧兜底，与重构前的失败行为一致
    RenderScheduler.startTask(RenderOwner::BlockingRender, "httprender",
                              FRAME_INTERVAL_ACTIVE_MS, blockingFrameFn);
}

void DisplayManager_::endBlockingRender()
{
    if (RenderScheduler.stopTask(RenderOwner::BlockingRender))
        lastFrameMs = 0; // 归还所有权后主循环立刻补一帧
}

void DisplayManager_::renderBlockingFrame(uint32_t now)
{
    renderOnce(now);
}

// HTTP 上传等长阻塞路径专用：loop() 被 handleClient() 占住时，由调用方在数据块间隙
// 主动推帧，避免画面停住。固定用高刷间隔，不受 idle 的 100ms 节流限制。
// 任何独立渲染任务持有所有权时都让位（重构前只认托管任务、不认 boot）。
void DisplayManager_::pump()
{
    if (!RenderScheduler.mainLoopOwns())
        return;
    const uint32_t now = millis();
    if (now - lastFrameMs < FRAME_INTERVAL_ACTIVE_MS)
        return;
    lastFrameMs = now;
    renderOnce(now);
}

void DisplayManager_::showOtaProgress(uint8_t percent)
{
    // "OTA" 居中 + 底部整行进度条（32px = 0..100%）
    canvas.clear();
    canvas.drawSmallText3x5(F("OTA"), 10, 1, 0x00AAFF);
    const uint8_t filled = static_cast<uint8_t>(
        (static_cast<uint16_t>(percent) * MATRIX_WIDTH) / 100);
    for (uint8_t x = 0; x < filled; ++x)
        canvas.pixel(x, MATRIX_HEIGHT - 1, 0x00FF00);
    presentFrame(true);
}

void DisplayManager_::showBootMessage(const char *text)
{
    canvas.clear();
    String msg(text ? text : "BOOT");
    int x = max(0, (static_cast<int>(canvas.width()) - canvas.smallTextWidth(msg)) / 2);
    canvas.drawSmallText3x5(msg, x, 1, 0x00AAFF);
    presentFrame(true);
}

// ---- 开机动画任务 ----
// 动画独立于主线程跑：setup() 的阻塞段（WiFi 连接最长 10s、mDNS 等）画面照常动。
// 所有权模型：任务从 start 到 stop 独占画布与出帧链路，期间主线程不得绘制。
// 两个阶段：循环播动画 → 网络就绪后滚一遍地址，滚完任务自然收尾。
// 所有权（running/exited）已收口到 RenderScheduler，这里只留帧内容状态
std::atomic<uint8_t> bootAnimMode{0}; // 0=循环动画 1=滚动地址
std::atomic<bool> bootScrollDone{false};
uint32_t bootAnimTotalMs = 0;
uint32_t bootAnimStartMs = 0;     // startBootAnimation 时刻：stop 时算"睡到本轮播完"
uint32_t bootAnimTaskStartMs = 0; // 帧源起点：renderBootFrame 的 elapsed
String bootAddress;
uint32_t bootScrollStartMs = 0;
float bootAnimSavedGamma = ColorGrade::DEFAULT_GAMMA;
uint8_t bootAnimSavedBrightness = 255;
constexpr uint8_t BOOT_ANIM_BRIGHTNESS = 60;
constexpr uint32_t BOOT_SCROLL_SPEED_PX_S = 15;   // 地址滚动速度（px/秒）：3×5 小字一帧挪 0.5px，慢才看得清
constexpr uint32_t BOOT_ADDRESS_HOLD_MS = 2000;   // 地址放得下时居中停留

void drawBootIdleFrame()
{
    canvas.clear();
    const String msg = "BOOT";
    const int x = max(0, (static_cast<int>(canvas.width()) - canvas.smallTextWidth(msg)) / 2);
    canvas.drawSmallText3x5(msg, x, 1, 0x00AAFF);
}

// 地址帧：放得下就居中停 BOOT_ADDRESS_HOLD_MS，放不下从右向左滚出屏幕
void drawBootAddressFrame(uint32_t nowMs)
{
    canvas.clear();
    const int textW = canvas.smallTextWidth(bootAddress);
    const uint32_t elapsed = nowMs - bootScrollStartMs;
    int x;
    if (textW <= static_cast<int>(canvas.width()))
    {
        x = (canvas.width() - textW) / 2;
        if (elapsed >= BOOT_ADDRESS_HOLD_MS)
            bootScrollDone.store(true);
    }
    else
    {
        x = canvas.width() - static_cast<int>(elapsed * BOOT_SCROLL_SPEED_PX_S / 1000);
        if (x + textW < 0)
            bootScrollDone.store(true);
    }
    canvas.drawSmallText3x5(bootAddress, x, 1, 0x00E5FF);
}

// 开机动画帧源：由 RenderScheduler 的独立任务按 33ms 周期调用。
// 两阶段（循环动画 → 滚地址）靠 bootAnimMode 切换，与所有权无关；
// "本轮播完再滚地址"仍由 stop 方睡到周期边界保证。
static void bootFrameFn(uint32_t nowMs)
{
    if (bootAnimMode.load() == 1)
        drawBootAddressFrame(nowMs);
    else
        renderBootFrame(nowMs - bootAnimTaskStartMs);
    presentFrame();
}

void DisplayManager_::startBootAnimation(uint16_t fallbackDurationMs)
{
    // 已有 owner（重复启动 / 别的任务在跑）时直接返回，不再靠独立 bool 标志
    if (!RenderScheduler.mainLoopOwns())
        return;

    // 固定亮度、绕过 gamma：开机就是要让用户确认"灯珠是好的"，
    // 分级曲线会改变动画作者的预期观感
    bootAnimSavedGamma = colorGrade.gamma();
    bootAnimSavedBrightness = colorGrade.brightness();
    colorGrade.setGamma(1.0f);
    colorGrade.setBrightness(BOOT_ANIM_BRIGHTNESS);

    // 只播一遍：优先用户上传的 boot.nci，其次内置 boot，最后程序动画兜底
    bootAnimTotalMs = IconStore.animationDurationMs("boot");
    if (!bootAnimTotalMs)
        if (const BuiltinIcon *builtin = IconData::find("boot"))
            bootAnimTotalMs = NciIcon::memDurationMs(builtin->data, builtin->length);
    if (!bootAnimTotalMs)
        bootAnimTotalMs = fallbackDurationMs;

    bootAnimMode.store(0);
    bootScrollDone.store(false);
    bootAnimStartMs = millis();
    bootAnimTaskStartMs = bootAnimStartMs;
    if (!RenderScheduler.startTask(RenderOwner::BootAnimation, "bootanim", 33, bootFrameFn))
    {
        // 任务创建失败：退回阻塞播放（老行为），画面至少动过一遍。
        // 所有权已回滚为 MainLoop，stopBootAnimation 会直接返回，所以这里
        // 必须自己恢复 gamma/亮度——重构前这条兜底路径遗漏了恢复，设备会
        // 一直跑在 gamma=1.0 直到重启。
        const uint32_t start = millis();
        while (millis() - start < bootAnimTotalMs)
        {
            const uint32_t elapsed = millis() - start;
            renderBootFrame(elapsed < bootAnimTotalMs ? elapsed : bootAnimTotalMs - 1);
            presentFrame();
            delay(25);
        }
        drawBootIdleFrame();
        presentFrame(true);
        colorGrade.setGamma(bootAnimSavedGamma);
        colorGrade.setBrightness(bootAnimSavedBrightness);
    }
}

void DisplayManager_::stopBootAnimation(const String &address)
{
    if (RenderScheduler.owner() != RenderOwner::BootAnimation)
        return;

    // 有地址（WiFi 连上了）：先睡到当前这一轮动画播完（下一个周期边界），
    // 再切到滚动阶段滚一遍地址，等它滚完
    if (address.length())
    {
        if (bootAnimTotalMs)
        {
            const uint32_t elapsed = millis() - bootAnimStartMs;
            const uint32_t remain = bootAnimTotalMs - elapsed % bootAnimTotalMs;
            if (remain < bootAnimTotalMs) // 恰好在边界上就不睡
                delay(remain);
        }
        bootAddress = address;
        bootScrollStartMs = millis();
        bootScrollDone.store(false);
        bootAnimMode.store(1);
        // 超时预算 = 滚动全程 + 余量
        const int textW = canvas.smallTextWidth(address);
        const uint32_t scrollMs = textW <= static_cast<int>(canvas.width())
                                      ? BOOT_ADDRESS_HOLD_MS
                                      : (canvas.width() + textW) * 1000 / BOOT_SCROLL_SPEED_PX_S;
        const uint32_t deadline = millis() + scrollMs + 1000;
        while (!bootScrollDone.load() && millis() < deadline)
            delay(20);
    }

    // 归还画布所有权（等任务真正退出由 RenderScheduler 统一处理）
    RenderScheduler.stopTask(RenderOwner::BootAnimation);

    colorGrade.setGamma(bootAnimSavedGamma);
    colorGrade.setBrightness(bootAnimSavedBrightness);
}

void DisplayManager_::setProvisioningMode(bool enabled)
{
    provisioningMode = enabled;
    if (enabled)
        setProvisioningStatus(ProvisioningDisplayStatus::Waiting);
    lastFrameMs = 0;
}

void DisplayManager_::setProvisioningStatus(ProvisioningDisplayStatus status)
{
    provisioningStatus = status;
    provisioningStatusSinceMs = millis();
    // 包括 Success：运行时配网成功也要进配网画面，才能看到 OK + 滚动的新 IP
    provisioningMode = true;
    lastFrameMs = 0;
}

void DisplayManager_::setProvisioningMessage(const String &message)
{
    provisioningMessage = message;
}

bool DisplayManager_::isProvisioningMode() const
{
    return provisioningMode;
}

void DisplayManager_::setBrightness(uint8_t value)
{
    if (brightness == value)
        return;
    brightness = value;
    updateActualBrightness();
    lastFrameMs = 0;  // 亮度变化要立刻重推一帧才会生效
    markDisplaySettingsDirty();
}

uint8_t DisplayManager_::getBrightness() const
{
    return brightness;
}

void DisplayManager_::setPower(bool enabled)
{
    if (powerEnabled == enabled)
        return;
    powerEnabled = enabled;
    lastFrameMs = 0;
    markDisplaySettingsDirty();
}

bool DisplayManager_::getPower() const
{
    return powerEnabled;
}

void DisplayManager_::nextApp()
{
    appHost.next();
    lastFrameMs = 0;  // 立刻出下一帧，别让按键响应等最多 100ms
}

void DisplayManager_::previousApp()
{
    appHost.previous();
    lastFrameMs = 0;
}

bool DisplayManager_::switchToApp(const String &name, bool fast)
{
    const bool ok = appHost.switchTo(name, fast);
    if (ok)
        lastFrameMs = 0;
    return ok;
}

String DisplayManager_::getAppsJson() const
{
    return appHost.appsJson();
}

void DisplayManager_::handleButton(ButtonEvent event)
{
    const uint32_t now = millis();

    // 1. 通知激活时：Select 短按优先关通知（其余键照常走默认动作）
    if (NotificationManager.isActive() && event == ButtonEvent::SelectShort)
    {
        NotificationManager.dismiss();
        return;
    }

    // 2. 电源关闭时只响应 Select（恢复电源），其余键忽略，避免黑屏下误操作
    if (!powerEnabled && event != ButtonEvent::SelectShort && event != ButtonEvent::SelectLong)
        return;

    // 3. 计时器模态页面：按键全归它。SELECT 长按两级语义——计时/暂停中先取消，
    //    已空闲（设值态）再按则退出页面回轮换。未消费的键吞掉，不切页
    if (timerPageActive)
    {
        if (event == ButtonEvent::SelectLong && timerApp.isIdle())
        {
            timerPageActive = false;
            appHost.setRotationSuspended(false);
            lastFrameMs = 0;
            return;
        }
        timerApp.onButton(event, now);
        lastFrameMs = 0;
        return;
    }

    // 4. 当前应用优先消费（计数器等）
    if (appHost.dispatchButton(event, now))
        return;

    // 5. 全局默认动作，与旧版按键行为一致
    switch (event)
    {
    case ButtonEvent::LeftShort:
        previousApp();
        break;
    case ButtonEvent::RightShort:
        nextApp();
        break;
    case ButtonEvent::SelectShort:
        setPower(!powerEnabled);
        break;
    case ButtonEvent::SelectLong:
        // 长按 SELECT = 计时器页（原来的"回 Time 页"让位：短按左右键一样能转回去）
        setPower(true);
        timerPageActive = true;
        appHost.setRotationSuspended(true);
        lastFrameMs = 0;
        break;
    case ButtonEvent::LeftLong:
    {
        uint8_t b = brightness;
        b = (b > 25) ? static_cast<uint8_t>(b - 25) : 10;
        setBrightness(b);
        break;
    }
    case ButtonEvent::RightLong:
    {
        uint8_t b = brightness;
        b = (b <= 230) ? static_cast<uint8_t>(b + 25) : 255;
        setBrightness(b);
        break;
    }
    }
}

AppManageResult DisplayManager_::setAppEnabled(const String &appName, bool enabled)
{
    IApp *app = appHost.find(appName);
    if (!app)
        return AppManageResult::NoSuchApp;

    if (!enabled && appHost.isEnabled(app->name()) && appHost.enabledCount() <= 1)
        return AppManageResult::LastEnabled;

    if (!appHost.setEnabled(app->name(), enabled))
        return AppManageResult::LastEnabled;

    if (!SettingsStore.saveAppDisabled(appHost.disabledCsv()))
        return AppManageResult::StorageError;

    lastFrameMs = 0;
    return AppManageResult::Ok;
}

AppManageResult DisplayManager_::setAppDurationMs(const String &appName, uint32_t durationMs)
{
    IApp *app = appHost.find(appName);
    if (!app)
        return AppManageResult::NoSuchApp;

    // 0 = 恢复继承全局；其余给个合理区间，太短根本没机会看清
    if (durationMs != 0 && (durationMs < 1000 || durationMs > 60000))
        return AppManageResult::InvalidValue;

    if (!appHost.setSlotDuration(app->name(), durationMs))
        return AppManageResult::NoSuchApp;
    if (!SettingsStore.saveAppDuration(app->name(), durationMs))
        return AppManageResult::StorageError;

    // 当前正在显示的 app 改了时长：从此刻重新计时，避免已经"超时"而立刻被切走
    if (app == appHost.currentApp())
    {
        appHost.resetRotation();
        lastFrameMs = 0;
    }
    return AppManageResult::Ok;
}

// 轮换名单里没有的"页面应用"（目前只有计时器）也走 settings 通道
static IApp *findAppIncludingPages(AppHost &host, IApp *timer, const String &appName)
{
    if (IApp *app = host.find(appName))
        return app;
    if (timer && appName.equalsIgnoreCase(timer->name()))
        return timer;
    return nullptr;
}

String DisplayManager_::getAppSettingsJson(const String &appName, bool &found)
{
    IApp *app = findAppIncludingPages(appHost, &timerApp, appName);
    found = (app != nullptr);
    return app ? app->settingsJson() : String(F("{}"));
}

bool DisplayManager_::patchAppSettings(const String &appName, const String &body, String &error, bool &found)
{
    IApp *app = findAppIncludingPages(appHost, &timerApp, appName);
    found = (app != nullptr);
    if (!app)
        return false;

    StaticJsonDocument<384> doc;
    const DeserializationError err = deserializeJson(doc, body);
    if (err || !doc.is<JsonObject>())
    {
        error = F("invalid JSON object");
        return false;
    }

    if (!app->patchSettings(doc.as<JsonObjectConst>(), error))
        return false;

    // 颜色可能改了，立刻重绘
    lastFrameMs = 0;
    return true;
}

uint32_t DisplayManager_::getTextColor() const
{
    return globalTextColor;
}

bool DisplayManager_::setTextColor(uint32_t rgb)
{
    globalTextColor = rgb & 0xFFFFFF;
    appHost.broadcastGlobalTextColor(globalTextColor);
    return true;
}

AppManageResult DisplayManager_::setAppOrder(const String &orderCsv, const String &disabledCsv, String &error)
{
    // 备份：整个调用要么全成要么不动
    const String oldOrder = appHost.orderCsv();
    const String oldDisabled = appHost.disabledCsv();

    if (orderCsv.length() && !appHost.applyOrderCsv(orderCsv, error))
        return AppManageResult::UnknownApp;

    if (!appHost.applyDisabledCsv(disabledCsv, true, &error))
    {
        // 回滚到请求前的状态
        String ignored;
        appHost.applyOrderCsv(oldOrder, ignored);
        appHost.applyDisabledCsv(oldDisabled, false, nullptr);
        // strict 模式失败只有两种：名单全禁（保底），或存在未知名
        if (error.startsWith("cannot disable"))
            return AppManageResult::LastEnabled;
        return AppManageResult::UnknownApp;
    }

    if (!SettingsStore.saveAppOrder(appHost.orderCsv()) ||
        !SettingsStore.saveAppDisabled(appHost.disabledCsv()))
        return AppManageResult::StorageError;

    lastFrameMs = 0;
    return AppManageResult::Ok;
}

AppIconResult DisplayManager_::setAppIcon(const String &appName, const String &iconName)
{
    IApp *app = appHost.find(appName);
    if (!app)
        return AppIconResult::NoSuchApp;

    // 只接受真实存在的图标：上传过的文件，或内置图标名
    if (iconName.length() && !IconStore.exists(iconName) && !IconData::find(iconName))
        return AppIconResult::NoSuchIcon;

    if (!app->setIconName(iconName))
        return AppIconResult::NotSupported;

    // 用 app 自己的名字做 NVS key，避免大小写/别名写重
    if (!SettingsStore.saveAppIcon(app->name(), iconName))
        return AppIconResult::StorageError;

    // 立即重绘，不用等下一拍
    lastFrameMs = 0;
    return AppIconResult::Ok;
}

void DisplayManager_::releaseIcon(const String &iconName)
{
    if (!iconName.length())
        return;

    bool changed = false;
    for (uint8_t i = 0; i < appHost.count(); ++i)
    {
        IApp *app = appHost.at(i);
        if (!app || !app->iconName().equalsIgnoreCase(iconName))
            continue;
        app->setIconName(String());
        SettingsStore.saveAppIcon(app->name(), "");
        changed = true;
    }
    if (changed)
        lastFrameMs = 0;
}

// ---- 天气应用包装 ----

String DisplayManager_::getWeatherJson()
{
    return weatherApp.stateJson();
}

bool DisplayManager_::setWeatherConfig(double lat, double lon, int8_t autoUpdate, int16_t intervalMin)
{
    return weatherApp.setConfig(lat, lon, autoUpdate, intervalMin);
}

void DisplayManager_::pushWeatherData(float tempC, int code, const String &text, float windKmh,
                                      float gustKmh, float windDirDeg)
{
    weatherApp.setData(tempC, code, text, windKmh, gustKmh, windDirDeg);
}

bool DisplayManager_::refreshWeather()
{
    return weatherApp.requestRefresh();
}

WeatherIconResult DisplayManager_::setWeatherIcon(const String &condition, const String &iconName)
{
    switch (weatherApp.setIcon(condition, iconName))
    {
    case WeatherApp::IconBindResult::Ok:
        lastFrameMs = 0; // 立即重绘，不用等下一拍
        return WeatherIconResult::Ok;
    case WeatherApp::IconBindResult::NoSuchCondition:
        return WeatherIconResult::NoSuchCondition;
    case WeatherApp::IconBindResult::StorageError:
        return WeatherIconResult::StorageError;
    case WeatherApp::IconBindResult::NoSuchIcon:
    default:
        return WeatherIconResult::NoSuchIcon;
    }
}

WindIconResult DisplayManager_::setWindIcon(const String &direction, const String &iconName)
{
    switch (windApp.setDirIcon(direction, iconName))
    {
    case WindApp::IconBindResult::Ok:
        lastFrameMs = 0; // 立即重绘，不用等下一拍
        return WindIconResult::Ok;
    case WindApp::IconBindResult::NoSuchDirection:
        return WindIconResult::NoSuchDirection;
    case WindApp::IconBindResult::StorageError:
        return WindIconResult::StorageError;
    case WindApp::IconBindResult::NoSuchIcon:
    default:
        return WindIconResult::NoSuchIcon;
    }
}

String DisplayManager_::getWindIconsJson()
{
    return windApp.dirIconsJson();
}

void DisplayManager_::showToast(const String &message, uint16_t durationMs, uint32_t color)
{
    toastMessage = message;
    toastUntilMs = millis() + durationMs;
    toastColor = color;
}

bool DisplayManager_::isToastActive() const
{
    return (toastUntilMs != 0 && millis() < toastUntilMs);
}

String DisplayManager_::getDisplayJson() const
{
    String json = "{\"width\":";
    json += MATRIX_WIDTH;
    json += ",\"height\":";
    json += MATRIX_HEIGHT;
    json += ",\"brightness\":";
    json += brightness;
    json += ",\"actualBrightness\":";
    json += currentAppliedBrightness;
    json += ",\"power\":";
    json += powerEnabled ? "true" : "false";
    json += ",\"pin\":";
    json += MATRIX_PIN;
    json += ",\"layout\":\"";
    json += canvas.layoutName();
    json += "\",\"currentApp\":\"";
    json += appHost.currentName();
    json += "\",\"appDurationMs\":";
    json += appHost.appDuration();
    json += ",\"transition\":\"";
    json += appHost.transitionName();
    json += "\",\"transitionDirection\":\"";
    json += appHost.reverseDirection() ? "reverse" : "normal";
    json += "\",\"transitionDurationMs\":";
    json += appHost.transitionDuration();
    json += ",\"transitionEffects\":";
    json += transitionNamesJson();
    json += ",\"timeFormat\":\"";
    json += timeApp.formatName();
    json += "\",\"dateFormat\":\"";
    json += dateApp.formatName();
    json += "\",\"showWeekday\":";
    json += dateApp.showWeekday() ? "true" : "false";
    json += ",\"textColor\":\"";
    json += ColorUtil::format(globalTextColor);
    json += '"';
    json += ",\"nightMode\":";
    json += nightModeEnabled ? "true" : "false";
    json += ",\"nightBrightness\":";
    json += nightBrightness;
    json += ",\"nightStartHour\":";
    json += nightStartHour;
    json += ",\"nightEndHour\":";
    json += nightEndHour;
    json += ",\"gamma\":";
    json += String(colorGrade.gamma(), 2);
    json += ",\"autoBrightness\":";
    json += autoBrightnessEnabled ? "true" : "false";
    json += ",\"ldrAdcDark\":";
    json += ldrAdcDark;
    json += ",\"ldrAdcBright\":";
    json += ldrAdcBright;
    json += ",\"ldrGamma\":";
    json += String(ldrGamma, 2);
    json += ",\"ldrSmoothingMs\":";
    json += ldrSmoothingMs;
    json += ",\"ldrRaw\":";
    json += ldrLastRaw; // 最近一次 LDR 原始采样，校准 dark/bright 端点用
    json += ",\"provisioning\":";
    json += provisioningMode ? "true" : "false";
    json += ",\"provisioningStatus\":";
    json += static_cast<uint8_t>(provisioningStatus);
    json += ",\"provisioningMessage\":\"";
    json += provisioningMessage;
    json += "\"}";
    return json;
}

uint32_t DisplayManager_::screenFrameSeq() const
{
    // 奇数表示快照正在写入，屏蔽低位后即为「已完成帧」的序号
    return previewSeq.load(std::memory_order_acquire) >> 1;
}

String DisplayManager_::getScreenJson(const char *layer, uint32_t &seqOut) const
{
    const bool useContent = layer && strcmp(layer, "content") == 0;
    const CRGB *src = useContent ? previewContentLeds : previewLeds;

    // seqlock 读侧：读前 / 读后各取一次序号，一致且为偶数才认为这一帧完整。
    // 写入窗口只有两次 768B memcpy（几 µs），重试 4 次足够；极端情况下仍
    // 不稳定就沿用最后一次拷到的快照，绝不让 HTTP handler 卡在自旋里。
    uint32_t seq = 0;
    bool stable = false;
    for (uint8_t retry = 0; retry < 4; ++retry)
    {
        const uint32_t before = previewSeq.load(std::memory_order_acquire);
        if (before & 1u)
            continue;
        memcpy(snapshotBuf, src, sizeof(snapshotBuf));
        const uint32_t after = previewSeq.load(std::memory_order_acquire);
        if (after == before)
        {
            seq = before >> 1;
            stable = true;
            break;
        }
    }
    if (!stable)
        seq = previewSeq.load(std::memory_order_acquire) >> 1;
    seqOut = seq;

    // 复用同布局画布的 toJson()，保证 pixels[y*32+x] 与旧版逐像素语义一致；
    // 再追加 seq / layer（旧客户端忽略未知字段即可）。
    String json = previewCanvas.toJson();
    json.remove(json.length() - 1); // 去掉末尾 '}'
    json += ",\"seq\":";
    json += seq;
    json += ",\"layer\":\"";
    json += useContent ? "content" : "output";
    json += "\"}";
    return json;
}

String DisplayManager_::getScreenJson() const
{
    uint32_t ignored;
    return getScreenJson("output", ignored);
}

bool DisplayManager_::patchDisplay(const String &json, String &error)
{
    StaticJsonDocument<384> doc;
    DeserializationError err = deserializeJson(doc, json);
    if (err)
    {
        error = "invalid JSON";
        return false;
    }

    if (doc.containsKey("brightness"))
    {
        int value = doc["brightness"].as<int>();
        if (value < 0 || value > 255)
        {
            error = "brightness must be 0..255";
            return false;
        }
        setBrightness(static_cast<uint8_t>(value));
    }

    if (doc.containsKey("power"))
        setPower(doc["power"].as<bool>());

    if (doc.containsKey("textColor"))
    {
        uint32_t rgb = 0;
        if (!ColorUtil::parse(doc["textColor"], rgb))
        {
            error = "textColor must be #RRGGBB, [r,g,b] or 0xRRGGBB";
            return false;
        }
        setTextColor(rgb);
        markDisplaySettingsDirty();
    }

    if (doc.containsKey("appDurationMs"))
    {
        uint32_t value = doc["appDurationMs"].as<uint32_t>();
        if (value != 0 && value < 1000)
        {
            error = "appDurationMs must be 0 or >= 1000";
            return false;
        }
        appHost.setAppDuration(value);
        markDisplaySettingsDirty();
    }

    bool transitionChanged = false;
    uint8_t nextTransition = appHost.transitionId();
    uint16_t nextTransitionDuration = appHost.transitionDuration();
    bool nextReverse = appHost.reverseDirection();

    if (doc.containsKey("transition"))
    {
        String name = doc["transition"].as<String>();
        if (!parseTransitionName(name, nextTransition))
        {
            error = "transition must be one of: ";
            error += transitionNamesHelp();
            return false;
        }
        transitionChanged = true;
    }

    if (doc.containsKey("transitionDirection"))
    {
        String value = doc["transitionDirection"].as<String>();
        if (value.equalsIgnoreCase("reverse"))
            nextReverse = true;
        else if (value.equalsIgnoreCase("normal"))
            nextReverse = false;
        else
        {
            error = "transitionDirection must be normal or reverse";
            return false;
        }
        transitionChanged = true;
    }

    if (doc.containsKey("transitionDurationMs"))
    {
        int value = doc["transitionDurationMs"].as<int>();
        if (value < 0 || value > 3000)
        {
            error = "transitionDurationMs must be 0..3000";
            return false;
        }
        nextTransitionDuration = static_cast<uint16_t>(value);
        transitionChanged = true;
    }

    if (transitionChanged)
    {
        appHost.setTransition(nextTransition, nextTransitionDuration);
        appHost.setReverseDirection(nextReverse);
        markDisplaySettingsDirty();
    }

    bool appFormatChanged = false;
    if (doc.containsKey("timeFormat"))
    {
        TimeApp::Format format;
        String value = doc["timeFormat"].as<String>();
        if (!TimeApp::parseFormat(value, format))
        {
            error = "timeFormat must be HH:mm, HH:mm:ss, H:mm, h:mmA, h:mm:ssA, 24h or 12h";
            return false;
        }
        timeApp.setFormat(format);
        appFormatChanged = true;
    }

    if (doc.containsKey("dateFormat"))
    {
        DateApp::Format format;
        String value = doc["dateFormat"].as<String>();
        if (!DateApp::parseFormat(value, format))
        {
            error = "dateFormat must be MM-DD, DD.MM, YY-MM-DD or MM/DD";
            return false;
        }
        dateApp.setFormat(format);
        appFormatChanged = true;
    }

    if (doc.containsKey("showWeekday"))
    {
        dateApp.setShowWeekday(doc["showWeekday"].as<bool>());
        appFormatChanged = true;
    }

    if (doc.containsKey("nightMode"))
    {
        nightModeEnabled = doc["nightMode"].as<bool>();
        appFormatChanged = true;
    }

    if (doc.containsKey("nightBrightness"))
    {
        int val = doc["nightBrightness"].as<int>();
        if (!doc["nightBrightness"].is<int>() || val < 0 || val > 255)
        {
            error = "nightBrightness must be 0..255";
            return false;
        }
        nightBrightness = static_cast<uint8_t>(val);
        appFormatChanged = true;
    }

    if (doc.containsKey("nightStartHour"))
    {
        int val = doc["nightStartHour"].as<int>();
        if (!doc["nightStartHour"].is<int>() || val < 0 || val > 23)
        {
            error = "nightStartHour must be 0..23";
            return false;
        }
        nightStartHour = static_cast<uint8_t>(val);
        appFormatChanged = true;
    }

    if (doc.containsKey("nightEndHour"))
    {
        int val = doc["nightEndHour"].as<int>();
        if (!doc["nightEndHour"].is<int>() || val < 0 || val > 23)
        {
            error = "nightEndHour must be 0..23";
            return false;
        }
        nightEndHour = static_cast<uint8_t>(val);
        appFormatChanged = true;
    }

    if (doc.containsKey("autoBrightness"))
    {
        if (!doc["autoBrightness"].is<bool>())
        {
            error = "autoBrightness must be boolean";
            return false;
        }
        const bool enabled = doc["autoBrightness"].as<bool>();
        if (enabled && !autoBrightnessEnabled)
            ldrSmoothReady = false; // 开启时重新采底，不从旧值爬
        autoBrightnessEnabled = enabled;
        appFormatChanged = true;
    }

    if (doc.containsKey("ldrAdcDark"))
    {
        int val = doc["ldrAdcDark"].as<int>();
        if (!doc["ldrAdcDark"].is<int>() || val < 0 || val > 4095)
        {
            error = "ldrAdcDark must be 0..4095";
            return false;
        }
        if (static_cast<uint16_t>(val) == ldrAdcBright)
        {
            error = "ldrAdcDark must differ from ldrAdcBright";
            return false;
        }
        ldrAdcDark = static_cast<uint16_t>(val);
        appFormatChanged = true;
    }

    if (doc.containsKey("ldrAdcBright"))
    {
        int val = doc["ldrAdcBright"].as<int>();
        if (!doc["ldrAdcBright"].is<int>() || val < 0 || val > 4095)
        {
            error = "ldrAdcBright must be 0..4095";
            return false;
        }
        if (static_cast<uint16_t>(val) == ldrAdcDark)
        {
            error = "ldrAdcBright must differ from ldrAdcDark";
            return false;
        }
        ldrAdcBright = static_cast<uint16_t>(val);
        appFormatChanged = true;
    }

    if (doc.containsKey("ldrGamma"))
    {
        if (!doc["ldrGamma"].is<float>())
        {
            error = "ldrGamma must be a number (0.5..4.0)";
            return false;
        }
        const float value = doc["ldrGamma"].as<float>();
        if (value < 0.5f || value > 4.0f)
        {
            error = "ldrGamma must be 0.5..4.0";
            return false;
        }
        ldrGamma = value;
        appFormatChanged = true;
    }

    if (doc.containsKey("ldrSmoothingMs"))
    {
        int val = doc["ldrSmoothingMs"].as<int>();
        if (!doc["ldrSmoothingMs"].is<int>() || val < 0 || val > 10000)
        {
            error = "ldrSmoothingMs must be 0..10000";
            return false;
        }
        ldrSmoothingMs = static_cast<uint16_t>(val);
        appFormatChanged = true;
    }

    if (doc.containsKey("gamma"))
    {
        if (!doc["gamma"].is<float>())
        {
            error = "gamma must be a number (0.5..4.0)";
            return false;
        }
        const float value = doc["gamma"].as<float>();
        if (value < ColorGrade::MIN_GAMMA || value > ColorGrade::MAX_GAMMA)
        {
            error = "gamma must be 0.5..4.0";
            return false;
        }
        colorGrade.setGamma(value);
        // gamma 变了要立刻重推一帧（分级输出全变）
        lastFrameMs = 0;
        markDisplaySettingsDirty();
    }

    if (appFormatChanged)
    {
        updateActualBrightness();
        markDisplaySettingsDirty();
    }

    return true;
}

void DisplayManager_::flushSettings(bool force)
{
    flushDisplaySettingsIfDirty(millis(), force);
}
