#include "icons/IconCache.h"

#include <LittleFS.h>

#include "icons/NciIcon.h"

IconCache_ &IconCache_::getInstance()
{
    static IconCache_ instance;
    return instance;
}

IconCache_ &IconCache = IconCache.getInstance();

IconCache_::Entry *IconCache_::find(const String &name)
{
    for (auto &e : entries_)
        if (e.name == name)
            return &e;
    return nullptr;
}

void IconCache_::evictLru()
{
    if (entries_.size() < kMaxEntries)
        return;
    size_t oldest = 0;
    uint32_t now = millis();
    for (size_t i = 1; i < entries_.size(); ++i)
        if (now - entries_[i].lastUseMs > now - entries_[oldest].lastUseMs)
            oldest = i;  // 无符号差值，回绕安全：最久未用的淘汰
    entries_.erase(entries_.begin() + oldest);
}

IconCache_::Entry *IconCache_::load(const String &name, const String &path, String *error)
{
    File file = LittleFS.open(path, "r");
    if (!file)
    {
        if (error)
            *error = "icon not found";
        return nullptr;
    }

    NciIcon::Header header;
    if (!NciIcon::readHeader(file, header, error))
        return nullptr;

    evictLru();
    entries_.emplace_back();
    Entry &e = entries_.back();
    e.name = name;
    if (!NciIcon::parseInfo(header, file.size(), e.info, error))
    {
        entries_.pop_back();
        return nullptr;
    }

    // VARTIME：延时表驻内存（封顶 120B），两条路径共用同一选帧语义
    if (e.info.vartime)
    {
        e.delays.resize(e.info.frameCount);
        if (!NciIcon::readDelays(file, e.info, e.delays.data(), error))
        {
            entries_.pop_back();
            return nullptr;
        }
    }

    const size_t pixelsPerFrame = static_cast<size_t>(e.info.width) * e.info.height;
    const size_t rawBytes = pixelsPerFrame * 2 * e.info.frameCount;

    if (rawBytes <= kMaxDecodedBytes)
    {
        // 预解码：像素段整段一次读入，RGB565→RGB888 只转这一次，随后关闭文件
        std::vector<uint8_t> raw(rawBytes);
        file.seek(e.info.pixelOffset);
        if (file.read(raw.data(), rawBytes) != rawBytes)
        {
            entries_.pop_back();
            if (error)
                *error = "could not read pixels";
            return nullptr;
        }
        file.close();
        e.frames.reserve(pixelsPerFrame * e.info.frameCount);
        for (size_t i = 0; i < pixelsPerFrame * e.info.frameCount; ++i)
        {
            const uint16_t v = static_cast<uint16_t>(raw[i * 2]) |
                               (static_cast<uint16_t>(raw[i * 2 + 1]) << 8);
            e.frames.push_back(NciIcon::rgb565ToRgb888(v));
        }
        e.streaming = false;
    }
    else
    {
        // 流式：常驻句柄 + 当前帧缓冲，换帧才读盘
        e.frameBuf.resize(pixelsPerFrame * 2);
        e.file = file;
        e.streaming = true;
    }
    return &e;
}

bool IconCache_::drawCached(Entry &e, MatrixCanvas &canvas, int x, int y, uint32_t nowMs, String *error)
{
    // VARTIME 与匀速共用 frameAt，和 PROGMEM 回退路径同一计时语义
    const uint16_t *delays = e.delays.empty() ? nullptr : e.delays.data();
    const uint8_t frame = NciIcon::frameAt(e.info, delays, nowMs);
    const uint8_t w = e.info.width, h = e.info.height;
    const size_t pixelsPerFrame = static_cast<size_t>(w) * h;

    if (!e.streaming)
    {
        const uint32_t *px = e.frames.data() + frame * pixelsPerFrame;
        for (uint8_t py = 0; py < h; ++py)
            for (uint8_t col = 0; col < w; ++col)
            {
                const uint32_t c = px[py * w + col];
                if (c != 0)
                    canvas.pixel(x + col, y + py, c);
            }
        return true;
    }

    // 流式：同帧零 I/O，换帧一次 bulk read
    if (frame != e.lastFrame)
    {
        const size_t frameBytes = pixelsPerFrame * 2;
        e.file.seek(e.info.pixelOffset + static_cast<size_t>(frame) * frameBytes);
        if (e.file.read(e.frameBuf.data(), frameBytes) != frameBytes)
        {
            if (error)
                *error = "could not read pixels";
            return false;
        }
        e.lastFrame = frame;
    }
    for (uint8_t py = 0; py < h; ++py)
        for (uint8_t col = 0; col < w; ++col)
        {
            const size_t i = (py * w + col) * 2;
            const uint16_t v = static_cast<uint16_t>(e.frameBuf[i]) |
                               (static_cast<uint16_t>(e.frameBuf[i + 1]) << 8);
            if (v != 0)
                canvas.pixel(x + col, y + py, NciIcon::rgb565ToRgb888(v));
        }
    return true;
}

bool IconCache_::draw(const String &name, const String &path, MatrixCanvas &canvas,
                      int x, int y, uint32_t nowMs, String *error)
{
    Entry *e = find(name);
    if (!e)
    {
        e = load(name, path, error);
        if (!e)
            return false;
    }
    e->lastUseMs = millis();
    return drawCached(*e, canvas, x, y, nowMs, error);
}

void IconCache_::invalidate(const String &name)
{
    for (size_t i = 0; i < entries_.size(); ++i)
        if (entries_[i].name == name)
        {
            entries_.erase(entries_.begin() + i);
            return;
        }
}

void IconCache_::clear()
{
    entries_.clear();
}
