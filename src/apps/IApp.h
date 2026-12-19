#ifndef IAPP_H
#define IAPP_H

#include <Arduino.h>
#include <ArduinoJson.h>
#include "MatrixCanvas.h"
#include "Input.h"

class IApp
{
public:
    virtual ~IApp() = default;
    virtual const char *name() const = 0;
    virtual void render(MatrixCanvas &canvas) = 0;

    // ---- 生命周期 ----
    // onEnter/onExit 只在前台切换时触发（过渡开始时刻）；chained 切换时两段都会触发。
    virtual void onEnter(uint32_t nowMs) { (void)nowMs; }
    virtual void onExit(uint32_t nowMs) { (void)nowMs; }
    // 每帧调用：所有启用的 app 都跑，不只前台 —— 后台 app（如闹钟）靠它工作。
    virtual void tick(uint32_t nowMs) { (void)nowMs; }

    // 是否需要临时高帧率（如正在做溶解动画）。返回 true 时 DisplayManager 用 40FPS 刷新，
    // 否则保持 10FPS 省电。默认 false，只有需要平滑短动画的 app 才覆盖。
    virtual bool wantsFastRefresh(uint32_t nowMs) const
    {
        (void)nowMs;
        return false;
    }

    // 是否要求钉住当前页面：返回 true 时自动轮换跳过本 app（计时器倒计时中等）。
    // 只挡自动轮换，不挡手动切换和 API 切页——app 若连手动切页都想挡，
    // 在 onButton 里把事件消费掉即可。默认 false。
    virtual bool wantsFocus() const { return false; }

    // ---- 输入 ----
    // 返回 true 表示事件已消费，不再走全局默认动作（切页/亮度/电源）。
    // 默认全部不消费，行为与旧版一致。
    virtual bool onButton(ButtonEvent event, uint32_t nowMs)
    {
        (void)event;
        (void)nowMs;
        return false;
    }

    // ---- 个性化设置（可选能力）----
    // 全局文字颜色（DisplaySettings.textColor）变化时由 DisplayManager 广播给所有 app。
    // app 自己的 textColor 未设置时应回落到这个颜色（per-app null = 用全局）。
    virtual void onGlobalTextColor(uint32_t rgb) { (void)rgb; }

    // 序列化当前设置（只含该 app 支持的键），供 GET /apps/{name}/settings。
    virtual String settingsJson() const { return String(F("{}")); }

    // 应用一组设置（PATCH 语义：obj 里出现的键才改）。键未知或值非法时返回 false
    // 并填 error（供 API 400 响应）；成功时 app 自己负责持久化（各自 NVS namespace）。
    virtual bool patchSettings(JsonObjectConst obj, String &error)
    {
        if (obj.size() == 0)
            return true;
        error = F("app has no settings");
        return false;
    }

    // ---- 图标（可选能力）----
    // iconName 返回"用户绑定"，空串表示未绑定（渲染时用 defaultIconName）。
    virtual const String &iconName() const
    {
        static const String empty;
        return empty;
    }
    virtual const char *defaultIconName() const { return nullptr; }
    virtual bool setIconName(const String &name)
    {
        (void)name;
        return false;
    }
};

#endif
