#ifndef ICONSTORE_H
#define ICONSTORE_H

#include <Arduino.h>
#include <FS.h>
#include "MatrixCanvas.h"

class IconStore_
{
private:
    IconStore_() = default;

public:
    static IconStore_ &getInstance();

    bool begin();
    bool saveNci(const String &name, const uint8_t *data, size_t length, String &error);

    // 流式上传：边收边写临时文件，收完校验头部再原子改名，全程只占一个 FILE 句柄
    File openUploadTemp();
    void abortUpload();
    bool commitUpload(const String &name, String &error);

    bool remove(const String &name);
    bool exists(const String &name) const;
    // 图标动画完整播放一遍的总时长（ms）；文件不存在或损坏返回 0
    uint32_t animationDurationMs(const String &name) const;
    bool draw(const String &name, MatrixCanvas &canvas, int x, int y, uint32_t nowMs, String *error = nullptr);
    String listJson() const;

private:
    String pathFor(const String &name) const;
    bool validName(const String &name) const;
};

extern IconStore_ &IconStore;

#endif
