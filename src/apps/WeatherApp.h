#ifndef WEATHERAPP_H
#define WEATHERAPP_H

#include "apps/IApp.h"

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

// 天气应用：左侧 8x8 天气图标，右侧多屏文字（温度℃ → 状况，上下滑动轮换）。
//
// 数据有两个来源，互不冲突：
//   1. 自动拉取：Open-Meteo（免费、无需 key），按 intervalMin 周期 HTTPS 请求，
//      需要先在 config 里写入经纬度并打开 autoUpdate
//   2. 手动推送：PUT /api/v1/apps/Weather/data，适合家里已有 HA/脚本聚合数据的场景
// 手动推送立即生效；下一次自动拉取成功后会覆盖它（数据本来就是会更新的东西）。
//
// 图标按天气类型绑定：7 种状况（sun/suncloud/cloud/fog/rain/snow/storm）各自可以
// 绑定图标库里的任意图标（上传的 NCI2 动画 或 内置图标，如 weather_rain）。
// 未绑定的状况回退到固件内置的程序位图；绑定的文件被删了也回退，不会黑屏。
//
// 拉取是非阻塞的：tick() 只到点通知一个 FreeRTOS 后台任务，HTTPS 请求（含 TLS 握手，
// 最坏几秒）全部发生在任务上下文里，画面渲染与 HTTP 服务器不受影响。
//
// 配置（经纬度/开关/周期）与图标绑定存 NVS namespace "weather"，掉电不丢；
// 天气数据本身不持久化——重启后等下一次拉取或推送。
class WeatherApp : public IApp
{
public:
    enum class Source : uint8_t
    {
        None = 0,   // 还没有任何数据
        Manual = 1, // API 推送
        Fetch = 2   // Open-Meteo 拉取
    };

    enum class IconBindResult : uint8_t
    {
        Ok = 0,
        NoSuchCondition = 1, // 状况名不是 7 种之一
        NoSuchIcon = 2,      // 图标在库（文件 + 内置）里不存在
        StorageError = 3
    };

    // 7 种天气状况的规范名（与 WMO 码的映射见 glyphForCode）
    static constexpr uint8_t CONDITION_COUNT = 7;
    static const char *conditionName(uint8_t index); // 0..6，越界返回 nullptr
    static int conditionIndex(const String &name);   // 大小写不敏感，未知名返回 -1

    const char *name() const override;
    void render(MatrixCanvas &canvas) override;
    void onEnter(uint32_t nowMs) override;
    void tick(uint32_t nowMs) override;
    // 两页滑动的切换段内请求 40FPS，否则 10FPS 下滑动只有几帧、明显卡顿
    bool wantsFastRefresh(uint32_t nowMs) const override;

    // ---- 配置（持久化）----
    // 部分更新语义：lat/lon 用 isnan 表示不修改；autoUpdate <0 不修改；intervalMin <=0 不修改
    bool setConfig(double lat, double lon, int8_t autoUpdate, int16_t intervalMin);

    // ---- 图标绑定（持久化）----
    // iconName 为空 = 解绑回程序位图；非空必须在图标库里真实存在（文件或内置）
    IconBindResult setIcon(const String &condition, const String &iconName);
    String iconFor(const String &condition) const;

    // ---- 数据 ----
    // code 传 -1 表示未知（画占位图标）；text 为空串表示用默认多屏（温度/状况）；
    // windKmh/gustKmh/windDirDeg 传 NAN 表示无该项数据（Wind 应用读这些值）
    void setData(float tempC, int code, const String &text, float windKmh = NAN,
                 float gustKmh = NAN, float windDirDeg = NAN);
    // 下次 tick 立即拉取（绕过周期计时），返回 false 表示没配经纬度或没开自动更新
    bool requestRefresh();

    // 风速（km/h，Open-Meteo wind_speed_10m 原生单位）：供 Wind 应用读取
    bool hasWind() const { return hasWind_; }
    float windKmh() const { return windKmh_; }
    // 阵风（km/h，wind_gusts_10m：3s 滑动窗口最大风速）
    bool hasGust() const { return hasGust_; }
    float gustKmh() const { return gustKmh_; }
    // 风向（度，wind_direction_10m，气象惯例 = 风的来向，0=北 90=东）
    bool hasWindDir() const { return hasDir_; }
    uint16_t windDirDeg() const { return windDirDeg_; }

    // ---- 个性化设置（NVS namespace "weather"）----
    // textColor：温度页/推送文字颜色，null = 出厂橙
    // conditionColor：状况页颜色，null = 按天气类型着色的语义色（rain 蓝 / sun 黄 …）
    String settingsJson() const override;
    bool patchSettings(JsonObjectConst obj, String &error) override;

    // ---- 状态（供 API 序列化）----
    String stateJson() const;
    bool hasData() const;

private:
    enum class Glyph : uint8_t
    {
        Unknown = 0,
        Sun,
        SunCloud,
        Cloud,
        Fog,
        Rain,
        Snow,
        Storm
    };

    // 一屏文字：内容 + 颜色（温度橙、状况随天气类型着色）。
    // degree = true 表示温度页：数字后面补画 2x2 度圈 + "C"（3x5 字体没有 ℃ 字形，合成显示）
    struct TextPage
    {
        String text;
        uint32_t color;
        bool degree = false;
    };

