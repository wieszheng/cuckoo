#ifndef TIMEAPP_H
#define TIMEAPP_H

#include "apps/IApp.h"

class TimeApp : public IApp
{
public:
    enum class Format : uint8_t
    {
        HHMM = 0,
        HHMMSS = 1,
        HMM = 2,
        H12MMA = 3,
        H12MMSSA = 4
    };

    const char *name() const override;
    void render(MatrixCanvas &canvas) override;

    // 呼吸冒号需要 40FPS 才平滑（10FPS 下 2s 余弦会有可见台阶）；
    // 只有带冒号且不带秒的格式才呼吸，其余格式保持 10FPS 省电
    bool wantsFastRefresh(uint32_t nowMs) const override
    {
        (void)nowMs;
        return format_ == Format::HHMM || format_ == Format::HMM || format_ == Format::H12MMA;
    }

    // ---- 个性化设置（NVS namespace "timeapp"）----
    // textColor：null = 继承全局 DisplaySettings.textColor
    void onGlobalTextColor(uint32_t rgb) override { globalTextColor_ = rgb; }
    String settingsJson() const override;
    bool patchSettings(JsonObjectConst obj, String &error) override;

    void setFormat(Format format);
    Format format() const;
    const char *formatName() const;
    static bool parseFormat(const String &name, Format &format);

    // 实际生效的文字颜色（覆盖为空时回落全局）
    uint32_t textColor() const { return hasTextColor_ ? textColor_ : globalTextColor_; }

private:
    static constexpr const char *COLOR_NAMESPACE = "timeapp";
    static constexpr const char *KEY_TEXT_COLOR = "textCol";

    void renderWaiting(MatrixCanvas &canvas, const String &text, uint32_t color);
    String formatTime(const tm &timeInfo) const;
    void loadColorsIfNeeded() const;
    bool saveColors();

    Format format_ = Format::HHMM;

    mutable bool colorsLoaded_ = false;
    mutable bool hasTextColor_ = false;
    mutable uint32_t textColor_ = 0xFFFFFF;
    uint32_t globalTextColor_ = 0xFFFFFF;
};

#endif
