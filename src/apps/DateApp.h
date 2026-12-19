#ifndef DATEAPP_H
#define DATEAPP_H

#include "apps/IApp.h"

class DateApp : public IApp
{
public:
    enum class Format : uint8_t
    {
        MMDD = 0,
        DDMM = 1,
        YYMMDD = 2,
        MMDD_SLASH = 3
    };

    const char *name() const override;
    void render(MatrixCanvas &canvas) override;

    void setFormat(Format format);
    Format format() const;
    const char *formatName() const;
    static bool parseFormat(const String &name, Format &format);

    void setShowWeekday(bool show);
    bool showWeekday() const;

    // ---- 个性化设置（NVS namespace "dateapp"）----
    // 颜色为 null 表示清除覆盖、回到出厂色。星期指示条是四色模型：
    // 工作日 / 周末 各有"今天（active）/ 非今天（inactive）"两种。
    String settingsJson() const override;
    bool patchSettings(JsonObjectConst obj, String &error) override;

private:
    static constexpr const char *COLOR_NAMESPACE = "dateapp";
    static constexpr const char *KEY_TEXT_COLOR = "textCol";
    static constexpr const char *KEY_WD_ACT = "wdAct";
    static constexpr const char *KEY_WD_INACT = "wdInact";
    static constexpr const char *KEY_WD_END_ACT = "wdEndAct";
    static constexpr const char *KEY_WD_END_INACT = "wdEndInact";

    void renderWaiting(MatrixCanvas &canvas);
    void drawTwoDigits(MatrixCanvas &canvas, int value, int x, uint32_t color);
    String formatDate(const tm &timeInfo) const;
    const char *weekdayName(uint8_t wday) const;
    void loadColorsIfNeeded() const;
    bool saveColors();

    Format format_ = Format::MMDD;
    bool showWeekday_ = true;

    // 出厂色（与改动前完全一致，保证默认视觉不变）
    static constexpr uint32_t DEFAULT_TEXT_COLOR = 0x00AAFF;
    static constexpr uint32_t DEFAULT_WD_ACTIVE = 0xFFAA00;
    static constexpr uint32_t DEFAULT_WD_INACTIVE = 0x001525;

    mutable bool colorsLoaded_ = false;
    mutable uint32_t textColor_ = DEFAULT_TEXT_COLOR;
    mutable uint32_t weekdayActiveColor_ = DEFAULT_WD_ACTIVE;
    mutable uint32_t weekdayInactiveColor_ = DEFAULT_WD_INACTIVE;
    mutable uint32_t weekendActiveColor_ = DEFAULT_WD_ACTIVE;
    mutable uint32_t weekendInactiveColor_ = DEFAULT_WD_INACTIVE;
};

#endif
