#ifndef WINDAPP_H
#define WINDAPP_H

#include "apps/IApp.h"

class WeatherApp;

// 风速应用（普通轮换应用）：左侧 8x8 图标按风向常驻显示 8 方位（绑定图标优先、
// 内置箭头回退）；无风向数据时回退通用单图标绑定 / 出厂"三条飘线"位图。
// 右侧风速数字 + 单位。
//
// 数据复用 WeatherApp 的拉取链路：Open-Meteo 同一请求带回 wind_speed_10m /
// wind_gusts_10m / wind_direction_10m，本 app 只读不拉——Weather 没数据时
// 这里也显示 NO DATA。手动推送走 PUT /apps/Weather/data 的可选字段
// windKmh / gustKmh / windDir。
//
// 显示单位（settings 的 unit，NVS namespace "wind"）：
//   "ms"       —— 默认，米/秒，一位小数，紧凑格式 "3.4m/s"
//   "kmh"      —— "12km/h"（Open-Meteo 原生，10 分钟平均风速）
//   "beaufort" —— 蒲福风级（中国习惯"几级风"），如 "6F"
//   "gust"     —— 阵风（3s 滑动窗口最大风速），如 "18G"；无阵风数据回退平均风速
//   "dir"      —— 风向文字模式：右侧显示 8 方位缩写 N/NE/E/SE/S/SW/W/NW
//                （按来向量化，与左侧图标同一扇区）；无风向数据显示 "NO DIR"。
//                左侧图标与其他单位一致（方位图标常驻）
// 显示统一用紧凑格式（数字紧跟单位、无空格），适配右侧 24px 文字区，避免滚动。
// 注意 3x5 字体只有大写，小写单位符号会被自动渲染成大写（m/s → M/S）。
// 文字色 textColor，null 回落出厂青蓝。
class WindApp : public IApp
{
public:
    enum class Unit : uint8_t
    {
        Kmh = 0,
        Ms = 1,
        Beaufort = 2,
        Gust = 3,
        Dir = 4
    };

    // 8 方位图标绑定结果，供 API 层映射 HTTP 状态码
    enum class IconBindResult : uint8_t
    {
        Ok = 0,
        NoSuchDirection = 1, // 方向名不是 N/NE/E/SE/S/SW/W/NW
        NoSuchIcon = 2,      // 图标库（文件 + 内置）里不存在
        StorageError = 3
    };

    static constexpr uint8_t DIR_COUNT = 8;
    static const char *dirName(uint8_t index); // 0..7 → "N".."NW"，越界 nullptr
    static int dirIndex(const String &name);   // 大小写不敏感，未知名返回 -1

    explicit WindApp(const WeatherApp *weather);

    const char *name() const override;
    void render(MatrixCanvas &canvas) override;

    // 图标绑定（单图标，无风向数据时的回退）：NVS 持久化由通用 icon 路由 + restoreAppIcon 负责
    const String &iconName() const override { return icon_; }
    bool setIconName(const String &name) override;

    // 8 方位图标映射（所有单位通用，有风向数据时生效）。iconName 为空 = 解绑该方位回内置箭头；
    // 非空必须在图标库里真实存在（上传文件或内置）。NVS 由本类自己持久化。
    IconBindResult setDirIcon(const String &direction, const String &iconName);
    // 8 方位绑定表（供 API 回读），形如 {"N":null,"NE":"foo",...}
    String dirIconsJson() const;

    // 个性化设置（NVS namespace "wind"）
    String settingsJson() const override;
    bool patchSettings(JsonObjectConst obj, String &error) override;

private:
    static constexpr const char *NVS_NAMESPACE = "wind";
    static constexpr const char *KEY_UNIT = "unit";
    static constexpr const char *KEY_TEXT_COLOR = "textCol"; // NVS 键最长 15 字符
    static constexpr const char *KEY_DIR_ICONS = "dirIcons"; // csv: "N=foo,SE=bar"
    static constexpr uint32_t DEFAULT_TEXT_COLOR = 0x66CCFF; // 出厂青蓝（风）
    static constexpr size_t ICON_NAME_MAX = 31;

    const WeatherApp *weather_; // 数据源（不拥有）
    String icon_;               // 单图标绑定名，空 = 出厂程序位图
    String dirIcons_[DIR_COUNT]; // 8 方位绑定（所有单位通用），空 = 回退内置箭头

    bool settingsLoaded_ = false;
    Unit unit_ = Unit::Ms; // 出厂默认 m/s（loadIfNeeded 从 NVS 读回已保存值）
    bool hasTextColor_ = false;
    uint32_t textColor_ = DEFAULT_TEXT_COLOR;

    void loadIfNeeded();
    bool save();
    bool saveDirIcons();

    uint32_t resolvedColor() const { return hasTextColor_ ? textColor_ : DEFAULT_TEXT_COLOR; }
    // 风速（km/h）→ 蒲福风级 0..12（WMO 阈值表）
    static uint8_t beaufortLevel(float kmh);
    // 组合显示文本：数字 + 紧凑单位后缀（"12km/h" / "3.4m/s" / "6F" / "18G"）；dir 单位不走这里
    void buildText(float kmh, char *buf, size_t len) const;
    // 出厂程序位图（8x8 三条飘线）
    static void drawGlyph(MatrixCanvas &canvas);
    // 风向（度，来向）→ 8 方位箭头位图（箭头指吹向 = 来向 +180°）
    static void drawDirArrow(MatrixCanvas &canvas, uint16_t fromDeg, uint32_t color);
};

#endif
