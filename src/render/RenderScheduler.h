#ifndef RENDER_SCHEDULER_H
#define RENDER_SCHEDULER_H

#include <Arduino.h>

#include <atomic>
#include <stdint.h>

// 画布与出帧链路的唯一所有者。同一时刻只能有一个执行流写 canvas /
// 调 presentFrame()。以前 boot 动画任务和阻塞托管任务各维护一套
// atomic running/exited，"start 到 stop 之间主线程不得绘制"只是注释约定，
// pump() 也只让位给托管任务、不认 boot。现在收口成显式状态机：
//   - startTask 用 CAS 抢占所有权，已有 owner 直接拒绝，杜绝并发写画布
//   - tick() / pump() 通过 mainLoopOwns() 统一让位
//   - 任务创建、运行循环、退出等待只有一份实现
// 帧内容差异（boot 画动画 vs 托管走完整 renderOnce）留在 DisplayManager.cpp，
// 调度器只负责"什么时候出一帧"和"谁有资格出帧"。
enum class RenderOwner : uint8_t
{
    MainLoop = 0,  // 默认：loop() 的 tick() / 阻塞路径的 pump() / OTA 进度直绘
    BootAnimation, // 开机动画任务（33ms/帧，固定亮度，循环动画→滚地址两阶段）
    BlockingRender // 阻塞窗口托管任务（25ms/帧，完整 renderOnce）
};

// 独立渲染任务每帧的帧源回调（参数是 millis()，避免每个调用点各自取时间）
using RenderFrameFn = void (*)(uint32_t nowMs);

// 任务退出等待上限：boot 与阻塞托管共用，防挂死
constexpr uint32_t RENDER_TASK_STOP_WAIT_MS = 500;

class RenderScheduler_
{
public:
    static RenderScheduler_ &getInstance();

    RenderOwner owner() const;
    // tick() / pump() 是否可以出帧（只有 MainLoop 持有所有权时允许）
    bool mainLoopOwns() const;
    // 当前是否有独立渲染任务在跑
    bool taskActive() const;

    // 抢占出帧权并起独立任务：周期内调 frameFn(now)。
    // 返回 false = 已有非 MainLoop owner，或任务创建失败（调用方自行兜底）。
    // 失败时所有权完整回滚为 MainLoop，pump() 自动恢复逐块插帧。
    bool startTask(RenderOwner who, const char *taskName,
                   uint16_t frameIntervalMs, RenderFrameFn frameFn);

    // 归还出帧权：置停止标志、等任务真正退出（最多 RENDER_TASK_STOP_WAIT_MS）。
    // who 与当前 owner 不符时直接返回 false，避免误停他人所有权。
    bool stopTask(RenderOwner who);

private:
    RenderScheduler_() = default;

    std::atomic<RenderOwner> owner_{RenderOwner::MainLoop};
};

extern RenderScheduler_ &RenderScheduler;

#endif