    // 任务 → tick 的结果交接块（任务写完所有字段后最后才置 resultReady_）
    struct FetchResult
    {
        bool ok = false;
        float tempC = 0.0f;
        float windKmh = NAN; // 无字段时保持 NAN（Open-Meteo 老响应兼容）
        float gustKmh = NAN;
        float windDirDeg = NAN;
        int code = -1;
        char error[64] = {0}; // 够放 "json:IncompleteInput len=368"
    };

    static constexpr uint16_t DEFAULT_INTERVAL_MIN = 10;
    static constexpr uint16_t MIN_INTERVAL_MIN = 1;
    static constexpr uint16_t MAX_INTERVAL_MIN = 180;
    // 拉取失败后的重试间隔（不等到下个完整周期）
    static constexpr uint32_t RETRY_MS = 60000;
    // 任务内单次 HTTPS 请求的硬上限
    static constexpr uint16_t HTTP_TIMEOUT_MS = 4000;
    // TLS 握手 + HTTPClient 的栈需求，8KB 够用
    static constexpr uint32_t FETCH_TASK_STACK = 8192;

    // 多屏文字节奏：每屏停留 2.6s，上下滑动切换 0.6s
    static constexpr uint32_t PAGE_HOLD_MS = 2600;
    static constexpr uint32_t PAGE_SLIDE_MS = 600;
    // 滑动行程：文字区 8 行，当前页向上滑出、下一页从底部滑入
    static constexpr int SLIDE_TRAVEL = 8;

    // 配置（NVS）
    bool configLoaded_ = false;
    double lat_ = 0.0;
    double lon_ = 0.0;
    bool autoUpdate_ = false;
    uint16_t intervalMin_ = DEFAULT_INTERVAL_MIN;
    bool hasLocation_ = false;

    // 图标绑定（NVS）：按状况索引，空串 = 未绑定（用程序位图）
    String iconFor_[CONDITION_COUNT];

    // 颜色（NVS）：has* = 用户显式配置过
    static constexpr uint32_t DEFAULT_TEXT_COLOR = 0xFFAA33;
    bool hasTextColor_ = false;
    uint32_t textColor_ = DEFAULT_TEXT_COLOR;
    bool hasConditionColor_ = false;
    uint32_t conditionColor_ = 0;
    // 生效的值
    uint32_t resolvedTextColor() const { return hasTextColor_ ? textColor_ : DEFAULT_TEXT_COLOR; }
    bool saveColors();

    // 数据（内存，只有主循环写）
    Source source_ = Source::None;
    float tempC_ = 0.0f;
    bool hasTemp_ = false;
    float windKmh_ = 0.0f;
    bool hasWind_ = false;
    float gustKmh_ = 0.0f;
    bool hasGust_ = false;
    uint16_t windDirDeg_ = 0;
    bool hasDir_ = false;
    uint8_t code_ = 0xFF; // 0xFF = 未知
    String text_;         // 手动推送的自定义文字，空 = 自动多屏
    uint32_t updatedAtMs_ = 0;

    // 拉取调度（主循环侧）
    uint32_t lastFetchMs_ = 0; // 上次发起拉取的时刻（成功或失败都记）
    bool fetchPending_ = true; // 开机后第一件事就是尝试拉一次
    bool lastFetchOk_ = false;
    String lastError_; // 最近一次失败原因（供 API 诊断）

    // 后台任务（跨核交接，volatile）
    TaskHandle_t fetchTask_ = nullptr;
    volatile bool fetchInFlight_ = false; // tick 置 true，任务完成时置 false
    volatile bool resultReady_ = false;   // 任务置 true，tick 消费后置 false
    FetchResult result_;

    void loadConfigIfNeeded();
    bool saveConfig();
    bool saveIcons();
    void ensureFetchTask();
    // 任务上下文：执行 HTTPS 请求并写 result_（阻塞只卡这个任务）
    void runFetch();
    // 主循环上下文：把 result_ 应用到显示数据
    void applyFetchResult(uint32_t nowMs);
    static void fetchTaskThunk(void *param);

    static Glyph glyphForCode(uint8_t code);
    static uint8_t glyphIndex(Glyph glyph); // Glyph → 状况索引 0..6（Unknown 归 Cloud）
    static const char *textForCode(uint8_t code);
    static uint32_t colorForCondition(uint8_t conditionIdx);
    // 画当前状况的图标：有绑定走 IconPlayer（支持 NCI2 动画），失败回退程序位图
    void drawConditionIcon(MatrixCanvas &canvas, Glyph glyph, uint32_t nowMs) const;
    static void drawGlyph(MatrixCanvas &canvas, Glyph glyph, int x, int y);

    // 多屏文字
    uint8_t buildPages(TextPage *pages) const; // 返回页数 0..2
    // 一页的像素宽度（含温度页的 °C 后缀）
    static int pageWidth(const MatrixCanvas &canvas, const TextPage &page);
    // dy 为纵向偏移（滑动切换用）：负值向上滑出，正值从下方滑入；越界行由 pixel() 自然裁掉
    static void drawTextPage(MatrixCanvas &canvas, const TextPage &page, int dy = 0);
};

#endif
