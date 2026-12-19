#include "icons/IconPlayer.h"

#include "IconStore.h"
#include "icons/NciIcon.h"

namespace IconPlayer
{
bool draw(MatrixCanvas &canvas, const String &iconName, const BuiltinIcon *fallback, int x, int y, uint32_t nowMs)
{
    if (iconName.length())
    {
        // 1) 用户上传的图标文件
        if (IconStore.draw(iconName, canvas, x, y, nowMs, nullptr))
            return true;

        // 2) 同名内置图标：让内置图标也能被 app 按名字引用，和文件图标同一个解码器
        if (const BuiltinIcon *builtin = IconData::find(iconName))
        {
            if (builtin->data &&
                NciIcon::drawMem(builtin->data, builtin->length, canvas, x, y, nowMs, nullptr))
                return true;
        }
    }

    // 3) 出厂回退
    if (!fallback || !fallback->data)
        return false;
    return NciIcon::drawMem(fallback->data, fallback->length, canvas, x, y, nowMs, nullptr);
}
}
