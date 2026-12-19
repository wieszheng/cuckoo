#ifndef COUNTERAPP_H
#define COUNTERAPP_H

#include "apps/IApp.h"

// 计数器：左右键短按 ±1、长按 ±10（消费掉按键，不会误切走），
// 数值 0..9999，NVS 持久化（防抖 2s 写盘，离开前台时立即 flush）。
// 这个应用同时是 IApp 生命周期与按钮消费链的验证样本。
class CounterApp : public IApp
{
public:
    const char *name() const override;
    void render(MatrixCanvas &canvas) override;

    void onEnter(uint32_t nowMs) override;
    void onExit(uint32_t nowMs) override;
    void tick(uint32_t nowMs) override;
    bool onButton(ButtonEvent event, uint32_t nowMs) override;

    // 个性化设置（NVS namespace "counter"）：textColor，null = 出厂绿
    String settingsJson() const override;
    bool patchSettings(JsonObjectConst obj, String &error) override;

private:
    static constexpr uint32_t DEFAULT_TEXT_COLOR = 0x00FFAA;
    void loadColorsIfNeeded() const;
    bool saveColors();

    mutable bool colorsLoaded_ = false;
    mutable uint32_t textColor_ = DEFAULT_TEXT_COLOR;

    static constexpr int32_t MIN_VALUE = 0;
    static constexpr int32_t MAX_VALUE = 9999;
    static constexpr uint32_t SAVE_DEBOUNCE_MS = 2000;

    int32_t value_ = 0;
    bool loaded_ = false;
    bool dirty_ = false;
    uint32_t lastChangeMs_ = 0;

    void loadIfNeeded();
    void flushIfDirty(uint32_t nowMs, bool force);
};

#endif
