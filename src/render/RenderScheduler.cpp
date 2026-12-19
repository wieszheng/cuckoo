#include "RenderScheduler.h"

namespace
{

// 任务运行期参数。stopTask() 会等任务真正退出后才允许下一次 startTask()，
// 所以这些值在任务存活期间不会被并发改写，无需额外加锁。
RenderFrameFn s_frameFn = nullptr;
uint16_t s_frameIntervalMs = 25;
std::atomic<bool> s_running{false};
std::atomic<bool> s_exited{true};

// 唯一的渲染任务体：boot 动画 / 阻塞托管共用，只是帧源与周期不同。
void renderTaskEntry(void *)
{
    TickType_t lastWake = xTaskGetTickCount();
    while (s_running.load())
    {
        if (s_frameFn)
            s_frameFn(millis());
        vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(s_frameIntervalMs));
    }
    s_exited.store(true);
    vTaskDelete(nullptr);
}

} // namespace

RenderScheduler_ &RenderScheduler_::getInstance()
{
    static RenderScheduler_ instance;
    return instance;
}

RenderOwner RenderScheduler_::owner() const
{
    return owner_.load();
}

bool RenderScheduler_::mainLoopOwns() const
{
    return owner_.load() == RenderOwner::MainLoop;
}

bool RenderScheduler_::taskActive() const
{
    return s_running.load();
}

bool RenderScheduler_::startTask(RenderOwner who, const char *taskName,
                                 uint16_t frameIntervalMs, RenderFrameFn frameFn)
{
    // 上一次任务若还没确认退出，拒绝新任务：运行参数（帧源/周期/running）
    // 是共用的一份，不能和残余任务竞争。正常路径 stopTask 已等过退出。
    if (!s_exited.load())
        return false;

    // 显式抢占：已有非 MainLoop owner 时拒绝，杜绝两个任务并发写 canvas。
    // 这是重构前"靠注释约定 + setup 时序巧合"保证的隐性规则的强制化。
    RenderOwner expected = RenderOwner::MainLoop;
    if (!owner_.compare_exchange_strong(expected, who))
        return false;

    s_frameFn = frameFn;
    s_frameIntervalMs = frameIntervalMs;
    s_exited.store(false);
    s_running.store(true);
    if (xTaskCreatePinnedToCore(renderTaskEntry, taskName, 4096, nullptr, 2,
                                nullptr, 1) != pdPASS)
    {
        // 创建失败：完整回滚，所有权归还主循环，由调用方走 pump() 兜底
        s_running.store(false);
        s_exited.store(true);
        s_frameFn = nullptr;
        owner_.store(RenderOwner::MainLoop);
        return false;
    }
    return true;
}

bool RenderScheduler_::stopTask(RenderOwner who)
{
    // who 不符说明这个 owner 已不存在（或根本没抢到），不要动别人的所有权
    if (owner_.load() != who)
        return false;

    s_running.store(false);
    const uint32_t deadline = millis() + RENDER_TASK_STOP_WAIT_MS;
    while (!s_exited.load() && millis() < deadline)
        delay(1);
    const bool exited = s_exited.load();
    s_frameFn = nullptr;
    owner_.store(RenderOwner::MainLoop);
    return exited;
}

RenderScheduler_ &RenderScheduler = RenderScheduler_::getInstance();
