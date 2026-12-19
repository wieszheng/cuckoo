#ifndef DISPLAYMANAGER_H
#define DISPLAYMANAGER_H

#include <Arduino.h>

#include "Input.h"

enum class ProvisioningDisplayStatus : uint8_t
{
    Waiting = 0,
    Connecting = 1,
    Success = 2,
    Failed = 3,
    Rebooting = 4 // 凭据已保存、即将重启（对齐 ng：改凭据重启后生效）
};

// setAppIcon 的结果，供 API 层映射 HTTP 状态码
enum class AppIconResult : uint8_t
{
    Ok = 0,
    NoSuchApp = 1,
    NoSuchIcon = 2,
    NotSupported = 3,
    StorageError = 4
};

// setWeatherIcon 的结果，供 API 层映射 HTTP 状态码
enum class WeatherIconResult : uint8_t
{
    Ok = 0,
    NoSuchCondition = 1, // 状况名不是 sun/suncloud/cloud/fog/rain/snow/storm
    NoSuchIcon = 2,      // 图标库里没有这个图标（上传过 或 内置）
    StorageError = 3
};

// setWindIcon 的结果，供 API 层映射 HTTP 状态码
enum class WindIconResult : uint8_t
{
    Ok = 0,
    NoSuchDirection = 1, // 方位名不是 N/NE/E/SE/S/SW/W/NW
    NoSuchIcon = 2,      // 图标库里没有这个图标（上传过 或 内置）
    StorageError = 3
};

// setAppEnabled / setAppOrder 的结果，供 API 层映射 HTTP 状态码
enum class AppManageResult : uint8_t
{
    Ok = 0,
    NoSuchApp = 1,
    LastEnabled = 2,  // 不允许禁用最后一个启用的应用
    UnknownApp = 3,   // 名单里有不认识的 app 名
    StorageError = 4,
    InvalidValue = 5  // 取值非法（如单 app 时长超出 1000..60000）
};

class DisplayManager_
{
private:
    DisplayManager_() = default;

    void renderOnce(uint32_t now);

public:
    static DisplayManager_ &getInstance();

    void setup();
    void tick();
    // 长阻塞路径（HTTP 上传等）主动推帧，避免 loop 被占用时画面停住。
    // RenderScheduler 把所有权交给独立任务时自动让位
    void pump();

    // 阻塞窗口的"渲染托管"：WebServer 的 raw body 读取会阻塞在
    // client.readBytes(1436) 里（body 凑不满缓冲区时等到 Stream 超时，默认 1s），
    // 这段时间 loop() 不跑、连 pump() 都插不进去。begin/end 之间把出帧交给
    // 独立任务。画布所有权（抢占、让位、退出等待）统一由
    // render/RenderScheduler.h 的 RenderScheduler 管理，开机动画与此处共用一套。
    void beginBlockingRender();
    void endBlockingRender();
    // 托管任务的帧源入口（renderOnce 是私有实现，帧源经此公开包装调用）
    void renderBlockingFrame(uint32_t now);

    // OTA 固件升级进度画面：直接绘制并立即推帧（上传期间 loop 被占，
    // tick 不跑，由上传回调主动调用）
    void showOtaProgress(uint8_t percent);

    // 矩阵尺寸（供 capabilities 等接口用）
    uint8_t width() const;
    uint8_t height() const;
    void showBootMessage(const char *text);
    // 开机动画（循环播放直到 stop）。start/stop 之间动画跑在独立 FreeRTOS
    // 任务里——setup() 的阻塞段（WiFi 连接最长 10s）画面不会冻住。
    // 画布所有权由 RenderScheduler 显式托管：start 抢占、stop 归还，
    // 期间 tick()/pump() 自动让位，不再依赖注释约定。
    // 播放期间固定亮度 60、不做 gamma（不受夜间模式/亮度/gamma 设置影响）。
    void startBootAnimation(uint16_t fallbackDurationMs = 1800);
    // 传了 address（WiFi 连上）：动画切换成把地址滚一遍（放不下从右向左滚出，
    // 放得下居中停 2s），滚完再停任务；没传则直接停。
    // 等任务真正退出（防挂死最多 500ms）后恢复分级设置
    void stopBootAnimation(const String &address = "");
    void setProvisioningMode(bool enabled);
    void setProvisioningStatus(ProvisioningDisplayStatus status);
    // 配网失败原因（来自 esp-webserver 的 connect 状态回调），屏幕上滚动显示
    void setProvisioningMessage(const String &message);
    bool isProvisioningMode() const;

