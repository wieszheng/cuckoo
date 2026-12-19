#include "apps/WindApp.h"

#include "apps/WeatherApp.h"
#include "ColorUtil.h"
#include "IconStore.h"
#include "icons/IconData.h"
#include "icons/IconPlayer.h"

#include <Preferences.h>
#include <cstdio>
#include <cmath>

namespace
{
// 8x8 风图标：三条错位飘线（0 = 透明，PROGMEM，drawBitmap 直接画）
constexpr uint32_t C_WIND = 0x66CCFF;
const uint32_t GLYPH_WIND[64] PROGMEM = {
    0, 0, 0, 0, 0, 0, 0, 0,
    0, C_WIND, C_WIND, C_WIND, C_WIND, C_WIND, 0, 0,
    0, 0, 0, 0, 0, 0, C_WIND, 0,
    C_WIND, C_WIND, C_WIND, C_WIND, C_WIND, C_WIND, C_WIND, 0,
    0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, C_WIND, C_WIND, C_WIND, C_WIND, C_WIND, 0,
    0, 0, 0, 0, 0, C_WIND, C_WIND, 0,
    0, 0, 0, 0, 0, 0, 0, 0,
};

// 8 方位箭头（8x8，每行一个字节，MSB = 最左像素），顺序 N,NE,E,SE,S,SW,W,NW。
// 有风向数据时按扇区选其一画在左侧 8px（所有单位通用）。
const uint8_t GLYPH_ARROWS[8][8] PROGMEM = {
    // N ↑
    {0x18, 0x3C, 0x7E, 0x18, 0x18, 0x18, 0x18, 0x00},
    // NE ↗
    {0x0F, 0x07, 0x0F, 0x1B, 0x33, 0x60, 0xC0, 0x00},
    // E →
    {0x00, 0x04, 0x06, 0xFF, 0xFF, 0x06, 0x04, 0x00},
    // SE ↘
    {0x00, 0xC0, 0x60, 0x33, 0x1B, 0x0F, 0x07, 0x0F},
    // S ↓
    {0x00, 0x18, 0x18, 0x18, 0x18, 0x7E, 0x3C, 0x18},
    // SW ↙
    {0x00, 0x03, 0x06, 0xCC, 0xD8, 0xF0, 0xE0, 0xF0},
    // W ←
    {0x00, 0x20, 0x60, 0xFF, 0xFF, 0x60, 0x20, 0x00},
    // NW ↖
    {0xF0, 0xE0, 0xF0, 0xD8, 0xCC, 0x06, 0x03, 0x00},
};

// 8 方位规范名（来向，与 windDir 一致）：0=N(北) 45=NE ... 315=NW
const char *const DIR_NAMES[WindApp::DIR_COUNT] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
} // namespace

WindApp::WindApp(const WeatherApp *weather) : weather_(weather) {}

const char *WindApp::name() const
{
    return "Wind";
}

const char *WindApp::dirName(uint8_t index)
{
    return index < DIR_COUNT ? DIR_NAMES[index] : nullptr;
}

int WindApp::dirIndex(const String &name)
{
    for (uint8_t i = 0; i < DIR_COUNT; ++i)
    {
        if (name.equalsIgnoreCase(DIR_NAMES[i]))
            return i;
    }
    return -1;
}

// ---------- 设置（NVS） ----------

void WindApp::loadIfNeeded()
{
    if (settingsLoaded_)
        return;
    settingsLoaded_ = true;
    Preferences prefs;
    if (!prefs.begin(NVS_NAMESPACE, true))
        return;
    // 出厂默认单位 m/s；NVS 无 unit 键时生效，已 PATCH 过设置的设备仍读回原值
    unit_ = static_cast<Unit>(constrain(prefs.getUChar(KEY_UNIT, static_cast<uint8_t>(Unit::Ms)), 0, 4));
    hasTextColor_ = prefs.isKey(KEY_TEXT_COLOR);
    if (hasTextColor_)
        textColor_ = prefs.getUInt(KEY_TEXT_COLOR, DEFAULT_TEXT_COLOR);

    // 8 方位图标绑定（所有单位通用）：csv "N=foo,SE=bar"
    const String csv = prefs.getString(KEY_DIR_ICONS, "");
    int start = 0;
    while (start < static_cast<int>(csv.length()))
    {
        int comma = csv.indexOf(',', start);
        if (comma < 0)
            comma = csv.length();
        String pair = csv.substring(start, comma);
        pair.trim();
        const int eq = pair.indexOf('=');
        if (eq > 0)
        {
            const int idx = dirIndex(pair.substring(0, eq));
            String iconName = pair.substring(eq + 1);
            iconName.trim();
            if (idx >= 0 && iconName.length())
                dirIcons_[idx] = iconName;
        }
        start = comma + 1;
    }
    prefs.end();
}

bool WindApp::save()
{
    Preferences prefs;
    if (!prefs.begin(NVS_NAMESPACE, false))
        return false;
    prefs.putUChar(KEY_UNIT, static_cast<uint8_t>(unit_));
    if (hasTextColor_)
        prefs.putUInt(KEY_TEXT_COLOR, textColor_);
    else
        prefs.remove(KEY_TEXT_COLOR);
    prefs.end();
    return true;
}

