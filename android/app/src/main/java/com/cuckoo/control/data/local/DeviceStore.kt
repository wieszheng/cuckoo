package com.cuckoo.control.data.local

import android.content.Context

/**
 * 骨架用 SharedPreferences 缓存最近设备（稳定身份 = hostname，IP 只作加速）。
 * M1 按《04-技术实现方案.md》§5 换 Room：Device(hostname PK) / Snapshot / NotificationTemplate。
 */
class DeviceStore(context: Context) {
    private val prefs = context.getSharedPreferences("cuckoo_devices", Context.MODE_PRIVATE)

    var currentHost: String
        get() = prefs.getString("current_host", "") ?: ""
        set(value) = prefs.edit().putString("current_host", value).apply()

    var displayName: String
        get() = prefs.getString("display_name", "NeoClock_a1b2c3") ?: "NeoClock_a1b2c3"
        set(value) = prefs.edit().putString("display_name", value).apply()

    var lastSeenAt: Long
        get() = prefs.getLong("last_seen_at", 0L)
        set(value) = prefs.edit().putLong("last_seen_at", value).apply()

    fun forget() = prefs.edit().clear().apply()
}
