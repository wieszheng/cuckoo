#include "AppHost.h"

#include "render/TransitionComposer.h"

#include <cstring>

namespace
{
// 中间帧缓冲按最大显示屏预留；实际尺寸/布局在运行时跟随主画布 configure()
constexpr uint8_t MAX_W = 32;
constexpr uint8_t MAX_H = 8;
constexpr uint16_t MAX_LEDS = MAX_W * MAX_H;

CRGB outgoingLeds[MAX_LEDS];
CRGB incomingLeds[MAX_LEDS];

MatrixCanvas outgoingCanvas(outgoingLeds, MAX_W, MAX_H, MatrixCanvas::Layout::Progressive8x8TilesHorizontal);
MatrixCanvas incomingCanvas(incomingLeds, MAX_W, MAX_H, MatrixCanvas::Layout::Progressive8x8TilesHorizontal);

// 图标名可能未绑定：统一输出 null，前端好判断"回落到出厂默认"
void appendStringOrNull(String &json, const String *value)
{
    if (!value || value->length() == 0)
    {
        json += "null";
        return;
    }
    json += '"';
    json += *value;
    json += '"';
}

void appendStringOrNull(String &json, const char *value)
{
    if (!value || !*value)
    {
        json += "null";
        return;
    }
    json += '"';
    json += value;
    json += '"';
}

// 逗号分隔名单的正向迭代器：跳过空段、去两端空白
class CsvIter
{
public:
    explicit CsvIter(const String &csv) : csv_(csv) {}

    bool next(String &out)
    {
        while (pos_ <= static_cast<int>(csv_.length()))
        {
            int comma = csv_.indexOf(',', pos_);
            if (comma < 0)
                comma = csv_.length();
            String item = csv_.substring(pos_, comma);
            pos_ = comma + 1;
            item.trim();
            if (item.length())
            {
                out = item;
                return true;
            }
        }
        return false;
    }

private:
    const String &csv_;
    int pos_ = 0;
};
}

void AppHost::add(IApp *app)
{
    if (!app || count_ >= MAX_APPS)
        return;
    slots_[count_].app = app;
    slots_[count_].enabled = true;
    ++count_;
}

void AppHost::begin(uint32_t nowMs)
{
    lastSwitchMs_ = nowMs;
    if (count_ && slots_[current_].app)
        slots_[current_].app->onEnter(nowMs);
}

void AppHost::tick(uint32_t nowMs)
{
    // 所有启用的应用每帧都跑 tick：后台应用（闹钟等）靠它工作，不只在渲染时
    for (uint8_t i = 0; i < count_; ++i)
        if (slots_[i].enabled && slots_[i].app)
            slots_[i].app->tick(nowMs);

    if (enabledCount() <= 1)
        return;
    // 模态页面（计时器）接管屏幕时暂停自动轮换；应用 tick 在上面已经照常跑过
    if (rotationSuspended_)
        return;
    // 当前槽位的时长覆盖优先，未覆盖用全局；为 0 表示不自动轮换
    const uint32_t durationMs = slots_[current_].durationMs ? slots_[current_].durationMs : appDurationMs_;
    if (durationMs == 0)
        return;
    // 过渡期间不叠加下一次自动轮换，避免快照/目标互相覆盖
    if (inTransition(nowMs))
        return;
    // 当前 app 要求钉住页面（计时器倒计时中等）：跳过自动轮换。
    // 不重置 lastSwitchMs_——解除钉住后按原节奏到点即切，不白等一轮
    if (slots_[current_].app && slots_[current_].app->wantsFocus())
        return;
    if (nowMs - lastSwitchMs_ >= durationMs)
        next(nowMs);
}

void AppHost::render(MatrixCanvas &canvas, uint32_t nowMs)
{
    if (count_ == 0 || !slots_[current_].app)
    {
        canvas.clear();
        return;
    }

    prepareCanvases(canvas.width(), canvas.height(), canvas.layout());

    if (!inTransition(nowMs))
    {
        slots_[current_].app->render(canvas);
        return;
    }

    slots_[current_].app->render(incomingCanvas);

    const float p = static_cast<float>(nowMs - transitionStartMs_) /
                    static_cast<float>(transitionDurationMs_);
    const int8_t dir = reverseDirection_ ? static_cast<int8_t>(-direction_) : direction_;
    transition::compose(canvas, outgoingCanvas, incomingCanvas, effect_, p, dir);
}

void AppHost::next(uint32_t nowMs)
{
    if (count_ < 2)
        return;
    const uint8_t target = nextEnabled(current_, 1);
    if (target != current_)
        beginTransition(target, 1, nowMs);
}