// ---------- 图标绑定 ----------

bool WindApp::setIconName(const String &name)
{
    String trimmed = name;
    trimmed.trim();
    if (trimmed.length() && !IconStore.exists(trimmed) && !IconData::find(trimmed))
        return false;
    icon_ = trimmed; // NVS 持久化由通用 icon 路由负责
    return true;
}

bool WindApp::saveDirIcons()
{
    String csv;
    for (uint8_t i = 0; i < DIR_COUNT; ++i)
    {
        if (!dirIcons_[i].length())
            continue;
        if (csv.length())
            csv += ',';
        csv += DIR_NAMES[i];
        csv += '=';
        csv += dirIcons_[i];
    }

    Preferences prefs;
    if (!prefs.begin(NVS_NAMESPACE, false))
        return false;
    const bool ok = csv.length() ? (prefs.putString(KEY_DIR_ICONS, csv) > 0)
                                 : (prefs.remove(KEY_DIR_ICONS) || true);
    prefs.end();
    return ok;
}

WindApp::IconBindResult WindApp::setDirIcon(const String &direction, const String &iconName)
{
    loadIfNeeded();

    const int idx = dirIndex(direction);
    if (idx < 0)
        return IconBindResult::NoSuchDirection;

    String name = iconName;
    name.trim();
    if (name.length() > ICON_NAME_MAX)
        return IconBindResult::NoSuchIcon;

    // 只接受真实存在的图标：上传过的文件，或内置图标名
    if (name.length() && !IconStore.exists(name) && !IconData::find(name))
        return IconBindResult::NoSuchIcon;

    String previous = dirIcons_[idx];
    dirIcons_[idx] = name;
    if (!saveDirIcons())
    {
        dirIcons_[idx] = previous;
        return IconBindResult::StorageError;
    }
    return IconBindResult::Ok;
}

String WindApp::dirIconsJson() const
{
    const_cast<WindApp *>(this)->loadIfNeeded();
    String json = F("{");
    for (uint8_t i = 0; i < DIR_COUNT; ++i)
    {
        if (i)
            json += ',';
        json += '"';
        json += DIR_NAMES[i];
        json += F("\":");
        if (dirIcons_[i].length())
        {
            json += '"';
            json += dirIcons_[i];
            json += '"';
        }
        else
            json += F("null");
    }
    json += '}';
    return json;
}

// ---------- 单位换算 ----------

uint8_t WindApp::beaufortLevel(float kmh)
{
    // WMO 蒲福风级阈值（km/h 上限）：0 级 <1，12 级 ≥118
    static constexpr float LIMITS[] = {1, 6, 12, 20, 29, 39, 50, 62, 75, 89, 103, 118};
    uint8_t level = 0;
    while (level < 12 && kmh >= LIMITS[level])
        ++level;
    return level;
}

void WindApp::buildText(float kmh, char *buf, size_t len) const
{
    // 紧凑格式：数字紧跟单位、无空格，让 6 字符落进右侧 24px 区域静态居中。
    // 3x5 字体只有大写（glyphFor 把 a-z 映射成 A-Z），故 m/s 实际渲染为 M/S。
    // 注意：Unit::Dir 由 render() 单独生成方位缩写，不走这里。
    switch (unit_)
    {
    case Unit::Ms:
        snprintf(buf, len, "%.1fm/s", kmh / 3.6f);
        break;
    case Unit::Beaufort:
        snprintf(buf, len, "%uF", static_cast<unsigned>(beaufortLevel(kmh)));
        break;
    case Unit::Gust:
        snprintf(buf, len, "%dG", static_cast<int>(lroundf(kmh)));
        break;
    case Unit::Kmh:
    default:
        snprintf(buf, len, "%dkm/h", static_cast<int>(lroundf(kmh)));
        break;
    }
}

void WindApp::drawGlyph(MatrixCanvas &canvas)
{
    canvas.drawBitmap(0, 0, 8, 8, GLYPH_WIND, true);
}

void WindApp::drawDirArrow(MatrixCanvas &canvas, uint16_t fromDeg, uint32_t color)
{
    // 气象风向是"来向"；箭头画吹向（+180°），更符合"风往哪吹"的直觉。
    // 8 方位扇区居中量化：+22.5° 后整除 45°
    const uint16_t toDeg = (fromDeg + 180 + 22) % 360;
    const uint8_t sector = static_cast<uint8_t>(toDeg / 45); // 0=N ... 7=NW
    for (int y = 0; y < 8; ++y)
    {
        const uint8_t row = pgm_read_byte(&GLYPH_ARROWS[sector][y]);
        for (int x = 0; x < 8; ++x)
        {
            if (row & (0x80 >> x))
                canvas.pixel(x, y, color);
        }
    }
}

// ---------- 渲染 ----------

