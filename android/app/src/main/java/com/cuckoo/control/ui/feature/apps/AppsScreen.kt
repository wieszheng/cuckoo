package com.cuckoo.control.ui.feature.apps

import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.unit.sp
import com.cuckoo.control.di.AppContainer
import com.cuckoo.control.ui.kit.AppRow
import com.cuckoo.control.ui.kit.CkText
import com.cuckoo.control.ui.kit.CuckooTheme
import com.cuckoo.control.ui.kit.GlassCard
import com.cuckoo.control.ui.kit.MiniIconGrid
import com.cuckoo.control.ui.kit.NoteLine
import com.cuckoo.control.ui.kit.Pill
import com.cuckoo.control.ui.kit.RowItem
import com.cuckoo.control.ui.kit.SaveBar
import com.cuckoo.control.ui.kit.ScreenScaffold
import com.cuckoo.control.ui.kit.TextAction
import com.cuckoo.control.ui.kit.TonalButton
import com.cuckoo.control.ui.kit.ToolRow
import com.cuckoo.control.ui.kit.WarnBox

private data class AppEntry(
    val name: String,
    val desc: String,
    val duration: String,
    val enabled: Boolean,
    val current: Boolean
)

/** 原型 S04 的 7 个恒定轮换应用；Timer 为模态页不在此列表 */
private val demoApps = listOf(
    AppEntry("Time", "时钟 · 5 种格式", "跟随 7s", true, true),
    AppEntry("Date", "日期 + 星期条", "跟随 7s", true, false),
    AppEntry("Cuckoo", "全屏动画图标", "跟随 7s", true, false),
    AppEntry("Counter", "按键计数器", "跟随 7s", false, false),
    AppEntry("Weather", "天气图标 + 温度", "15 s", true, false),
    AppEntry("Countdown", "目标时刻倒计时", "跟随 7s", true, false),
    AppEntry("Wind", "风速 / 风向", "跟随 7s", true, false)
)

/** S04 应用列表：顺序与停用一次全量提交；客户端先拦「不能全禁」 */
@Composable
fun AppsScreen(onSettings: () -> Unit, onDetail: () -> Unit) {
    val enabled = remember { mutableStateListOf(true, true, true, false, true, true, true) }
    var dirty by remember { mutableStateOf(1) }

    ScreenScaffold(
        header = {
            ToolRow(deviceName = AppContainer.deviceStore.displayName, onSettings = onSettings)
        },
        showTabs = true,
        saveBar = {
            SaveBar(count = dirty, hint = "顺序与开关为一次全量提交", label = "保存顺序与开关") { dirty = 0 }
        }
    ) {
        GlassCard("轮换列表", "GET /apps") {
            demoApps.forEachIndexed { index, app ->
                AppRow(
                    name = app.name,
                    desc = app.desc,
                    duration = app.duration,
                    isCurrent = app.current,
                    enabled = enabled[index],
                    onToggle = { enabled[index] = it; dirty++ },
                    onDetail = onDetail
                )
            }
        }
        NoteLine("Timer 是长按 SELECT 进入的模态页，不参与轮播 / 排序 / 开关，因此不在此列表；仅颜色设置走 settings 通道。")
    }
}

/** S05 应用详情：按应用声明的键动态渲染，此处以 Weather 为例（prototype.html S05） */
@Composable
fun AppDetailScreen(onBack: () -> Unit, onSettings: () -> Unit) {
    val c = CuckooTheme.colors
    ScreenScaffold(
        header = {
            ToolRow(
                deviceName = AppContainer.deviceStore.displayName,
                showBack = true,
                title = "应用详情",
                onBack = onBack,
                onSettings = onSettings
            )
        },
        showTabs = false,
        saveBar = {
            SaveBar(count = 1, hint = "整体校验，失败整批不生效", label = "保存设置") { }
        }
    ) {
        GlassCard("Weather", "GET /apps/Weather") {
            RowItem("天气应用", "当前启用 · 图标 rain_drop", divider = false) {
                Pill("启用", dot = true)
            }
            TonalButton("立即显示") { }
        }

        GlassCard("逐应用设置", "PATCH /apps/Weather/settings") {
            RowItem("温度文字色", "null = 回到 #FFAA33", divider = false) {
                Pill("#FFAA33", background = c.orange, foreground = Color.White)
            }
            RowItem("状况文字色", "null = 按天气类型着色") {
                Pill("按类型")
            }
            NoteLine("本接口整体校验：任一键非法，本次所有改动都不生效（与 PATCH /display 不同）。")
        }

        GlassCard("按类型绑定图标", "PUT /apps/Weather/icons") {
            RowItem("rain", "7 种天气类型", divider = false) {
                MiniIconGrid()
                CkText("rain_drop", size = 12.sp, color = c.secondary)
            }
            RowItem("sun", "未绑定 → 使用内置位图") {
                MiniIconGrid()
                CkText("未绑定", size = 12.sp, color = c.secondary)
            }
            WarnBox("逐项应用、无事务：批量绑定时若某一项失败，前面已生效的不会回滚。")
        }

        NoteLine("Wind 专属：5 种单位（默认 ms）+ 8 方位图标映射表；Countdown 专属：日期时间选择器 + remainingSec。")
    }
}