void AppHost::previous(uint32_t nowMs)
{
    if (count_ < 2)
        return;
    const uint8_t target = nextEnabled(current_, -1);
    if (target != current_)
        beginTransition(target, -1, nowMs);
}

bool AppHost::switchTo(const String &name, bool fast, uint32_t nowMs)
{
    for (uint8_t i = 0; i < count_; ++i)
    {
        if (slots_[i].app && name.equalsIgnoreCase(slots_[i].app->name()))
        {
            // 开关决定"是否在轮换 / 能否被选中"：禁用的应用不能切过去
            if (!slots_[i].enabled)
                return false;
            if (i != current_)
                beginTransition(i, i > current_ ? 1 : -1, nowMs, fast);
            lastSwitchMs_ = nowMs;
            return true;
        }
    }
    return false;
}

IApp *AppHost::find(const String &name)
{
    for (uint8_t i = 0; i < count_; ++i)
    {
        if (slots_[i].app && name.equalsIgnoreCase(slots_[i].app->name()))
            return slots_[i].app;
    }
    return nullptr;
}

IApp *AppHost::at(uint8_t index) const
{
    return index < count_ ? slots_[index].app : nullptr;
}

const char *AppHost::currentName() const
{
    return count_ && slots_[current_].app ? slots_[current_].app->name() : "";
}

IApp *AppHost::currentApp() const
{
    return count_ ? slots_[current_].app : nullptr;
}

uint8_t AppHost::currentIndex() const
{
    return current_;
}

uint8_t AppHost::count() const
{
    return count_;
}

uint8_t AppHost::enabledCount() const
{
    uint8_t n = 0;
    for (uint8_t i = 0; i < count_; ++i)
        if (slots_[i].enabled && slots_[i].app)
            ++n;
    return n;
}

bool AppHost::isEnabled(const String &name) const
{
    for (uint8_t i = 0; i < count_; ++i)
        if (slots_[i].app && name.equalsIgnoreCase(slots_[i].app->name()))
            return slots_[i].enabled;
    return false;
}

bool AppHost::setEnabled(const String &name, bool enabled, uint32_t nowMs)
{
    for (uint8_t i = 0; i < count_; ++i)
    {
        if (!slots_[i].app || !name.equalsIgnoreCase(slots_[i].app->name()))
            continue;

        if (slots_[i].enabled == enabled)
            return true;
        // 保底：屏幕必须始终有一个可显示的应用
        if (!enabled && enabledCount() <= 1)
            return false;

        slots_[i].enabled = enabled;

        // 禁掉的正是当前正在显示的：立即切到下一个启用的
        if (!enabled && current_ == i)
        {
            const uint8_t target = nextEnabled(current_, 1);
            if (target != current_)
                beginTransition(target, 1, nowMs);
        }
        return true;
    }
    return false;
}

bool AppHost::applyOrderCsv(const String &csv, String &error)
{
    Slot reordered[MAX_APPS];
    bool used[MAX_APPS] = {false};
    uint8_t n = 0;

    CsvIter iter(csv);
    String name;
    while (iter.next(name))
    {
        bool matched = false;
        for (uint8_t i = 0; i < count_; ++i)
        {
            if (!used[i] && slots_[i].app && name.equalsIgnoreCase(slots_[i].app->name()))
            {
                reordered[n++] = slots_[i];
                used[i] = true;
                matched = true;
                break;
            }
        }
        if (!matched)
        {
            error = "unknown app in order: " + name;
            return false;
        }
    }

    if (n == 0)
    {
        error = "order must name at least one app";
        return false;
    }

    // 未提及的应用按原顺序追加在末尾（部分排序）
    for (uint8_t i = 0; i < count_; ++i)
        if (!used[i])
            reordered[n++] = slots_[i];

    // 槽位数组要整体换序，先记住当前应用指针，重排后找回它的新下标
    IApp *current = slots_[current_].app;
    memcpy(slots_, reordered, sizeof(Slot) * n);
    for (uint8_t i = 0; i < count_; ++i)
    {
        if (slots_[i].app == current)
        {
            current_ = i;
            break;
        }
    }

    // 排序后旧的"上一个应用"下标已经不可信，直接结束进行中的过渡
    previous_ = current_;
    transitionStartMs_ = 0;
    return true;
}

