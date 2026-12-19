#include "icons/NciIcon.h"

#include <cstring>

namespace NciIcon
{
uint32_t rgb565ToRgb888(uint16_t value)
{
    uint8_t r = static_cast<uint8_t>(((value >> 11) & 0x1F) * 255 / 31);
    uint8_t g = static_cast<uint8_t>(((value >> 5) & 0x3F) * 255 / 63);
    uint8_t b = static_cast<uint8_t>((value & 0x1F) * 255 / 31);
    return (static_cast<uint32_t>(r) << 16) | (static_cast<uint32_t>(g) << 8) | b;
}

bool readHeader(File &file, Header &header, String *error)
{
    if (file.size() < sizeof(Header))
    {
        if (error)
            *error = "file too small";
        return false;
    }
    file.seek(0);
    if (file.read(reinterpret_cast<uint8_t *>(&header), sizeof(header)) != sizeof(header))
    {
        if (error)
            *error = "could not read header";
        return false;
    }
    return true;
}

bool parseInfo(const Header &header, size_t fileSize, Info &info, String *error)
{
    if (memcmp(header.magic, "NCI2", 4) != 0)
    {
        if (error)
            *error = "bad NCI magic (NCI2 required)";
        return false;
    }
    if (header.width == 0 || header.width > 32 || header.height == 0 || header.height > 8)
    {
        if (error)
            *error = "invalid icon size";
        return false;
    }
    if (header.frameCount == 0 || header.frameCount > 60)
    {
        if (error)
            *error = "invalid frame count";
        return false;
    }
    if ((header.flags & FLAG_RGB565) == 0)
    {
        if (error)
            *error = "only RGB565 NCI is supported";
        return false;
    }

    const bool vartime = (header.flags & FLAG_VARTIME) != 0;
    if (!vartime && header.frameMs != 0 && header.frameMs < MIN_FRAME_MS)
    {
        if (error)
            *error = "frameMs must be 0 or >= 30";
        return false;
    }

    const size_t delaysBytes = vartime ? static_cast<size_t>(header.frameCount) * 2 : 0;
    const size_t pixelBytes = static_cast<size_t>(header.width) * header.height * header.frameCount * 2;
    const size_t expected = sizeof(Header) + delaysBytes + pixelBytes;
    if (fileSize != expected)
    {
        if (error)
            *error = "NCI file size mismatch";
        return false;
    }

    info.width = header.width;
    info.height = header.height;
    info.frameCount = header.frameCount;
    info.frameMs = header.frameMs < MIN_FRAME_MS ? 200 : header.frameMs;
    info.vartime = vartime;
    info.delaysOffset = sizeof(Header);
    info.pixelOffset = sizeof(Header) + delaysBytes;
    return true;
}

bool validateBytes(const uint8_t *data, size_t length, String *error)
{
    if (!data || length < sizeof(Header) || length > MAX_BYTES)
    {
        if (error)
            *error = "invalid NCI size";
        return false;
    }

    Header header;
    memcpy(&header, data, sizeof(header));
    Info info;
    if (!parseInfo(header, length, info, error))
        return false;

    // VARTIME：校验每帧延时下限，避免运行时逐帧 clamp 的开销
    if (info.vartime)
    {
        for (uint8_t i = 0; i < info.frameCount; ++i)
        {
            const uint16_t d = static_cast<uint16_t>(data[info.delaysOffset + i * 2]) |
                               (static_cast<uint16_t>(data[info.delaysOffset + i * 2 + 1]) << 8);
            if (d < MIN_FRAME_MS)
            {
                if (error)
                    *error = "frame delay must be >= 30";
                return false;
            }
        }
    }
    return true;
}

bool readDelays(File &file, const Info &info, uint16_t *out, String *error)
{
    if (!info.vartime)
        return false;
    file.seek(info.delaysOffset);
    if (file.read(reinterpret_cast<uint8_t *>(out), info.frameCount * 2) != info.frameCount * 2)
    {
        if (error)
            *error = "could not read frame delays";
        return false;
    }
    return true;
}

uint32_t totalDurationMs(const Info &info, const uint16_t *delays)
{
    if (info.frameCount == 0)
        return 0;
    if (!delays)
        return static_cast<uint32_t>(info.frameCount) * info.frameMs;
    uint32_t total = 0;
    for (uint8_t i = 0; i < info.frameCount; ++i)
        total += delays[i];
    return total;
}

uint32_t fileDurationMs(File &file)
{
    Header header;
    Info info;
    if (!readHeader(file, header, nullptr) || !parseInfo(header, file.size(), info, nullptr))
        return 0;
    uint16_t delays[60];
    const uint16_t *delayTable = info.vartime && readDelays(file, info, delays, nullptr) ? delays : nullptr;
    return totalDurationMs(info, delayTable);
}

uint32_t memDurationMs(const uint8_t *data, size_t length)
{
    Info info;
    if (!parseMem(data, length, info, nullptr))
        return 0;
    uint16_t delays[60];
    const uint16_t *delayTable = nullptr;
    if (info.vartime)
    {
        for (uint8_t i = 0; i < info.frameCount; ++i)
            delays[i] = static_cast<uint16_t>(data[info.delaysOffset + i * 2]) |
                        (static_cast<uint16_t>(data[info.delaysOffset + i * 2 + 1]) << 8);
        delayTable = delays;
    }
    return totalDurationMs(info, delayTable);
}

uint8_t frameAt(const Info &info, const uint16_t *delays, uint32_t nowMs)
{
    if (info.frameCount <= 1)
        return 0;

    if (!delays)
        return static_cast<uint8_t>((nowMs / info.frameMs) % info.frameCount);

    uint32_t cycle = 0;
    for (uint8_t i = 0; i < info.frameCount; ++i)
        cycle += delays[i];
    if (cycle == 0)
        return 0;

    uint32_t pos = nowMs % cycle;
    for (uint8_t i = 0; i < info.frameCount; ++i)
    {
        if (pos < delays[i])
            return i;
        pos -= delays[i];
    }
    return 0;
}

// 兼容入口：冷路径 / 调试用。热路径请走 IconCache（解码缓存）。
bool draw(File &file, MatrixCanvas &canvas, int x, int y, uint32_t nowMs, String *error)
{
    Header header;
    if (!readHeader(file, header, error))
        return false;
    Info info;
    if (!parseInfo(header, file.size(), info, error))
        return false;

    uint16_t delays[60];
    const uint16_t *delayTable = info.vartime && readDelays(file, info, delays, error) ? delays : nullptr;
    const uint8_t frame = frameAt(info, delayTable, nowMs);

    const size_t frameBytes = static_cast<size_t>(info.width) * info.height * 2;
    file.seek(info.pixelOffset + static_cast<size_t>(frame) * frameBytes);

    // 整帧一次读入，不再逐像素 read
    uint8_t buf[32 * 8 * 2];
    if (file.read(buf, frameBytes) != frameBytes)
    {
        if (error)
            *error = "could not read pixels";
        return false;
    }
    for (uint8_t py = 0; py < info.height; ++py)
    {
        for (uint8_t px = 0; px < info.width; ++px)
        {
            const size_t i = (py * info.width + px) * 2;
            const uint16_t rgb565 = static_cast<uint16_t>(buf[i]) |
                                    (static_cast<uint16_t>(buf[i + 1]) << 8);
            if (rgb565 != 0)
                canvas.pixel(x + px, y + py, rgb565ToRgb888(rgb565));
        }
    }
    return true;
}

bool parseMem(const uint8_t *data, size_t length, Info &info, String *error)
{
    if (!validateBytes(data, length, error))
        return false;
    Header header;
    memcpy(&header, data, sizeof(header));
    return parseInfo(header, length, info, error);
}

// PROGMEM 内置图标绘制：ESP32 上 Flash 平坦映射，逐字节读安全（避免非对齐 uint16 访问）
bool drawMem(const uint8_t *data, size_t length, MatrixCanvas &canvas, int x, int y, uint32_t nowMs, String *error)
{
    Info info;
    if (!parseMem(data, length, info, error))
        return false;

    uint16_t delays[60];
    const uint16_t *delayTable = nullptr;
    if (info.vartime)
    {
        for (uint8_t i = 0; i < info.frameCount; ++i)
            delays[i] = static_cast<uint16_t>(data[info.delaysOffset + i * 2]) |
                        (static_cast<uint16_t>(data[info.delaysOffset + i * 2 + 1]) << 8);
        delayTable = delays;
    }
    const uint8_t frame = frameAt(info, delayTable, nowMs);

    const size_t frameBytes = static_cast<size_t>(info.width) * info.height * 2;
    const uint8_t *px = data + info.pixelOffset + static_cast<size_t>(frame) * frameBytes;
    for (uint8_t py = 0; py < info.height; ++py)
    {
        for (uint8_t col = 0; col < info.width; ++col, px += 2)
        {
            const uint16_t rgb565 = static_cast<uint16_t>(px[0]) |
                                    (static_cast<uint16_t>(px[1]) << 8);
            if (rgb565 != 0)
                canvas.pixel(x + col, y + py, rgb565ToRgb888(rgb565));
        }
    }
    return true;
}
}
