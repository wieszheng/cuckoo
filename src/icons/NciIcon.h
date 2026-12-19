#ifndef NCIICON_H
#define NCIICON_H

#include <Arduino.h>
#include <FS.h>
#include "MatrixCanvas.h"

// NCI2 图标格式（唯一支持的版本）：
//   Header + 可选逐帧延时表（FLAG_VARTIME）+ RGB565 像素
//   逐帧延时语义与 PROGMEM 内置图标一致；文件与内置共用同一解码路径。
namespace NciIcon
{
constexpr uint8_t FLAG_RGB565 = 0x01;
constexpr uint8_t FLAG_VARTIME = 0x02; // Header 后紧跟 uint16 delays[frameCount]
constexpr uint16_t MIN_FRAME_MS = 30;
// 32x8x60 帧 RGB565 + 延时表 = 30852B，取整留余量；上传与播放共用同一上限
constexpr size_t MAX_BYTES = 32768;

struct Header
{
    char magic[4];      // "NCI2"
    uint8_t width;      // 1..32
    uint8_t height;     // 1..8
    uint8_t frameCount; // 1..60
    uint8_t flags;      // bit0: RGB565 little-endian；bit1(NCI2): 有逐帧延时表
    uint16_t frameMs;   // 全局帧延时（VARTIME 时仅作展示参考），0 表示 200ms
    uint16_t reserved;
} __attribute__((packed));

// 解析后的完整描述：校验通过 + 各段偏移
struct Info
{
    uint8_t width = 0;
    uint8_t height = 0;
    uint8_t frameCount = 0;
    uint16_t frameMs = 200; // 匀速延时（VARTIME 时不用）
    bool vartime = false;
    size_t delaysOffset = 0; // VARTIME 延时表文件偏移
    size_t pixelOffset = 0;  // 像素数据起始偏移
};

bool readHeader(File &file, Header &header, String *error = nullptr);
// 校验 magic/尺寸/帧数/文件长度，并算出延时表与像素偏移。仅接受 NCI2。
bool parseInfo(const Header &header, size_t fileSize, Info &info, String *error = nullptr);
bool validateBytes(const uint8_t *data, size_t length, String *error = nullptr);
// 内存缓冲（PROGMEM 内置图标）路径：与文件路径共用 parseInfo/frameAt
bool parseMem(const uint8_t *data, size_t length, Info &info, String *error = nullptr);
bool drawMem(const uint8_t *data, size_t length, MatrixCanvas &canvas, int x, int y, uint32_t nowMs, String *error = nullptr);
// 读取 VARTIME 延时表；out 至少 info.frameCount 个 uint16。非 VARTIME 直接返回 false。
bool readDelays(File &file, const Info &info, uint16_t *out, String *error = nullptr);
// 选帧：delays 非空按累计延时（与 IconPlayer PROGMEM 路径同一语义），否则匀速
uint8_t frameAt(const Info &info, const uint16_t *delays, uint32_t nowMs);
// 完整播放一遍的总时长（ms）：VARTIME 求和，否则 frameCount × frameMs
uint32_t totalDurationMs(const Info &info, const uint16_t *delays);
// 便捷入口：已打开文件 / 内存缓冲（内置图标）→ 总时长；解析失败返回 0
uint32_t fileDurationMs(File &file);
uint32_t memDurationMs(const uint8_t *data, size_t length);
bool draw(File &file, MatrixCanvas &canvas, int x, int y, uint32_t nowMs, String *error = nullptr);
uint32_t rgb565ToRgb888(uint16_t value);
}

#endif