    void setBrightness(uint8_t brightness);
    uint8_t getBrightness() const;

    void setPower(bool enabled);
    bool getPower() const;

    void nextApp();
    void previousApp();
    bool switchToApp(const String &name, bool fast = false);
    String getAppsJson() const;

    // 按键事件统一入口：通知 → 当前 app → 全局默认动作（切页/亮度/电源）
    void handleButton(ButtonEvent event);

    // 应用开关与排序。setAppOrder 是全量语义：
    // disabled 名单里没出现的 app 一律启用；整个调用要么全成要么不动。
    // 单个 app 的显示时长覆盖：0 = 恢复继承全局，否则 1000..60000ms
    AppManageResult setAppDurationMs(const String &appName, uint32_t durationMs);
    // 各 app 的个性化设置（颜色等）：app 自己声明支持的键并负责持久化
    String getAppSettingsJson(const String &appName, bool &found);
    bool patchAppSettings(const String &appName, const String &body, String &error, bool &found);
    // 全局文字颜色（app 未设置自己的颜色时回落到它）
    uint32_t getTextColor() const;
    bool setTextColor(uint32_t rgb);

    AppManageResult setAppEnabled(const String &appName, bool enabled);
    AppManageResult setAppOrder(const String &orderCsv, const String &disabledCsv, String &error);

    // 改某个 app 的图标绑定（空 iconName = 回到出厂默认）。目标图标必须真实存在：
    // /ICONS/<name>.nci 或内置图标，否则拒绝，避免存下一个永远解析不到的脏名字。
    AppIconResult setAppIcon(const String &appName, const String &iconName);

    // 图标被删除时调用：把绑定它的 app 退回默认，并清掉 NVS 里的脏绑定
    void releaseIcon(const String &iconName);

    // ---- 天气应用（数据来源：Open-Meteo 定时拉取 或 API 手动推送）----
    // setWeatherConfig 部分更新语义：lat/lon 传 NAN 表示不修改（改则必须成对），
    // autoUpdate <0 不修改，intervalMin <=0 不修改；返回 false = 参数越界或 NVS 写失败
    String getWeatherJson();
    bool setWeatherConfig(double lat, double lon, int8_t autoUpdate, int16_t intervalMin);
    // code 传 -1 表示未知；text 空串 = 用默认 "12C RAIN" 自动拼接；
    // windKmh/gustKmh/windDirDeg 传 NAN = 无该项
    void pushWeatherData(float tempC, int code, const String &text, float windKmh = NAN,
                         float gustKmh = NAN, float windDirDeg = NAN);
    // 立即触发一次拉取（绕过周期）；false = 没开自动更新或没配经纬度
    bool refreshWeather();
    // 按天气类型绑定图标（空 = 解绑回程序位图）。图标必须在库里真实存在。
    WeatherIconResult setWeatherIcon(const String &condition, const String &iconName);

    // ---- 风速应用（8 方位图标映射，所有单位通用）----
    // 按方位绑定图标（空 = 解绑回内置箭头）。图标必须在库里真实存在。
    WindIconResult setWindIcon(const String &direction, const String &iconName);
    // 8 方位绑定表回读，形如 {"N":null,"NE":"foo",...}
    String getWindIconsJson();

    // 系统状态覆盖层 / 全局 Toast 提示 (图层化合成)
    void showToast(const String &message, uint16_t durationMs = 1500, uint32_t color = 0x00FFAA);
    bool isToastActive() const;
    
    String getDisplayJson() const;
    // 实时画面预览：出帧序号 + 从只读快照生成帧 JSON。
    // layer = "output"（默认，分级后的输出帧，与物理屏同源）/ "content"（原始内容帧，调试用）。
    // seqOut 回填本次响应对应的帧序号，供 ETag / X-Frame-Seq 使用，保证头与 body 同源。
    uint32_t screenFrameSeq() const;
    String getScreenJson(const char *layer, uint32_t &seqOut) const;
    String getScreenJson() const; // 兼容包装：默认 output，丢弃 seqOut
    bool patchDisplay(const String &json, String &error);

    void flushSettings(bool force = true);
};

extern DisplayManager_ &DisplayManager;

#endif
