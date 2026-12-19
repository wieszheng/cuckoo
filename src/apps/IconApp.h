#ifndef ICONAPP_H
#define ICONAPP_H

#include "apps/IApp.h"
#include "icons/IconData.h"

// 全屏图标应用。
//
// 图标名分两层：
//   defaultIcon —— 出厂默认（编译期），可以为 LittleFS 里的文件名，也可以是内置图标名
//   icon_       —— 用户绑定（NVS 持久化），为空表示用出厂默认
// 解析链在 IconPlayer：绑定名 → /ICONS/<name>.nci → 同名内置图标 → fallback → 占位文字
class IconApp : public IApp
{
public:
    IconApp(const char *appName, const char *defaultIcon, const BuiltinIcon *fallback);

    const char *name() const override;
    void render(MatrixCanvas &canvas) override;

    const String &iconName() const override;
    const char *defaultIconName() const override;
    bool setIconName(const String &name) override;

private:
    const char *name_;
    String defaultIcon_;
    String icon_;   // 用户绑定，空 = 未绑定
    const BuiltinIcon *fallback_;
};

#endif
