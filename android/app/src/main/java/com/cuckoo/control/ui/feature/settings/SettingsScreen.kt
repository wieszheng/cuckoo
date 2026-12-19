package com.cuckoo.control.ui.feature.settings

import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.sp
import com.cuckoo.control.di.AppContainer
import com.cuckoo.control.ui.kit.CkInput
import com.cuckoo.control.ui.kit.CkText
import com.cuckoo.control.ui.kit.CuckooTheme
import com.cuckoo.control.ui.kit.GlassCard
import com.cuckoo.control.ui.kit.IosSwitch
import com.cuckoo.control.ui.kit.KvRow
import com.cuckoo.control.ui.kit.RowItem
import com.cuckoo.control.ui.kit.ScreenScaffold
import com.cuckoo.control.ui.kit.TextAction
import com.cuckoo.control.ui.kit.ToolRow
import com.cuckoo.control.ui.kit.WarnBox

/** S09 设置：低频维护能力统一收进齿轮页（prototype.html S09） */
@Composable
fun SettingsScreen(
    onBack: () -> Unit,
    onSettings: () -> Unit,
    onDiscovery: () -> Unit,
    onProvision: () -> Unit
) {
    val c = CuckooTheme.colors
    var token by remember { mutableStateOf("") }
    var auth by remember { mutableStateOf(false) }
    var dark by remember { mutableStateOf(false) }

    ScreenScaffold(
        header = {
            ToolRow(
                deviceName = AppContainer.deviceStore.displayName,
                showBack = true,
                title = "设置",
                onSettings = onSettings,
                onBack = onBack
            )
        },
        showTabs = false
    ) {
        GlassCard("设备信息", "GET /device · /version") {
            KvRow("设备 ID", "NeoClock_a1b2c3")
            KvRow("IP / AP IP", "192.168.1.42 / 192.168.4.1")
            KvRow("信号 / 运行", "-58 dBm · 1h 00m")
            KvRow("剩余堆 / NTP", "180000 B · CST-8")
        }

        GlassCard("API 鉴权", "GET / PUT /system") {
            RowItem("开启鉴权", "开启后所有 /api/v1/* 需带令牌", divider = false) {
                IosSwitch(auth) { auth = it }
            }
            CkInput(token, { token = it }, "令牌（8..32 字符，不回显）")
            WarnBox("忘记令牌只能恢复出厂；App 不会回显已设置的令牌（apiTokenSet 只表示「设置过」）。")
        }

        GlassCard("维护", "") {
            RowItem("重新配网", "改 WiFi 凭据 = 设备重启", divider = false) {
                TextAction("开始") { onProvision() }
            }
            RowItem("重启设备", "走配网页路由，不受令牌保护") {
                TextAction("重启") { onDiscovery() }
            }
            RowItem("OTA 固件升级", "multipart · 成功后自动重启") {
                TextAction("升级") { }
            }
            RowItem("配置快照", "还原按 图标 → 绑定 → 轮换 → 设置 顺序") {
                TextAction("导出") { }
            }
        }

        GlassCard("外观与关于", "") {
            RowItem("深色外观", "本版亮色玻璃为默认，深色列入 P2", divider = false) {
                IosSwitch(dark) { dark = it }
            }
            KvRow("固件 / API 文档", "0.1.0 / 2026-12-05")
        }
    }
}
