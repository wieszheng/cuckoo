#include "IconStore.h"
#include "icons/NciIcon.h"
#include "icons/IconCache.h"

#include <LittleFS.h>

namespace
{
constexpr const char *ICON_DIR = "/ICONS";
constexpr const char *UPLOAD_TMP = "/ICONS/.upload.tmp";
}

IconStore_ &IconStore_::getInstance()
{
    static IconStore_ instance;
    return instance;
}

IconStore_ &IconStore = IconStore.getInstance();

bool IconStore_::begin()
{
    if (!LittleFS.begin(true))
        return false;
    if (!LittleFS.exists(ICON_DIR))
        LittleFS.mkdir(ICON_DIR);
    return true;
}

bool IconStore_::validName(const String &name) const
{
    if (name.length() == 0 || name.length() > 31)
        return false;
    for (size_t i = 0; i < name.length(); ++i)
    {
        char c = name[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-'))
            return false;
    }
    return true;
}

String IconStore_::pathFor(const String &name) const
{
    return String(ICON_DIR) + "/" + name + ".nci";
}

bool IconStore_::saveNci(const String &name, const uint8_t *data, size_t length, String &error)
{
    if (!validName(name))
    {
        error = "invalid icon name";
        return false;
    }
    if (!NciIcon::validateBytes(data, length, &error))
        return false;

    File f = LittleFS.open(pathFor(name), "w");
    if (!f)
    {
        error = "could not open icon file";
        return false;
    }
    const size_t written = f.write(data, length);
    f.close();
    if (written != length)
    {
        error = "could not write icon file";
        return false;
    }
    IconCache.invalidate(name);   // 内容变了，缓存的旧解码作废
    return true;
}

File IconStore_::openUploadTemp()
{
    LittleFS.remove(UPLOAD_TMP);
    return LittleFS.open(UPLOAD_TMP, "w");
}

void IconStore_::abortUpload()
{
    LittleFS.remove(UPLOAD_TMP);
}

bool IconStore_::commitUpload(const String &name, String &error)
{
    if (!validName(name))
    {
        error = "invalid icon name";
        abortUpload();
        return false;
    }

    File f = LittleFS.open(UPLOAD_TMP, "r");
    if (!f)
    {
        error = "upload stream missing";
        return false;
    }

    // 只在收完后校验一次头部：magic/尺寸/帧数/声明的总长度
    NciIcon::Header header;
    NciIcon::Info info;
    const size_t size = f.size();
    const bool ok = NciIcon::readHeader(f, header, &error) &&
                    NciIcon::parseInfo(header, size, info, &error);
    f.close();
    if (!ok)
    {
        abortUpload();
        return false;
    }

    const String target = pathFor(name);
    LittleFS.remove(target);   // rename 不覆盖同名文件
    if (!LittleFS.rename(UPLOAD_TMP, target))
    {
        error = "could not finalize icon file";
        abortUpload();
        return false;
    }

    IconCache.invalidate(name);   // 内容变了，缓存的旧解码作废
    return true;
}

bool IconStore_::remove(const String &name)
{
    if (!validName(name))
        return false;
    IconCache.invalidate(name);
    return LittleFS.remove(pathFor(name));
}

bool IconStore_::exists(const String &name) const
{
    return validName(name) && LittleFS.exists(pathFor(name));
}

uint32_t IconStore_::animationDurationMs(const String &name) const
{
    if (!validName(name))
        return 0;
    File f = LittleFS.open(pathFor(name), "r");
    if (!f)
        return 0;
    const uint32_t total = NciIcon::fileDurationMs(f);
    f.close();
    return total;
}

bool IconStore_::draw(const String &name, MatrixCanvas &canvas, int x, int y, uint32_t nowMs, String *error)
{
    if (!validName(name))
    {
        if (error)
            *error = "invalid icon name";
        return false;
    }
    // 走解码缓存：文件只开一次，热路径零 I/O（超限自动流式）
    return IconCache.draw(name, pathFor(name), canvas, x, y, nowMs, error);
}

String IconStore_::listJson() const
{
    String json = "{\"icons\":[";
    File dir = LittleFS.open(ICON_DIR);
    bool first = true;
    if (dir && dir.isDirectory())
    {
        for (File f = dir.openNextFile(); f; f = dir.openNextFile())
        {
            String name = f.name();
            int slash = name.lastIndexOf('/');
            if (slash >= 0)
                name = name.substring(slash + 1);
            if (!name.endsWith(".nci"))
                continue;

            NciIcon::Header header;
            NciIcon::Info info;
            String ignored;
            if (!NciIcon::readHeader(f, header, &ignored) || !NciIcon::parseInfo(header, f.size(), info, &ignored))
                continue;

            name = name.substring(0, name.length() - 4);
            if (!first)
                json += ',';
            first = false;
            json += "{\"name\":\"";
            json += name;
            json += "\",\"width\":";
            json += info.width;
            json += ",\"height\":";
            json += info.height;
            json += ",\"frames\":";
            json += info.frameCount;
            json += ",\"frameMs\":";
            json += info.frameMs;
            json += ",\"vartime\":";
            json += info.vartime ? "true" : "false";
            json += ",\"format\":\"";
            json += info.vartime ? "nci2-rgb565-vartime" : "nci2-rgb565";
            json += "\"}";
        }
    }
    json += "]}";
    return json;
}
