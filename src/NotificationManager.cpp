#include "NotificationManager.h"

#include <ArduinoJson.h>

namespace
{
uint32_t parseHexColor(const String &value, bool &ok)
{
    ok = false;
    String s = value;
    s.trim();
    if (s.startsWith("#"))
        s.remove(0, 1);
    if (s.length() != 6)
        return 0;

    uint32_t color = 0;
    for (uint8_t i = 0; i < 6; ++i)
    {
        char c = s[i];
        uint8_t v;
        if (c >= '0' && c <= '9')
            v = c - '0';
        else if (c >= 'a' && c <= 'f')
            v = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F')
            v = c - 'A' + 10;
        else
            return 0;
        color = (color << 4) | v;
    }
    ok = true;
    return color;
}

uint32_t readColor(JsonVariant value, uint32_t fallback, bool &ok)
{
    ok = true;
    if (value.isNull())
        return fallback;
    if (value.is<const char *>())
    {
        uint32_t color = parseHexColor(value.as<String>(), ok);
        return ok ? color : fallback;
    }
    if (value.is<JsonArray>())
    {
        JsonArray a = value.as<JsonArray>();
        if (a.size() < 3)
        {
            ok = false;
            return fallback;
        }
        return ((uint32_t)a[0].as<uint8_t>() << 16) | ((uint32_t)a[1].as<uint8_t>() << 8) | a[2].as<uint8_t>();
    }
    if (value.is<unsigned long>() || value.is<int>())
        return value.as<uint32_t>();
    ok = false;
    return fallback;
}

void appendJsonEscaped(String &out, const String &value)
{
    for (size_t i = 0; i < value.length(); ++i)
    {
        char c = value[i];
        if (c == '"' || c == '\\')
        {
            out += '\\';
            out += c;
        }
        else if (c == '\n')
        {
            out += "\\n";
        }
        else if (c == '\r')
        {
            out += "\\r";
        }
        else
        {
            out += c;
        }
    }
}
}

NotificationManager_ &NotificationManager_::getInstance()
{
    static NotificationManager_ instance;
    return instance;
}

NotificationManager_ &NotificationManager = NotificationManager.getInstance();

void NotificationManager_::activate_(const Entry &e, uint32_t nowMs)
{
    current_ = e;
    startedAtMs_ = nowMs;
    active_ = true;
    scroller_.begin(current_.text, current_.color, nowMs);
}

bool NotificationManager_::enqueue_(const Entry &e, bool front)
{
    if (queuedCount_ >= MAX_QUEUED)
        return false;
    if (front && queuedCount_ > 0)
        memmove(&queue_[1], &queue_[0], queuedCount_ * sizeof(Entry));
    queue_[front ? 0 : queuedCount_] = e;
    ++queuedCount_;
    return true;
}

void NotificationManager_::popNext_(uint32_t nowMs)
{
    while (queuedCount_ > 0)
    {
        Entry next = queue_[0];
        memmove(&queue_[0], &queue_[1], (queuedCount_ - 1) * sizeof(Entry));
        --queuedCount_;
        // 排队太久过期了：丢弃，继续看下一个
        if (next.ttlMs > 0 && nowMs - next.queuedAtMs > next.ttlMs)
            continue;
        activate_(next, nowMs);
        return;
    }
    active_ = false;
}

uint8_t NotificationManager_::clearQueue(const String &name)
{
    uint8_t removed = 0;
    for (uint8_t i = 0; i < queuedCount_;)
    {
        if (name.length() == 0 || queue_[i].name == name)
        {
            memmove(&queue_[i], &queue_[i + 1], (queuedCount_ - i - 1) * sizeof(Entry));
            --queuedCount_;
            ++removed;
        }
        else
        {
            ++i;
        }
    }
    return removed;
}

void NotificationManager_::dismiss()
{
    if (active_)
        popNext_(millis());
}

