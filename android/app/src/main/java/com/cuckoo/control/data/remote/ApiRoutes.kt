package com.cuckoo.control.data.remote

/**
 * 契约路径常量：与 docs/API.md §2（32 条 /api/v1）及 §11（配网页路由）一一对应。
 * 32 条 = 下列路径按 GET/PUT/PATCH/POST/DELETE 组合，App 不臆造端点。
 */
object ApiRoutes {
    const val API_PREFIX = "/api/v1"
    const val AP_GATEWAY = "192.168.4.1"

    fun api(host: String, path: String): String = "http://$host$API_PREFIX$path"
    fun provision(host: String = AP_GATEWAY, path: String): String = "http://$host$path"
    fun ota(host: String): String = "http://$host/update"

    // 系统 / 设备
    const val VERSION = "/version"
    const val CAPABILITIES = "/capabilities"
    const val SYSTEM = "/system"
    const val DEVICE = "/device"

    // 显示
    const val DISPLAY = "/display"
    const val DISPLAY_SCREEN = "/display/screen"

    // 通知
    const val NOTIFICATIONS = "/notifications"
    const val NOTIFICATIONS_ACTIVE = "/notifications/active"
    const val NOTIFICATIONS_QUEUE = "/notifications/queue"

    // 应用
    const val APPS = "/apps"
    const val APPS_NEXT = "/apps/next"
    const val APPS_PREVIOUS = "/apps/previous"
    const val APPS_ACTIVE = "/apps/active"
    const val APPS_ORDER = "/apps/order"
    fun appIcon(name: String) = "/apps/$name/icon"
    fun appEnabled(name: String) = "/apps/$name/enabled"
    fun appDuration(name: String) = "/apps/$name/duration"
    fun appSettings(name: String) = "/apps/$name/settings"

    // 天气 / 风
    const val WEATHER = "/apps/Weather"
    const val WEATHER_CONFIG = "/apps/Weather/config"
    const val WEATHER_DATA = "/apps/Weather/data"
    const val WEATHER_ICONS = "/apps/Weather/icons"
    const val WEATHER_REFRESH = "/apps/Weather/refresh"
    const val WIND_ICONS = "/apps/Wind/icons"

    // 图标库
    const val ICONS = "/icons"
    fun icon(name: String) = "/icons/$name"

    // 配网页路由：非 /api/v1，不受 X-Auth-Token 保护（API.md §11）
    const val PROV_SCAN = "/scan"
    const val PROV_CONNECT = "/connect"
    const val PROV_STATUS = "/status"
    const val PROV_RESTART = "/restart"
    const val PROV_IPADDRESS = "/ipaddress"
}
