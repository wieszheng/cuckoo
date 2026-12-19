#ifndef COUNTDOWNAPP_H
#define COUNTDOWNAPP_H

#include "apps/IApp.h"

// 倒计时（目标时刻）：天数 / 小时两种显示模式。
//
// 与 Timer（分钟级厨房计时器，模态页面）不同，本 app 是**普通轮换应用**，
// 面向"距 XX 还有几天"这类长周期场景：跨年倒计时、节假日、deadline。
//
// 配置走 GET/PATCH /apps/Countdown/settings（NVS namespace "countdown"）：
//   target    —— 目标时刻（本地时间，"YYYY-MM-DD" 或 "YYYY-MM-DDTHH:MM[:SS]"），null 清除
//   mode      —— "days" | "hours"
//   textColor —— 文字色，null 回落全局 DisplaySettings.textColor
// 图标绑定走通用通道（PUT /apps/Countdown/icon），无出厂默认图标，
// 未绑定时数字全宽居中显示。
//
// 显示：图标（若绑定）固定左侧 8px，数字 "12D"/"36H" 在剩余 24px 里居中；
// 没绑图标时数字按整屏 32px 居中。
// 到时后 "END" 1Hz 闪烁；未设目标显示 "SET"；NTP 未同步显示 "NTP"。
class CountdownApp : public IApp
{
public:
    enum class Mode : uint8_t
    {
        Days = 0,
        Hours = 1
    };

    const char *name() const override;
    void render(MatrixCanvas &canvas) override;

    // 图标绑定（可选）：NVS 持久化由通用 icon 路由 + restoreAppIcon 负责
    const String &iconName() const override { return icon_; }
    bool setIconName(const String &name) override;

    // 个性化设置（NVS namespace "countdown"）
    void onGlobalTextColor(uint32_t rgb) override { globalTextColor_ = rgb; }
    String settingsJson() const override;
    bool patchSettings(JsonObjectConst obj, String &error) override;

    // 目标时刻（epoch 秒，本地时区 mktime 解释；0 = 未设置）
    uint64_t targetEpoch() const { return targetEpoch_; }
    Mode mode() const { return mode_; }
    uint32_t textColor() const { return hasTextColor_ ? textColor_ : globalTextColor_; }

private:
    static constexpr const char *NVS_NAMESPACE = "countdown";
    static constexpr const char *KEY_TARGET = "target";
    static constexpr const char *KEY_MODE = "mode";
    static constexpr const char *KEY_TEXT_COLOR = "textCol"; // NVS 键最长 15 字符
    // time() 返回小于该值视为 NTP 未同步（2020-01-01 00:00:00 UTC）
    static constexpr int64_t NTP_VALID_EPOCH = 1577836800LL;
    static constexpr uint32_t DISPLAY_CAP = 999; // 数字最多 3 位

    uint64_t targetEpoch_ = 0;
    Mode mode_ = Mode::Days;
    String icon_; // 用户绑定图标名，空 = 未绑定

    bool settingsLoaded_ = false;
    bool hasTextColor_ = false;
    uint32_t textColor_ = 0xFFFFFF;
    uint32_t globalTextColor_ = 0xFFFFFF;

    void loadIfNeeded();
    bool save();
    // 解析 "YYYY-MM-DD[ T]HH:MM[:SS]"（本地时区）→ epoch；失败返回 false
    static bool parseTarget(const String &text, uint64_t &outEpoch);
};

#endif
