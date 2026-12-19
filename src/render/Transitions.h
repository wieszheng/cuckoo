#ifndef TRANSITIONS_H
#define TRANSITIONS_H

#include <Arduino.h>

// 过渡效果注册表。ID 是持久化与对外契约（NVS、Web UI、REST API 存的都是这个 ID），
// 已有值不能改，新效果只能追加。
//
//   Random  = 0  元效果，按 seed 从 1..21 里抽一个，整段过渡内不变
//   Slide   = 1  ... Interlace = 21   21 个真实效果
//   None    = 22 关闭过渡（直接切页）
//
// 注意：Random 是 0 号，所以"没配置"和"随机"共享一个值；None 单独放在末尾，
// 避免把 0 解释成"关闭"。
enum class Transition : uint8_t
{
    Random = 0,
    Slide,
    Dim,
    Zoom,
    Rotate,
    Pixelate,
    Curtain,
    Ripple,
    Blink,
    Reload,
    Fade,
    Cover,
    Uncover,
    Split,
    Blinds,
    Blocks,
    Flash,
    Diamond,
    Wave,
    Rain,
    Melt,
    Interlace,
    None,
    Count
};

constexpr uint8_t kTransitionIdRandom = 0;
constexpr uint8_t kTransitionIdFirst = 1;  // Slide
constexpr uint8_t kTransitionIdLast = 21;  // Interlace
constexpr uint8_t kTransitionIdNone = 22;
constexpr uint8_t kTransitionIdCount = 23;
constexpr uint8_t kTransitionEffectCount = kTransitionIdLast - kTransitionIdFirst + 1;  // 21

// API / NVS 用的稳定标识（小写）
constexpr const char *kTransitionNames[kTransitionIdCount] = {
    "random",  "slide",  "dim",     "zoom",    "rotate", "pixelate", "curtain", "ripple",
    "blink",   "reload", "fade",    "cover",   "uncover", "split",   "blinds",  "blocks",
    "flash",   "diamond", "wave",   "rain",    "melt",   "interlace", "none"};

// 缓动曲线：Eased 走 smoothstep，Linear 保持匀速。
// 位移类（Slide/Cover/Uncover/Wave/Rain/Melt/Rotate/Interlace）和几何揭示用 Eased，
// 亮度/色值类（Dim/Fade/Flash/Blink/Pixelate/Blocks/Zoom）用 Linear，观感更稳。
enum class TransitionPacing : uint8_t
{
    Eased = 0,
    Linear = 1
};

constexpr TransitionPacing kTransitionPacing[kTransitionIdCount] = {
    TransitionPacing::Eased,   // random
    TransitionPacing::Eased,   // slide
    TransitionPacing::Linear,  // dim
    TransitionPacing::Linear,  // zoom
    TransitionPacing::Eased,   // rotate
    TransitionPacing::Linear,  // pixelate
    TransitionPacing::Eased,   // curtain
    TransitionPacing::Eased,   // ripple
    TransitionPacing::Linear,  // blink
    TransitionPacing::Eased,   // reload
    TransitionPacing::Linear,  // fade
    TransitionPacing::Eased,   // cover
    TransitionPacing::Eased,   // uncover
    TransitionPacing::Eased,   // split
    TransitionPacing::Eased,   // blinds
    TransitionPacing::Linear,  // blocks
    TransitionPacing::Linear,  // flash
    TransitionPacing::Eased,   // diamond
    TransitionPacing::Eased,   // wave
    TransitionPacing::Eased,   // rain
    TransitionPacing::Eased,   // melt
    TransitionPacing::Eased,   // interlace
    TransitionPacing::Eased,   // none
};

inline const char *transitionNameOf(uint8_t id)
{
    return id < kTransitionIdCount ? kTransitionNames[id] : kTransitionNames[0];
}

inline bool transitionIsEased(Transition effect)
{
    const uint8_t id = static_cast<uint8_t>(effect);
    return id < kTransitionIdCount && kTransitionPacing[id] == TransitionPacing::Eased;
}

// 把"配置值"变成一个可播放的效果：None 保持 None，Random/越界按 seed 抽一个真实效果。
// seed 用过渡起始时间，保证同一段过渡里不会中途换效果。
inline Transition resolveTransition(uint8_t id, uint32_t seed)
{
    if (id == kTransitionIdNone)
        return Transition::None;
    if (id >= kTransitionIdFirst && id <= kTransitionIdLast)
        return static_cast<Transition>(id);
    return static_cast<Transition>(kTransitionIdFirst + (seed % kTransitionEffectCount));
}

inline bool parseTransitionName(const String &name, uint8_t &id)
{
    if (name.equalsIgnoreCase("off"))
    {
        id = kTransitionIdNone;
        return true;
    }
    for (uint8_t i = 0; i < kTransitionIdCount; ++i)
    {
        if (name.equalsIgnoreCase(kTransitionNames[i]))
        {
            id = i;
            return true;
        }
    }
    // 也接受直接给数字，方便脚本批量试效果
    if (name.length() > 0 && name.length() <= 3)
    {
        bool digits = true;
        for (size_t i = 0; i < name.length(); ++i)
            if (name[i] < '0' || name[i] > '9')
                digits = false;
        if (digits)
        {
            const int value = name.toInt();
            if (value >= 0 && value < kTransitionIdCount)
            {
                id = static_cast<uint8_t>(value);
                return true;
            }
        }
    }
    return false;
}

inline String transitionNamesJson()
{
    String json;
    json.reserve(180);
    json += '[';
    for (uint8_t i = 0; i < kTransitionIdCount; ++i)
    {
        if (i)
            json += ',';
        json += '"';
        json += kTransitionNames[i];
        json += '"';
    }
    json += ']';
    return json;
}

inline String transitionNamesHelp()
{
    String help;
    help.reserve(160);
    for (uint8_t i = 0; i < kTransitionIdCount; ++i)
    {
        if (i)
            help += ", ";
        help += kTransitionNames[i];
    }
    return help;
}

#endif
