package com.cuckoo.control.ui.feature.display

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.unit.sp
import com.cuckoo.control.di.AppContainer
import com.cuckoo.control.ui.kit.CkSelect
import com.cuckoo.control.ui.kit.CkText
import com.cuckoo.control.ui.kit.CuckooTheme
import com.cuckoo.control.ui.kit.GlassCard
import com.cuckoo.control.ui.kit.GlassSlider
import com.cuckoo.control.ui.kit.IosSwitch
import com.cuckoo.control.ui.kit.KvRow
import com.cuckoo.control.ui.kit.Pill
import com.cuckoo.control.ui.kit.RowItem
import com.cuckoo.control.ui.kit.SaveBar
import com.cuckoo.control.ui.kit.ScreenScaffold
import com.cuckoo.control.ui.kit.ToolRow
import com.cuckoo.control.ui.kit.WarnBox

/**
 * S03 显示设置（prototype.html S03）：按 PATCH /display 增量语义分组，
 * 底部只在出现改动时浮出保存条，并诚实提示「逐项生效、无事务」。
 */
@Composable
fun DisplayScreen(onSettings: () -> Unit) {
    val c = CuckooTheme.colors
    var brightness by remember { mutableStateOf(64f) }
    var power by remember { mutableStateOf(true) }
    var nightMode by remember { mutableStateOf(true) }
    var autoBrightness by remember { mutableStateOf(false) }
    var timeFormat by remember { mutableStateOf("HH:mm") }
    var dateFormat by remember { mutableStateOf("MM-DD") }
    var transition by remember { mutableStateOf("slide") }
    var dirty by remember { mutableStateOf(2) }

    ScreenScaffold(
        header = {
            ToolRow(deviceName = AppContainer.deviceStore.displayName, onSettings = onSettings)
        },
        showTabs = true,
        saveBar = {
            SaveBar(count = dirty, hint = "2 项改动待保存 · 逐项生效") { dirty = 0 }
        }
    ) {
        GlassCard("亮度与电源", "PATCH /display") {
            Row(
                Modifier.fillMaxWidth(),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.SpaceBetween
            ) {
                CkText("用户亮度", size = 13.sp)
                CkText(
                    brightness.toInt().toString(),
                    size = 12.5.sp,
                    color = c.secondary,
                    family = FontFamily.Monospace
                )
            }
            GlassSlider(
                value = brightness,
                range = 0f..255f,
                onValueChange = { brightness = it; dirty++ },
                onCommit = { }
            )
            RowItem("面板电源", "false 时每帧清屏") {
                IosSwitch(power) { power = it; dirty++ }
            }
            KvRow("实际亮度 actualBrightness", "64（只读）")
        }

        GlassCard("时间与日期", "PATCH /display") {
            RowItem("时间格式", "7 种取值，24h / 12h 为别名", divider = false) {
                CkSelect(listOf("HH:mm", "HH:mm:ss", "h:mmA"), timeFormat) { timeFormat = it; dirty++ }
            }
            RowItem("日期格式") {
                CkSelect(listOf("MM-DD", "DD.MM", "MM/DD"), dateFormat) { dateFormat = it; dirty++ }
            }
            RowItem("星期条", "日期页底部 7 组灯珠") {
                IosSwitch(true) { dirty++ }
            }
            RowItem("全局文字色", "仅 Time / Countdown 跟随") {
                Pill("#FFFFFF", background = c.label, foreground = Color.White)
            }
        }

        GlassCard("轮换与过渡", "PATCH /display") {
            RowItem("过渡效果", "来自 capabilities.transitions，不写死", divider = false) {
                CkSelect(listOf("slide", "wave", "fade"), transition) { transition = it; dirty++ }
            }
            RowItem("过渡时长", "0 = 硬切") {
                CkText("450 ms", size = 12.5.sp, color = c.secondary)
            }
        }

        GlassCard("夜间调光", "PATCH /display") {
            RowItem("夜间模式", "时间未同步时不降亮", divider = false) {
                IosSwitch(nightMode) { nightMode = it; dirty++ }
            }
            KvRow("时段", "23:00 — 07:00（跨零点）")
            KvRow("夜间亮度", "8")
        }

        GlassCard("自动亮度与画质", "PATCH /display") {
            RowItem("自动亮度", "LDR → GPIO34", divider = false) {
                IosSwitch(autoBrightness) { autoBrightness = it; dirty++ }
            }
            KvRow("ldrRaw（只读）", "1200")
            KvRow("gamma / ldrGamma", "2.2 / 2.2")
        }

        WarnBox("修改逐项生效、无事务：若第 3 个字段校验失败，前两个已提交，不会回滚。批量修改请确认参数合法。")
    }
}
