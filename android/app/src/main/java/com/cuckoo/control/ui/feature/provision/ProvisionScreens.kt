package com.cuckoo.control.ui.feature.provision

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.cuckoo.control.di.AppContainer
import com.cuckoo.control.ui.kit.CkInput
import com.cuckoo.control.ui.kit.CkText
import com.cuckoo.control.ui.kit.CuckooTheme
import com.cuckoo.control.ui.kit.GhostButton
import com.cuckoo.control.ui.kit.GlassCard
import com.cuckoo.control.ui.kit.KvRow
import com.cuckoo.control.ui.kit.MatrixPreview
import com.cuckoo.control.ui.kit.NoteLine
import com.cuckoo.control.ui.kit.Pill
import com.cuckoo.control.ui.kit.PrimaryButton
import com.cuckoo.control.ui.kit.RowItem
import com.cuckoo.control.ui.kit.ScreenScaffold
import com.cuckoo.control.ui.kit.StepProgress
import com.cuckoo.control.ui.kit.TonalButton
import com.cuckoo.control.ui.kit.ToolRow
import com.cuckoo.control.ui.kit.WarnBox
import com.cuckoo.control.util.DemoFrame

/** S01 设备发现 / 添加：空态给一句说明，不显示空白列表（prototype.html S01） */
@Composable
fun DiscoveryScreen(onBack: () -> Unit, onSettings: () -> Unit, onProvision: () -> Unit) {
    val c = CuckooTheme.colors
    ScreenScaffold(
        header = {
            ToolRow(
                deviceName = AppContainer.deviceStore.displayName,
                showBack = true,
                title = "设备发现",
                onSettings = onSettings,
                onBack = onBack
            )
        },
        showTabs = false
    ) {
        GlassCard("找到 1 台设备", "GET /capabilities") {
            RowItem("NeoClock_a1b2c3", "192.168.1.42 · 固件 0.1.0", divider = false) {
                Pill("在线", dot = true)
            }
            PrimaryButton("连接这台设备", modifier = Modifier.fillMaxWidth()) { onBack() }
        }

        GlassCard("添加其他设备", "") {
            CkText(
                "新设备通电后屏幕会滚动 SETUP 与热点信息。App 会自动申请连接该热点，并把网络请求绑定到它——因为这类 WiFi 没有互联网，系统默认会把流量切到蜂窝数据。",
                size = 11.sp,
                color = c.secondary
            )
            TonalButton("扫描附近设备热点", modifier = Modifier.fillMaxWidth()) { onProvision() }
            GhostButton("手动输入地址", modifier = Modifier.fillMaxWidth()) { }
        }

        NoteLine("权限：扫描 WiFi 在 Android 8~12 需要定位权限与定位开关；Android 13+ 使用附近设备（NEARBY_WIFI）权限。")
    }
}

private data class WizardStep(val title: String, val hint: String, val action: String)

private val wizardSteps = listOf(
    WizardStep(
        "把时钟通电",
        "屏幕滚动 SETUP 与热点信息时继续。App 需要位置 / 附近 WiFi 权限来扫描热点。",
        "继续"
    ),
    WizardStep(
        "连接设备热点",
        "找到 NeoClock_a1b2c3（信号 -42 dBm）。点击连接后 Android 10+ 会弹出系统确认框。",
        "连接并扫描 WiFi"
    ),
    WizardStep(
        "选择家庭 WiFi",
        "GET /scan 返回的列表；开放网络留空密码即可。",
        "保存并重启"
    ),
    WizardStep(
        "配置已保存，设备正在重启",
        "手机会自动回到原 WiFi。此阶段 AP 会消失，不要刷新状态；App 正按 3 秒间隔重新发现设备。",
        "（自动等待 60s）"
    ),
    WizardStep(
        "设备已重新上线",
        "hostname NeoClock_a1b2c3 · 新 IP 192.168.1.42 · 固件 0.1.0。凭据已写入 NVS，重启后生效。",
        "完成，进入总览"
    )
)

/**
 * W01~W05 配网向导（全屏独立流程，不显示 Tab Bar）。
 * W04 关键：固件约 1.5s 后重启、AP 消失，此时禁止轮询 /status，改为回到家庭 WiFi 后用 mDNS 重新发现。
 */
@Composable
fun ProvisionWizard(onBack: () -> Unit, onSettings: () -> Unit, onDone: () -> Unit) {
    val c = CuckooTheme.colors
    var step by remember { mutableStateOf(0) }
    var password by remember { mutableStateOf("") }
    val current = wizardSteps[step]

    ScreenScaffold(
        header = {
            ToolRow(
                deviceName = AppContainer.deviceStore.displayName,
                showBack = true,
                title = "配网向导",
                onSettings = onSettings,
                onBack = onBack
            )
        },
        showTabs = false
    ) {
        StepProgress(step)
        CkText(current.title, size = 20.sp, weight = FontWeight.SemiBold, color = c.label)
        CkText(current.hint, size = 12.5.sp, color = c.secondary)

        // 原型 .steps-img：104dp 高的玻璃容器，内嵌 SETUP 点阵帧
        Box(
            Modifier
                .fillMaxWidth()
                .height(104.dp)
                .clip(RoundedCornerShape(16.dp))
                .background(Color.White.copy(alpha = 0.62f))
                .border(1.dp, c.stroke, RoundedCornerShape(16.dp))
                .padding(8.dp),
            contentAlignment = Alignment.Center
        ) {
            Box(Modifier.width(236.dp)) {
                MatrixPreview(
                    pixels = DemoFrame.setup(),
                    power = true,
                    brightness = 64,
                    updatedAt = "SETUP · 演示帧"
                )
            }
        }

        if (step == 2) {
            val cardShape = RoundedCornerShape(16.dp)
            Box(
                Modifier
                    .fillMaxWidth()
                    .clip(cardShape)
                    .background(Color.White.copy(alpha = 0.48f))
                    .border(1.dp, c.separator, cardShape)
                    .padding(13.dp)
            ) {
                Column {
                    RowItem("HomeWiFi_5G", "-48 dBm · WPA2", divider = false) {
                        Pill("已选")
                    }
                    CkInput(password, { password = it }, "密码（开放网络留空）")
                }
            }
        }

        if (step == 4) {
            GlassCard("重连结果", "GET /api/v1/device") {
                KvRow("设备", "NeoClock_a1b2c3")
                KvRow("新 IP", "192.168.1.42")
            }
        }

        if (step == 3) {
            WarnBox("重启中不要轮询 /status：设备重启时 AP 会消失，轮询必然失败。若 60 秒后仍未发现，可重试、手动输入 IP，或看设备屏幕是否仍显示 SETUP（说明 WiFi 没连上，凭据不回滚）。")
        }

        Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            if (step in 1..2) {
                GhostButton("上一步", modifier = Modifier.weight(1f)) { step-- }
            }
            PrimaryButton(
                current.action,
                modifier = Modifier.weight(1f),
                enabled = step != 3
            ) {
                if (step == 4) onDone() else step++
            }
        }
        if (step == 3) {
            GhostButton("演示：模拟发现成功 →", modifier = Modifier.fillMaxWidth()) { step = 4 }
        }
    }
}