bool NotificationManager_::notify(const String &json, String &error)
{
    StaticJsonDocument<768> doc;
    DeserializationError parseError = deserializeJson(doc, json);
    if (parseError || !doc.is<JsonObject>())
    {
        error = "invalid JSON";
        return false;
    }

    if (!doc.containsKey("text") || !doc["text"].is<const char *>())
    {
        error = "text required";
        return false;
    }

    Entry e;
    e.text = doc["text"].as<String>();
    if (e.text.length() == 0 || e.text.length() > 160)
    {
        error = "text length must be 1..160";
        return false;
    }

    e.durationMs = doc["durationMs"] | 5000;
    if (e.durationMs != 0 && e.durationMs < 500)
    {
        error = "durationMs must be 0 or >= 500";
        return false;
    }
    if (e.durationMs > 600000)
    {
        error = "durationMs must be <= 600000";
        return false;
    }

    bool colorOk = true;
    JsonVariant colorValue = doc.containsKey("textColor") ? doc["textColor"] : doc["color"];
    e.color = readColor(colorValue, 0xFFFFFF, colorOk);
    if (!colorOk)
    {
        error = "invalid textColor";
        return false;
    }

    // priority："high" / "normal"（也兼容 bool 写法 interrupt:true）
    const char *priority = doc["priority"] | "normal";
    if (doc["interrupt"].is<bool>())
        e.highPriority = doc["interrupt"].as<bool>();
    else if (strcmp(priority, "high") == 0)
        e.highPriority = true;
    else if (strcmp(priority, "normal") != 0)
    {
        error = "priority must be \"high\" or \"normal\"";
        return false;
    }

    e.ttlMs = doc["ttlMs"] | 0;
    if (e.ttlMs != 0 && e.ttlMs < 1000)
    {
        error = "ttlMs must be 0 or >= 1000";
        return false;
    }

    e.name = doc["name"] | "";
    e.hold = doc["hold"] | false;

    const uint32_t now = millis();
    e.queuedAtMs = now;

    // name 非空 → 去重更新：active 同名直接原位替换重启；队列同名原位更新
    if (e.name.length())
    {
        if (active_ && current_.name == e.name)
        {
            activate_(e, now);
            return true;
        }
        for (uint8_t i = 0; i < queuedCount_; ++i)
        {
            if (queue_[i].name == e.name)
            {
                queue_[i] = e; // 原位更新，保持排队位置
                return true;
            }
        }
    }

    // 没有在播 → 直接上屏
    if (!active_)
    {
        activate_(e, now);
        return true;
    }

    // 高优先级打断非 hold 的当前通知：当前退回队首续播，新通知立即上屏。
    // 需要两个槽位（退位 + 可能入队），先确认队列放得下
    if (e.highPriority && !current_.hold)
    {
        current_.queuedAtMs = now; // 退位后 ttl 从这时起算（如果有）
        if (!enqueue_(current_, true))
        {
            error = "queueFull";
            return false;
        }
        activate_(e, now);
        return true;
    }

    // 其余情况入队：高优先级（当前是 hold）插队首，普通排尾
    if (!enqueue_(e, e.highPriority))
    {
        error = "queueFull";
        return false;
    }
    return true;
}

bool NotificationManager_::render(MatrixCanvas &canvas, uint32_t nowMs)
{
    if (!active_)
        return false;

    const bool expired = (!current_.hold && current_.durationMs > 0 &&
                          nowMs - startedAtMs_ >= current_.durationMs) ||
                         (!current_.hold && current_.durationMs == 0 &&
                          scroller_.finished(canvas, nowMs));
    if (expired)
    {
        popNext_(nowMs);
        if (!active_)
            return false;
    }

    scroller_.render(canvas, nowMs, 1);
    return true;
}

String NotificationManager_::getJson() const
{
    String json;
    json.reserve(768);
    json = "{\"active\":";
    json += active_ ? "true" : "false";
    if (active_)
    {
        json += ",\"name\":\"";
        appendJsonEscaped(json, current_.name);
        json += "\",\"text\":\"";
        appendJsonEscaped(json, current_.text);
        json += "\",\"durationMs\":";
        json += current_.durationMs;
        json += ",\"hold\":";
        json += current_.hold ? "true" : "false";
        json += ",\"priority\":\"";
        json += current_.highPriority ? "high" : "normal";
        json += "\"";
    }
    json += ",\"queuedCount\":";
    json += queuedCount_;
    json += ",\"queue\":[";
    const uint32_t now = millis();
    for (uint8_t i = 0; i < queuedCount_; ++i)
    {
        if (i)
            json += ',';
        const Entry &e = queue_[i];
        json += "{\"name\":\"";
        appendJsonEscaped(json, e.name);
        json += "\",\"text\":\"";
        appendJsonEscaped(json, e.text);
        json += "\",\"durationMs\":";
        json += e.durationMs;
        json += ",\"hold\":";
        json += e.hold ? "true" : "false";
        json += ",\"priority\":\"";
        json += e.highPriority ? "high" : "normal";
        json += "\",\"ttlMs\":";
        json += e.ttlMs;
        json += ",\"ageMs\":";
        json += (now - e.queuedAtMs);
        json += '}';
    }
    json += "]}";
    return json;
}
