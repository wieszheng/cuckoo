#include "apps/IconApp.h"

#include "icons/IconPlayer.h"

IconApp::IconApp(const char *appName, const char *defaultIcon, const BuiltinIcon *fallback)
    : name_(appName), defaultIcon_(defaultIcon ? defaultIcon : ""), fallback_(fallback)
{
}

const char *IconApp::name() const
{
    return name_;
}

const String &IconApp::iconName() const
{
    return icon_;
}

const char *IconApp::defaultIconName() const
{
    return defaultIcon_.length() ? defaultIcon_.c_str() : nullptr;
}

bool IconApp::setIconName(const String &name)
{
    icon_ = name;   // 空串 = 清除绑定，回到 defaultIcon
    return true;
}

void IconApp::render(MatrixCanvas &canvas)
{
    canvas.clear();

    // 绑定名优先；未绑定时用出厂默认名。两者都为空的极少数情况交给 fallback/占位
    const String &active = icon_.length() ? icon_ : defaultIcon_;

    // 图标绘制在 (0,0)：32x8 满屏图标直接铺满。帧推进无状态（nowMs 驱动）。
    if (IconPlayer::draw(canvas, active, fallback_, 0, 0))
        return;

    // 绑定/默认都解析不到时的占位提示
    const String text = "ICON";
    const int x = max(0, (static_cast<int>(canvas.width()) - canvas.smallTextWidth(text)) / 2);
    canvas.drawSmallText3x5(text, x, 1, 0xFFAA00);
}
