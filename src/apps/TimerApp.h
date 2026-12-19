#ifndef TIMERAPP_H
#define TIMERAPP_H

#include "apps/IApp.h"

// 计时器（倒计时）：设值 → 倒计时 → 到时通知覆盖。
//
// 它不是轮换名单里的普通应用，而是长按 SELECT 进入的**模态页面**
// （DisplayManager 直接驱动渲染/按键/tick）：不参与轮播、排序、开关，
// 不出现在 GET /apps 里；颜色设置仍走 GET/PATCH /apps/Timer/settings。
//
// 三态与按键：
//   设值（Idle）   左右短按 ±1 分钟、长按 ±10 分钟（1..99），SELECT 短按启动，
//                  SELECT 长按退出页面回轮换
//   倒计时（Run）  SELECT 短按暂停/继续，SELECT 长按取消回设值；其余键吞掉
//   暂停（Pause）  同倒计时，画面整字闪烁提示
//   到时           tick 检测后发 hold 通知（常驻直到 SELECT 关闭），状态回 Idle
//
// 计时跑在 tick() 里，与页面是否打开无关：退出页面后到时通知照样弹。
// NVS namespace "timer"：上次设定的分钟数（启动时写入，重启沿用）。
class TimerApp : public IApp
{
public:
    const char *name() const override;
    void render(MatrixCanvas &canvas) override;

    // 倒计时中冒号呼吸 + 沙漏动画需要 40FPS；设值/暂停是静态或慢闪，10FPS 足够
    bool wantsFastRefresh(uint32_t nowMs) const override
    {
        (void)nowMs;
        return state_ == State::Run;
    }

    void tick(uint32_t nowMs) override;
    bool onButton(ButtonEvent event, uint32_t nowMs) override;

    // 是否处于设值态（模态页里 SELECT 长按的退出条件：空闲才退出，计时中先取消）
    bool isIdle() const { return state_ == State::Idle; }

    // 个性化设置（NVS namespace "timer"）：textColor，null = 出厂青
    String settingsJson() const override;
    bool patchSettings(JsonObjectConst obj, String &error) override;

private:
    enum class State : uint8_t
    {
        Idle, // 设值
        Run,  // 倒计时
        Pause // 暂停
    };

    static constexpr uint32_t DEFAULT_TEXT_COLOR = 0xFFFFFF; // 出厂白（老设备已存的旧色不受影响）
    static constexpr uint32_t SAND_COLOR = 0x00DFFF;         // 沙色（源动画的 0x06DF 转 RGB888）
    static constexpr uint32_t GLASS_COLOR = 0xFFFFFF;        // 沙漏外框（源动画的白色）
    static constexpr uint32_t FRAME_MS = 333;                // 沙漏动画帧间隔（源动画的 333ms）
    static constexpr uint8_t FRAME_COUNT = 8;                // 一个漏沙循环 8 帧
    static constexpr uint8_t MIN_MINUTES = 1;
    static constexpr uint8_t MAX_MINUTES = 99;

    State state_ = State::Idle;
    uint8_t setMinutes_ = 5;      // 设定的分钟数（持久化）
    uint32_t endMs_ = 0;          // Run：到点时刻
    uint32_t remainingMs_ = 0;    // Pause：剩余时长
    bool settingsLoaded_ = false; // setMinutes_ + textColor_ 是否已从 NVS 读出

    uint32_t textColor_ = DEFAULT_TEXT_COLOR;

    void loadIfNeeded();
    bool saveSetMinutes();
    bool saveColor();

    void start(uint32_t nowMs);
    void cancel();
    void fire(uint32_t nowMs); // 到时：发通知、回 Idle

    // colonLevel：冒号亮度 0..255（255 = 常亮）。倒计时中由 render 按
    // 剩余时长算呼吸相位传入；设值/暂停传 255 常亮
    void drawTime(MatrixCanvas &canvas, uint32_t totalSeconds, uint8_t colonLevel) const;
    // 左侧 8×8 沙漏（5px 宽居中）：8 帧漏沙动画，运行中按 333ms 循环播放；
    // 设值态定格满沙帧（frame 0），暂停时冻结在暂停那一刻的帧
    void drawHourglass(MatrixCanvas &canvas, uint8_t frame) const;

    uint8_t pauseFrame_ = 0; // 进入暂停时冻结的沙漏帧
};

#endif
