package com.cuckoo.control.ui.feature.home

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.lifecycle.ViewModel
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import androidx.lifecycle.viewModelScope
import androidx.lifecycle.viewmodel.compose.viewModel
import com.cuckoo.control.di.AppContainer
import com.cuckoo.control.ui.kit.Chip
import com.cuckoo.control.ui.kit.CkText
import com.cuckoo.control.ui.kit.CuckooTheme
import com.cuckoo.control.ui.kit.GlassCard
import com.cuckoo.control.ui.kit.GlassSlider
import com.cuckoo.control.ui.kit.IosSwitch
import com.cuckoo.control.ui.kit.KvRow
import com.cuckoo.control.ui.kit.MatrixPreview
import com.cuckoo.control.ui.kit.NoteLine
import com.cuckoo.control.ui.kit.RowItem
import com.cuckoo.control.ui.kit.ScreenScaffold
import com.cuckoo.control.ui.kit.StatusBanner
import com.cuckoo.control.ui.kit.TonalButton
import com.cuckoo.control.ui.kit.ToolRow
import com.cuckoo.control.util.TimeAgo
import kotlinx.coroutines.Job
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.isActive
import kotlinx.coroutines.launch
import kotlinx.serialization.json.JsonElement
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.booleanOrNull
import kotlinx.serialization.json.intOrNull

private fun JsonElement?.asString(): String? =
    (this as? JsonPrimitive)?.content?.takeIf { it != "null" }

private fun JsonElement?.asInt(): Int? = (this as? JsonPrimitive)?.intOrNull
private fun JsonElement?.asBool(): Boolean? = (this as? JsonPrimitive)?.booleanOrNull

data class HomeUiState(
    val frame: IntArray = IntArray(256),
    val power: Boolean = true,
    val brightness: Int = 64,
    val currentApp: String = "Time",
    val transition: String = "slide",
    val version: String = "0.1.0",
    val ip: String = "—",
    val updatedAt: Long = System.currentTimeMillis(),
    val error: String? = null
)

class HomeViewModel : ViewModel() {
    private val repo = AppContainer.repository
    private val _ui = MutableStateFlow(HomeUiState())
    val ui: StateFlow<HomeUiState> = _ui.asStateFlow()
    private var pollJob: Job? = null

    /** 由页面 LaunchedEffect 启动 → 前台可见才轮询；页面隐藏立即 stop() */
    fun start() {
        load()
        pollJob?.cancel()
        pollJob = viewModelScope.launch {
            while (isActive) {
                delay(3000)
                refreshFrame()
            }
        }
    }

    fun stop() {
        pollJob?.cancel()
        pollJob = null
    }

    private fun load() {
        viewModelScope.launch {
            runCatching {
                val display = repo.display()
                val device = repo.device()
                val version = repo.version()
                _ui.value = _ui.value.copy(
                    power = display["power"].asBool() ?: true,
                    brightness = display["brightness"].asInt() ?: 64,
                    currentApp = display["currentApp"].asString() ?: "Time",
                    transition = display["transition"].asString() ?: "slide",
                    version = version["version"].asString() ?: "0.1.0",
                    ip = device["ip"].asString() ?: "—"
                )
            }.onFailure { _ui.value = _ui.value.copy(error = it.message) }
            refreshFrame()
        }
    }

    private suspend fun refreshFrame() {
        runCatching { repo.screen() }
            .onSuccess { frame ->
                _ui.value = _ui.value.copy(
                    frame = frame,
                    updatedAt = System.currentTimeMillis(),
                    error = null
                )
            }
            // 失败保留上一帧，只灰化时间戳，不清空预览
            .onFailure { _ui.value = _ui.value.copy(error = it.message) }
    }

    fun setBrightness(value: Int) {
        _ui.value = _ui.value.copy(brightness = value)
        // M1：滑杆停止 300ms 防抖 → repo.patchDisplay(dirty 字段) → 回读 GET /display → 刷新
    }

    fun togglePower(value: Boolean) {
        _ui.value = _ui.value.copy(power = value)
    }

    fun nextApp() {
        viewModelScope.launch { runCatching { repo.nextApp() }; load() }
    }

    fun previousApp() {
        viewModelScope.launch { runCatching { repo.previousApp() }; load() }
    }
}

/** S02 总览：点阵预览为视觉重心，电源 / 亮度 / 切页一屏可达（prototype.html S02） */
@Composable
fun HomeScreen(
    onSettings: () -> Unit,
    onDiscover: () -> Unit,
    onContent: () -> Unit,
    vm: HomeViewModel = viewModel()
) {
    val state by vm.ui.collectAsStateWithLifecycle()
    val c = CuckooTheme.colors

    LaunchedEffect(Unit) { vm.start() }
    DisposableEffect(Unit) { onDispose { vm.stop() } }

    ScreenScaffold(
        header = {
            ToolRow(
                deviceName = AppContainer.deviceStore.displayName,
                onSettings = onSettings
            )
        },
        showTabs = true
    ) {
        state.error?.let { StatusBanner(it, warning = true) }

        GlassCard("屏幕预览", "GET /display/screen") {
            MatrixPreview(
                pixels = state.frame,
                power = state.power,
                brightness = state.brightness,
                updatedAt = "${TimeAgo.format(System.currentTimeMillis() - state.updatedAt)} · 演示帧"
            )
        }

        GlassCard("快捷操作", "PATCH /display · POST /apps/*") {
            RowItem("电源", "关屏只是每帧清屏，HTTP 服务照常", divider = false) {
                IosSwitch(state.power) { vm.togglePower(it) }
            }
            Row(
                Modifier.fillMaxWidth(),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.SpaceBetween
            ) {
                CkText("亮度", size = 13.sp)
                CkText(
                    "${state.brightness} / 255",
                    size = 12.5.sp,
                    color = c.secondary,
                    family = FontFamily.Monospace
                )
            }
            GlassSlider(
                value = state.brightness.toFloat(),
                range = 0f..255f,
                onValueChange = { vm.setBrightness(it.toInt()) },
                onCommit = { }
            )
            Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                TonalButton("← 上一页", modifier = Modifier.weight(1f)) { vm.previousApp() }
                TonalButton("下一页 →", modifier = Modifier.weight(1f)) { vm.nextApp() }
            }
        }

        GlassCard("当前状态", "GET /display") {
            KvRow("当前应用", state.currentApp)
            KvRow("轮换间隔", "7000 ms")
            KvRow("实际亮度", state.brightness.toString())
            KvRow("过渡效果", "${state.transition} · 450 ms")
        }

        GlassCard("快捷通知", "POST /notifications") {
            Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(7.dp)) {
                Chip("🍚 该吃饭了") { }
                Chip("☔ 记得带伞") { }
                Chip("自定义…") { onContent() }
            }
        }

        NoteLine("固件没有事件推送：预览每 3 秒轮询一次，页面隐藏立即暂停；预览组件只保留最新一帧。")
    }
}