bool AppHost::applyDisabledCsv(const String &csv, bool strict, String *error)
{
    // 全量语义：先全部启用，再把名单里的禁掉
    for (uint8_t i = 0; i < count_; ++i)
        slots_[i].enabled = true;

    CsvIter iter(csv);
    String name;
    while (iter.next(name))
    {
        bool matched = false;
        for (uint8_t i = 0; i < count_; ++i)
        {
            if (slots_[i].app && name.equalsIgnoreCase(slots_[i].app->name()))
            {
                slots_[i].enabled = false;
                matched = true;
                break;
            }
        }
        if (!matched && strict)
        {
            if (error)
                *error = "unknown app in disabled: " + name;
            // 回滚到全启用，API 语义上"要么全成要么不动"
            for (uint8_t i = 0; i < count_; ++i)
                slots_[i].enabled = true;
            return false;
        }
    }

    // 保底：名单把应用全禁了的时候，强行留第一个可用
    if (enabledCount() == 0)
    {
        for (uint8_t i = 0; i < count_; ++i)
        {
            if (slots_[i].app)
            {
                slots_[i].enabled = true;
                break;
            }
        }
        if (strict)
        {
            if (error)
                *error = "cannot disable all apps";
            return false;
        }
    }

    // 当前应用被禁了：切到下一个启用的
    if (count_ && !slots_[current_].enabled)
    {
        const uint8_t target = nextEnabled(current_, 1);
        if (target != current_)
            beginTransition(target, 1, millis());
    }
    return true;
}

String AppHost::orderCsv() const
{
    String csv;
    for (uint8_t i = 0; i < count_; ++i)
    {
        if (i)
            csv += ',';
        csv += slots_[i].app ? slots_[i].app->name() : "";
    }
    return csv;
}

String AppHost::disabledCsv() const
{
    String csv;
    bool first = true;
    for (uint8_t i = 0; i < count_; ++i)
    {
        if (slots_[i].enabled || !slots_[i].app)
            continue;
        if (!first)
            csv += ',';
        first = false;
        csv += slots_[i].app->name();
    }
    return csv;
}

void AppHost::setAppDuration(uint32_t durationMs)
{
    appDurationMs_ = durationMs;
}

bool AppHost::setSlotDuration(const String &name, uint32_t durationMs)
{
    for (uint8_t i = 0; i < count_; ++i)
    {
        if (slots_[i].app && name.equalsIgnoreCase(slots_[i].app->name()))
        {
            slots_[i].durationMs = durationMs;
            return true;
        }
    }
    return false;
}

uint32_t AppHost::slotDuration(const String &name) const
{
    for (uint8_t i = 0; i < count_; ++i)
        if (slots_[i].app && name.equalsIgnoreCase(slots_[i].app->name()))
            return slots_[i].durationMs;
    return 0;
}

void AppHost::broadcastGlobalTextColor(uint32_t rgb)
{
    for (uint8_t i = 0; i < count_; ++i)
        if (slots_[i].app)
            slots_[i].app->onGlobalTextColor(rgb);
}

uint32_t AppHost::appDuration() const
{
    return appDurationMs_;
}

void AppHost::setTransition(uint8_t effect, uint16_t durationMs)
{
    transitionId_ = effect < kTransitionIdCount ? effect : static_cast<uint8_t>(Transition::Slide);
    transitionDurationMs_ = durationMs;
    // 关闭过渡时立即让它生效，不用等当前这段跑完
    if (transitionId_ == kTransitionIdNone || transitionDurationMs_ == 0)
        transitionStartMs_ = 0;
}

uint8_t AppHost::transitionId() const
{
    return transitionId_;
}

Transition AppHost::transition() const
{
    return static_cast<Transition>(transitionId_);
}

uint16_t AppHost::transitionDuration() const
{
    return transitionDurationMs_;
}

const char *AppHost::transitionName() const
{
    return transitionNameOf(transitionId_);
}

void AppHost::setReverseDirection(bool reverse)
{
    reverseDirection_ = reverse;
}

bool AppHost::reverseDirection() const
{
    return reverseDirection_;
}

bool AppHost::dispatchButton(ButtonEvent event, uint32_t nowMs)
{
    if (count_ == 0 || !slots_[current_].app || !slots_[current_].enabled)
        return false;
    return slots_[current_].app->onButton(event, nowMs);
}

