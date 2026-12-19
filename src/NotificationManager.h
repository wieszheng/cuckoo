#ifndef NOTIFICATIONMANAGER_H
#define NOTIFICATIONMANAGER_H

#include <Arduino.h>
#include "MatrixCanvas.h"
#include "render/TextScroller.h"

// 通知队列：1 条在播（active）+ 最多 6 条待播（FIFO）。
//
// 语义（与旧"单槽位立即替换"的差异）：
//   - 默认新通知**排队**，等当前播完（时长到 / 滚动完 / SELECT 关闭）自动接上
//   - priority:"high" 打断当前**非 hold** 通知（被打断的回队首，之后续播）；
//     当前是 hold 时高优先级排**队首**
//   - name 非空时去重：active 或队列里已有同名 → 原位更新（重启滚动），不新增
//     —— 定时推送"最新值"类消息不会越堆越多
//   - ttlMs：排队最长存活时间，过期丢弃（0 = 不过期；在播的 active 不受 ttl 影响）
//   - 队列满（6 条）再塞 → error = "queueFull"（HTTP 409）
class NotificationManager_
{
private:
    NotificationManager_() = default;

public:
    static NotificationManager_ &getInstance();

    bool notify(const String &json, String &error);
    void dismiss(); // 关当前 active，自动弹出下一条
    // 清队列；name 非空只删同名的。返回删除的条数
    uint8_t clearQueue(const String &name = "");
    bool isActive() const { return active_; }
    uint8_t queuedCount() const { return queuedCount_; }
    bool render(MatrixCanvas &canvas, uint32_t nowMs);
    String getJson() const;

private:
    struct Entry
    {
        String name;
        String text;
        uint32_t color = 0xFFFFFF;
        uint32_t durationMs = 5000;
        bool hold = false;
        bool highPriority = false;
        uint32_t ttlMs = 0;      // 0 = 不过期，从入队时刻算
        uint32_t queuedAtMs = 0;
    };
    static constexpr uint8_t MAX_QUEUED = 6;

    TextScroller scroller_;
    bool active_ = false;
    uint32_t startedAtMs_ = 0;
    Entry current_;
    Entry queue_[MAX_QUEUED];
    uint8_t queuedCount_ = 0;

    void activate_(const Entry &e, uint32_t nowMs);
    // 弹出队首变 active（顺手丢弃 ttl 过期项）；队空则 active_ = false
    void popNext_(uint32_t nowMs);
    bool enqueue_(const Entry &e, bool front);
};

extern NotificationManager_ &NotificationManager;

#endif
