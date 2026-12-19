package com.cuckoo.control.ui.feature.content

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.cuckoo.control.di.AppContainer
import com.cuckoo.control.ui.kit.CkInput
import com.cuckoo.control.ui.kit.CkText
import com.cuckoo.control.ui.kit.CuckooTheme
import com.cuckoo.control.ui.kit.GlassCard
import com.cuckoo.control.ui.kit.GhostButton
import com.cuckoo.control.ui.kit.IosSwitch
import com.cuckoo.control.ui.kit.KvRow
import com.cuckoo.control.ui.kit.MiniIconGrid
import com.cuckoo.control.ui.kit.NoteLine
import com.cuckoo.control.ui.kit.Pill
import com.cuckoo.control.ui.kit.PrimaryButton
import com.cuckoo.control.ui.kit.QueueItem
import com.cuckoo.control.ui.kit.RowItem
import com.cuckoo.control.ui.kit.ScreenScaffold
import com.cuckoo.control.ui.kit.SegmentedControl
import com.cuckoo.control.ui.kit.TextAction
import com.cuckoo.control.ui.kit.TonalButton
import com.cuckoo.control.ui.kit.ToolRow
import com.cuckoo.control.ui.kit.WarnBox

/** S06 / S07 / S08 合并为「内容」，顶部一个分段控件切换（prototype.html） */
@Composable
fun ContentScreen(onSettings: () -> Unit) {
    var segment by remember { mutableStateOf(0) }

    ScreenScaffold(
        header = {
            ToolRow(deviceName = AppContainer.deviceStore.displayName, onSettings = onSettings)
        },
        showTabs = true
    ) {
        SegmentedControl(listOf("通知", "图标", "天气"), segment) { segment = it }
        when (segment) {
            0 -> NotificationPane()
            1 -> IconPane()
            else -> WeatherPane()
        }
    }
}

/** S06 内容 · 通知 */
@Composable
private fun NotificationPane() {
    val c = CuckooTheme.colors
    var text by remember { mutableStateOf("今天有雨，记得带伞") }
    var name by remember { mutableStateOf("天气") }
    var duration by remember { mutableStateOf("5000") }
    var hold by remember { mutableStateOf(false) }
    var priority by remember { mutableStateOf(false) }

    GlassCard("发送通知", "POST /notifications") {
        CkInput(text, { text = it }, "滚动文字（1..160 字节）")
        Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            CkInput(name, { name = it }, "名称（同名去重更新）", modifier = Modifier.weight(1f))
            CkInput(
                duration, { duration = it }, "时长 ms",
                modifier = Modifier.weight(1f),
                keyboardType = KeyboardType.Number
            )
        }
        // 原型 .row：label + 开关 + label + 开关 同一行，不是两组上下堆叠
        Row(
            Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.spacedBy(8.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            CkText("常驻 hold", size = 11.5.sp, color = c.secondary)
            IosSwitch(hold) { hold = it }
            Column(Modifier.weight(1f)) {
                CkText("高优先级", size = 11.5.sp, color = c.secondary)
                CkText("打断非 hold 的当前通知", size = 9.5.sp, color = c.tertiary)
            }
            IosSwitch(priority) { priority = it }
        }
        PrimaryButton("发送通知", modifier = Modifier.fillMaxWidth()) { }
    }

    GlassCard("在播", "GET /notifications") {
        RowItem("今天有雨，记得带伞", "name: 天气 · normal · 5000 ms", divider = false) {
            TextAction("关闭") { }
        }
    }

    GlassCard("待播队列（2 / 6）", "GET /notifications") {
        QueueItem(1, "第二个", "已排队 1200 ms")
        QueueItem(2, "TIME UP", "hold · 已排队 3000 ms")
        GhostButton("清空队列") { }
    }
}

/** S07 内容 · 图标库 */
@Composable
private fun IconPane() {
    GlassCard("已上传（2）", "GET /icons → stored") {
        RowItem("fox_boot", "32×8 · 12 帧 · vartime · 80 ms", divider = false) {
            MiniIconGrid()
            TextAction("删除") { }
        }
        RowItem("rain_drop", "8×8 · 6 帧") {
            MiniIconGrid()
            TextAction("删除") { }
        }
    }

    GlassCard("内置（不可删）", "GET /icons → builtin") {
        RowItem("boot", "32×8 · 20 帧 · 开机动画", divider = false) {
            MiniIconGrid()
            Pill("内置")
        }
        RowItem("weather_rain 等 7 个", "天气类型默认图标") {
            MiniIconGrid()
            Pill("内置")
        }
    }

    WarnBox("上传名为 boot 的图标会替换开机动画；删除该文件即回到内置动画。上传前会二次确认。")
    PrimaryButton("上传 .nci 图标", modifier = Modifier.fillMaxWidth()) { }
    NoteLine("上传是 application/octet-stream 原始字节流，不是 multipart；名称 ≤31 字符，上限 32 KB。")
}

/** S08 内容 · 天气 */
@Composable
private fun WeatherPane() {
    val c = CuckooTheme.colors
    var lat by remember { mutableStateOf("39.9042") }
    var lon by remember { mutableStateOf("116.4074") }
    var temp by remember { mutableStateOf("") }
    var wmo by remember { mutableStateOf("") }
    var custom by remember { mutableStateOf("") }
    var auto by remember { mutableStateOf(true) }

    GlassCard("当前数据与诊断", "GET /apps/Weather") {
        KvRow("温度 / 状况", "12.4 ℃ · RAIN (61)")
        KvRow("风速 / 阵风 / 风向", "14.2 · 21.0 km/h · 225°")
        KvRow("来源 / 更新", "fetch · 125 秒前")
        KvRow("最近拉取", "成功", valueColor = c.green)
    }

    GlassCard("数据源配置", "PUT /apps/Weather/config") {
        Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            CkInput(lat, { lat = it }, "纬度 lat", modifier = Modifier.weight(1f))
            CkInput(lon, { lon = it }, "经度 lon", modifier = Modifier.weight(1f))
        }
        RowItem("自动拉取", "打开后立刻排一次拉取", divider = false) {
            IosSwitch(auto) { auto = it }
        }
        KvRow("周期 intervalMin", "10 分钟（1..180）")
        NoteLine("(0, 0) 会被固件视为「未配置」，不会发起拉取。")
    }

    GlassCard("手动推送", "PUT /apps/Weather/data") {
        Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            CkInput(temp, { temp = it }, "温度", modifier = Modifier.weight(1f))
            CkInput(wmo, { wmo = it }, "WMO 码", modifier = Modifier.weight(1f))
        }
        CkInput(custom, { custom = it }, "自定义文字（≤48 字节，会接管温度/状况）")
        Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            TonalButton("推送数据", modifier = Modifier.weight(1f)) { }
            GhostButton("立即刷新", modifier = Modifier.weight(1f)) { }
        }
    }
}