void WindApp::render(MatrixCanvas &canvas)
{
    canvas.clear();
    const uint32_t now = millis();

    loadIfNeeded();

    if (!weather_ || !weather_->hasWind())
    {
        canvas.drawMarqueeSmallText3x5(F("NO DATA"), 0, canvas.width() - 1, 1, 0x223344, now);
        return;
    }

    // 显示数值：gust 模式优先阵风，无阵风数据回退平均风速；其余用平均风速
    float kmh = weather_->windKmh();
    if (unit_ == Unit::Gust && weather_->hasGust())
        kmh = weather_->gustKmh();

    // 左侧 8px 图标：所有单位通用，方位优先。
    // ① 有风向数据 → 按来向量化到 8 扇区，绑定图标优先（NCI2 动画逐帧），
    //   未绑定/文件失效回退内置 8 方位箭头；
    // ② 无风向数据 → 通用单图标绑定，未绑定/失效回退出厂"三条飘线"位图。
    // 图标固定左侧 8px，文字在剩余 24px 里居中
    const bool hasDir = weather_->hasWindDir();
    uint8_t sector = 0;
    if (hasDir)
    {
        // (deg+22)%360/45 居中量化，与 8 方位绑定键一致
        const uint16_t deg = weather_->windDirDeg();
        sector = static_cast<uint8_t>(((deg + 22) % 360) / 45);
        const String &bound = dirIcons_[sector];
        if (!(bound.length() && IconPlayer::draw(canvas, bound, nullptr, 0, 0, now)))
            drawDirArrow(canvas, deg, resolvedColor());
    }
    else if (!(icon_.length() && IconPlayer::draw(canvas, icon_, nullptr, 0, 0, now)))
    {
        drawGlyph(canvas);
    }

    // 右侧文字：dir 单位显示方位缩写（无风向数据显示 NO DIR），其余按 unit 显示数值
    char buf[16];
    if (unit_ == Unit::Dir)
        snprintf(buf, sizeof(buf), "%s", hasDir ? DIR_NAMES[sector] : "NO DIR");
    else
        buildText(kmh, buf, sizeof(buf));
    const String text(buf);
    const int textW = canvas.smallTextWidth(text);
    const int left = 8;
    const int avail = static_cast<int>(canvas.width()) - left;

    if (textW <= avail)
    {
        const int x = left + max(0, (avail - textW) / 2);
        canvas.drawSmallText3x5(text, x, 1, resolvedColor());
    }
    else
    {
        // 超宽兜底（如三位数 km/h）：滚动显示
        canvas.drawMarqueeSmallText3x5(text, left, canvas.width() - 1, 1, resolvedColor(), now);
    }
}

// ---------- 个性化设置 ----------

String WindApp::settingsJson() const
{
    const_cast<WindApp *>(this)->loadIfNeeded();
    String json = F("{\"unit\":");
    switch (unit_)
    {
    case Unit::Ms:
        json += F("\"ms\"");
        break;
    case Unit::Beaufort:
        json += F("\"beaufort\"");
        break;
    case Unit::Gust:
        json += F("\"gust\"");
        break;
    case Unit::Dir:
        json += F("\"dir\"");
        break;
    default:
        json += F("\"kmh\"");
        break;
    }
    json += ',';
    ColorUtil::appendJsonOrNull(json, "textColor", hasTextColor_, textColor_);
    json += '}';
    return json;
}

bool WindApp::patchSettings(JsonObjectConst obj, String &error)
{
    loadIfNeeded();

    Unit newUnit = unit_;
    bool newHasColor = hasTextColor_;
    uint32_t newColor = textColor_;

    for (JsonPairConst kv : obj)
    {
        const String key = kv.key().c_str();
        if (key == "unit")
        {
            if (!kv.value().is<const char *>())
            {
                error = F("unit must be \"kmh\", \"ms\", \"beaufort\", \"gust\" or \"dir\"");
                return false;
            }
            const String v = kv.value().as<const char *>();
            if (v == "kmh")
                newUnit = Unit::Kmh;
            else if (v == "ms")
                newUnit = Unit::Ms;
            else if (v == "beaufort")
                newUnit = Unit::Beaufort;
            else if (v == "gust")
                newUnit = Unit::Gust;
            else if (v == "dir")
                newUnit = Unit::Dir;
            else
            {
                error = F("unit must be \"kmh\", \"ms\", \"beaufort\", \"gust\" or \"dir\"");
                return false;
            }
        }
        else if (key == "textColor")
        {
            if (kv.value().isNull())
            {
                newHasColor = false;
            }
            else
            {
                uint32_t rgb = 0;
                if (!ColorUtil::parse(kv.value(), rgb))
                {
                    error = F("textColor must be #RRGGBB, [r,g,b], 0xRRGGBB or null");
                    return false;
                }
                newColor = rgb;
                newHasColor = true;
            }
        }
        else
        {
            error = "unknown setting: " + key;
            return false;
        }
    }

    const Unit oldUnit = unit_;
    const bool oldHasColor = hasTextColor_;
    const uint32_t oldColor = textColor_;
    unit_ = newUnit;
    hasTextColor_ = newHasColor;
    textColor_ = newColor;
    if (!save())
    {
        unit_ = oldUnit;
        hasTextColor_ = oldHasColor;
        textColor_ = oldColor;
        error = F("could not persist settings");
        return false;
    }
    return true;
}