String AppHost::appsJson() const
{
    String json;
    json.reserve(448);
    json += "{\"current\":\"";
    json += currentName();
    json += "\",\"currentIndex\":";
    json += current_;
    json += ",\"durationMs\":";
    json += appDurationMs_;
    json += ",\"transition\":\"";
    json += transitionName();
    json += "\",\"transitionDirection\":\"";
    json += reverseDirection_ ? "reverse" : "normal";
    json += "\",\"transitionDurationMs\":";
    json += transitionDurationMs_;
    json += ",\"enabledCount\":";
    json += enabledCount();
    // 每个 app 带图标信息：icon 是用户绑定（null=未绑定），defaultIcon 是出厂默认
    json += ",\"apps\":[";
    for (uint8_t i = 0; i < count_; ++i)
    {
        if (i)
            json += ',';
        json += "{\"name\":\"";
        json += slots_[i].app ? slots_[i].app->name() : "";
        json += "\",\"enabled\":";
        json += slots_[i].enabled ? "true" : "false";
        // 单 app 显示时长覆盖：null = 继承全局 durationMs
        json += ",\"durationMs\":";
        if (slots_[i].durationMs)
            json += slots_[i].durationMs;
        else
            json += "null";
        json += ",\"icon\":";
        appendStringOrNull(json, slots_[i].app ? &slots_[i].app->iconName() : nullptr);
        json += ",\"defaultIcon\":";
        appendStringOrNull(json, slots_[i].app ? slots_[i].app->defaultIconName() : nullptr);
        json += "}";
    }
    json += "]}";
    return json;
}

bool AppHost::inTransition(uint32_t nowMs) const
{
    return transitionStartMs_ != 0 && effect_ != Transition::None &&
           transitionDurationMs_ > 0 && (nowMs - transitionStartMs_) < transitionDurationMs_ &&
           slots_[previous_].app && slots_[current_].app;
}

uint8_t AppHost::nextEnabled(uint8_t from, int8_t dir) const
{
    if (count_ == 0)
        return from;
    for (uint8_t step = 1; step <= count_; ++step)
    {
        const int raw = static_cast<int>(from) + static_cast<int>(dir) * step;
        const int idx = ((raw % static_cast<int>(count_)) + static_cast<int>(count_)) % static_cast<int>(count_);
        if (slots_[idx].enabled && slots_[idx].app)
            return static_cast<uint8_t>(idx);
    }
    return from;
}

void AppHost::prepareCanvases(uint8_t width, uint8_t height, MatrixCanvas::Layout layout)
{
    if (canvasWidth_ == width && canvasHeight_ == height && canvasLayout_ == layout)
        return;
    canvasWidth_ = width;
    canvasHeight_ = height;
    canvasLayout_ = layout;
    outgoingCanvas.configure(width, height, layout);
    incomingCanvas.configure(width, height, layout);
}

void AppHost::beginTransition(uint8_t nextIndex, int8_t direction, uint32_t nowMs, bool fast)
{
    if (count_ < 2 || nextIndex >= count_ || !slots_[nextIndex].app || nextIndex == current_)
        return;
    // 目标槽位被禁时不应发生（调用方已过滤），双保险
    if (!slots_[nextIndex].enabled)
        return;

    const bool chained = inTransition(nowMs);

    const uint8_t outgoing = current_;

    // 生命周期：先退后进，顺序对观察者可见（如退出时 flush NVS）
    if (slots_[outgoing].app)
        slots_[outgoing].app->onExit(nowMs);

    previous_ = outgoing;
    current_ = nextIndex;
    direction_ = direction < 0 ? -1 : 1;
    lastSwitchMs_ = nowMs;

    if (slots_[current_].app)
        slots_[current_].app->onEnter(nowMs);

    const bool enabled = !fast && transitionId_ != kTransitionIdNone && transitionDurationMs_ > 0;
    effect_ = enabled ? resolveTransition(transitionId_, nowMs) : Transition::None;
    transitionStartMs_ = (enabled && effect_ != Transition::None) ? nowMs : 0;

    if (transitionStartMs_ == 0)
        return;

    prepareCanvases(canvasWidth_, canvasHeight_, canvasLayout_);
    captureOutgoingFrame(outgoing, chained);
}

void AppHost::captureOutgoingFrame(uint8_t outgoingIndex, bool reuseIncoming)
{
    // 连续切页（过渡没跑完又按下一次）：此刻屏幕上的画面正是上一段过渡的目标帧，
    // 直接拷过来比重新渲染一次便宜，也不会出现"回退到旧应用"的跳变。
    if (reuseIncoming)
    {
        outgoingCanvas.copyFrom(incomingCanvas);
        return;
    }

    if (!slots_[outgoingIndex].app)
        return;
    outgoingCanvas.clear();
    slots_[outgoingIndex].app->render(outgoingCanvas);
}
