#ifndef ICONCACHE_H
#define ICONCACHE_H

#include <Arduino.h>
#include <FS.h>
#include <vector>
#include "MatrixCanvas.h"
#include "icons/NciIcon.h"

// 图标解码缓存：.nci 文件打开一次、RGB565→RGB888 只转一次，
// 之后每帧纯内存 blit。单图标解码后超过 kMaxDecodedBytes 自动降级为
// 流式模式（常驻文件句柄 + 当前帧缓冲，换帧时整帧 bulk read），
// 大动画无硬上限。
class IconCache_
{
public:
    struct Entry
    {
        String name;
        NciIcon::Info info;              // 尺寸/帧数/延时模式/像素偏移
        std::vector<uint16_t> delays;    // VARTIME：逐帧延时表（120B 封顶）
        bool streaming = false;
        std::vector<uint32_t> frames;    // 非流式：全部帧 RGB888
        File file;                       // 流式：常驻句柄
        std::vector<uint8_t> frameBuf;   // 流式：当前帧原始 RGB565
        uint8_t lastFrame = 0xFF;
        uint32_t lastUseMs = 0;
    };

    static IconCache_ &getInstance();

    bool draw(const String &name, const String &path, MatrixCanvas &canvas,
              int x, int y, uint32_t nowMs, String *error = nullptr);
    void invalidate(const String &name);
    void clear();

private:
    IconCache_() = default;

    static constexpr size_t kMaxEntries = 4;
    static constexpr size_t kMaxDecodedBytes = 24 * 1024;

    Entry *load(const String &name, const String &path, String *error);
    Entry *find(const String &name);
    void evictLru();
    bool drawCached(Entry &e, MatrixCanvas &canvas, int x, int y, uint32_t nowMs, String *error);

    std::vector<Entry> entries_;
};

extern IconCache_ &IconCache;

#endif  // ICONCACHE_H
