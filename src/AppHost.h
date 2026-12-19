#ifndef APPHOST_H
#define APPHOST_H

#include <Arduino.h>
#include "apps/IApp.h"
#include "render/Transitions.h"

// 应用轮换 + 过渡合成 + 开关/排序管理。
//
// 与旧实现的差别：
//   1. 过渡效果不再写死 6 个，统一走 render/Transitions.h + TransitionComposer（22 个）
//   2. 切页时把旧画面快照一次，过渡期间只重绘"将要显示"的应用（渲染成本减半）
//   3. 过渡效果在起始时刻解析一次（Random 不会中途跳变），进度无状态，丢帧不累计误差
//   4. 槽位模型：每个槽位带 enabled 标志，轮换只走启用的应用；
//      order/disabled 两份名单持久化在 NVS（重复名与不存在的占位名会被拒绝）
class AppHost
{
public:
    void add(IApp *app);
    // 注册完成后调用一次：给初始应用补发 onEnter，并复位轮换计时
    void begin(uint32_t nowMs = millis());
    void tick(uint32_t nowMs);
    void render(MatrixCanvas &canvas, uint32_t nowMs = millis());

    void next(uint32_t nowMs = millis());
    void previous(uint32_t nowMs = millis());
    // fast = true 时不播过渡直接硬切
    bool switchTo(const String &name, bool fast = false, uint32_t nowMs = millis());

    // 按名字取 app（大小写不敏感，含被禁用的），用于运行时改单个 app 的属性（如图标绑定）
    IApp *find(const String &name);
    // 按下标取 app，越界返回 nullptr
    IApp *at(uint8_t index) const;

    const char *currentName() const;
    IApp *currentApp() const;
    uint8_t currentIndex() const;
    uint8_t count() const;
    uint8_t enabledCount() const;
    bool isEnabled(const String &name) const;

    // 开关：禁用当前正在显示的应用时自动切到下一个启用的；不允许禁用最后一个启用的
    bool setEnabled(const String &name, bool enabled, uint32_t nowMs = millis());
    // 排序：csv 里的名字必须全部命中现有应用，未提及的按原顺序追加在末尾
    bool applyOrderCsv(const String &csv, String &error);
    // 禁用名单（全量语义）：csv 里的禁用、其余全部启用。strict=true 时未知名报错（API 用），
    // strict=false 时静默跳过（NVS 加载用，应用可能已被移除）。保底至少留一个启用。
    bool applyDisabledCsv(const String &csv, bool strict, String *error = nullptr);
    String orderCsv() const;
    String disabledCsv() const;

    void setAppDuration(uint32_t durationMs);
    uint32_t appDuration() const;

    // 单个 app 的显示时长覆盖：ms=0 表示继承全局 appDurationMs。
    // 轮换计时用"当前槽位的覆盖 ?? 全局"。app 不存在返回 false。
    bool setSlotDuration(const String &name, uint32_t durationMs);
    // 0 = 未覆盖（继承全局）；app 不存在也返回 0
    uint32_t slotDuration(const String &name) const;

    // 全局文字颜色变化时广播给所有 app（含被禁用的：它们的设置界面也要显示正确值）
    void broadcastGlobalTextColor(uint32_t rgb);

    // 从此刻重新开始计时（改了当前 app 的时长后调用，避免已经"超时"而立刻被切走）
    void resetRotation(uint32_t nowMs = millis()) { lastSwitchMs_ = nowMs; }

    // effect 为 Transition 的 ID（0=random, 1..21=具体效果, 22=none）
    void setTransition(uint8_t effect, uint16_t durationMs);
    uint8_t transitionId() const;
    Transition transition() const;
    const char *transitionName() const;
    uint16_t transitionDuration() const;

    // 方向：normal 跟随切页方向，reverse 反转（只影响 8 个方向敏感效果）
    void setReverseDirection(bool reverse);
    bool reverseDirection() const;

    // 把按键事件交给当前应用；返回 true 表示已消费
    bool dispatchButton(ButtonEvent event, uint32_t nowMs);

    String appsJson() const;
    bool inTransition(uint32_t nowMs = millis()) const;

    // 暂停/恢复自动轮换（模态页面接管屏幕时用，如计时器页）。
    // 只挡自动轮换：应用 tick、手动切换、过渡动画照常
    void setRotationSuspended(bool suspended) { rotationSuspended_ = suspended; }

private:
    static constexpr uint8_t MAX_APPS = 8;

    struct Slot
    {
        IApp *app = nullptr;
        bool enabled = true;
        uint32_t durationMs = 0; // 0 = 继承全局 appDurationMs_
    };

    Slot slots_[MAX_APPS];
    uint8_t count_ = 0;
    uint8_t current_ = 0;
    uint8_t previous_ = 0;

    int8_t direction_ = 1;
    bool reverseDirection_ = false;

    uint8_t transitionId_ = static_cast<uint8_t>(Transition::Slide);
    Transition effect_ = Transition::Slide;
    uint16_t transitionDurationMs_ = 450;
    uint32_t transitionStartMs_ = 0;

    uint32_t appDurationMs_ = 7000;
    uint32_t lastSwitchMs_ = 0;
    bool rotationSuspended_ = false; // 模态页面（计时器）接管时暂停自动轮换

    // 中间帧画布的尺寸/布局跟随主画布，避免两次映射不一致
    uint8_t canvasWidth_ = 32;
    uint8_t canvasHeight_ = 8;
    MatrixCanvas::Layout canvasLayout_ = MatrixCanvas::Layout::Progressive8x8TilesHorizontal;

    // 从 from 起沿 dir 找下一个启用的槽位；找不到（全禁）返回 from
    uint8_t nextEnabled(uint8_t from, int8_t dir) const;
    void beginTransition(uint8_t nextIndex, int8_t direction, uint32_t nowMs, bool fast = false);
    void prepareCanvases(uint8_t width, uint8_t height, MatrixCanvas::Layout layout);
    void captureOutgoingFrame(uint8_t outgoingIndex, bool reuseIncoming);
};

#endif
