#ifndef TRANSITIONCOMPOSER_H
#define TRANSITIONCOMPOSER_H

#include "MatrixCanvas.h"
#include "render/Transitions.h"

namespace transition
{

// 把 from -> to 在进度 p (0..1) 处的混合结果写进 out，覆盖全部像素。
// dir < 0 让方向敏感的效果反向播放（Slide/Cover/Uncover/Rotate/Wave/Rain/Melt/Interlace）。
// out 与 from/to 尺寸一致；布局不同也能工作，只是少了 memcpy 快路径。
void compose(MatrixCanvas &out, const MatrixCanvas &from, const MatrixCanvas &to,
             Transition effect, float p, int8_t dir);

}  // namespace transition

#endif
