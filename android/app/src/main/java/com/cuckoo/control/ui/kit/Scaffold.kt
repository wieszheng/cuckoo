package com.cuckoo.control.ui.kit

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.navigationBarsPadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp

/**
 * 全屏页面骨架（对齐 prototype.html v0.4 的手机框结构）：
 *
 *  - 顶部工具行单独吃掉 statusBarsPadding()，Android 15 / targetSdk 35 强制
 *    edge-to-edge 后内容不会再被系统状态栏覆盖。
 *  - 内容区可垂直滚动，**视口底部必须先收掉悬浮层高度**，再套 verticalScroll：
 *    若把 padding(bottom) 写在 verticalScroll 之后，滚动内容会一直绘制到屏幕底，
 *    半透明的 SaveBar / Tab Bar 后面就会透出最后一张卡片的文字（真机截图实测 bug）。
 *  - SaveBar 绝对悬浮在内容之上（有 Tab Bar 时距底 84dp，无 Tab Bar 时贴底），
 *    悬浮层自身统一避开 navigationBars 手势区。
 */
@Composable
fun ScreenScaffold(
    header: @Composable () -> Unit,
    showTabs: Boolean = true,
    saveBar: (@Composable () -> Unit)? = null,
    content: @Composable ColumnScope.() -> Unit
) {
    val s = CuckooTheme.spacing
    val scroll = rememberScrollState()

    // 悬浮层顶边距屏幕底（navigationBars 之上）的保守估计：
    //   Tab Bar: bottom 20 + 高 56 = 76dp；SaveBar: bottom 84 + 高约 48 = 132dp
    // 各加一点余量，保证滚动内容完全不会进入半透明悬浮层的覆盖区域。
    val bottomReserve = when {
        showTabs && saveBar != null -> 152.dp
        showTabs -> 100.dp
        saveBar != null -> 84.dp
        else -> 20.dp
    }

    Box(Modifier.fillMaxSize()) {
        Column(Modifier.fillMaxSize()) {
            Box(
                Modifier
                    .fillMaxWidth()
                    .statusBarsPadding()
                    .padding(top = 2.dp)
            ) {
                header()
            }

            Column(
                Modifier
                    .weight(1f)
                    .navigationBarsPadding()
                    .padding(bottom = bottomReserve)
                    .verticalScroll(scroll)
                    .padding(horizontal = s.page)
                    .padding(top = 2.dp)
                    .padding(bottom = 12.dp),
                verticalArrangement = Arrangement.spacedBy(s.between)
            ) {
                content()
            }
        }

        if (saveBar != null) {
            Box(
                Modifier
                    .align(Alignment.BottomCenter)
                    .fillMaxWidth()
                    .navigationBarsPadding()
                    .padding(bottom = if (showTabs) 84.dp else 12.dp)
            ) {
                saveBar()
            }
        }
    }
}
