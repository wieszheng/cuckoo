package com.cuckoo.control.ui.kit

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.detectHorizontalDragGestures
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.RowScope
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.aspectRatio
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.BasicText
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.shadow
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.TextUnit
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp

/** 不引入 Material 组件：用 foundation 的 BasicText 自建文字组件，主题完全自控 */
@Composable
fun CkText(
    text: String,
    modifier: Modifier = Modifier,
    size: TextUnit = 13.sp,
    color: Color? = null,
    weight: FontWeight = FontWeight.Normal,
    family: FontFamily = FontFamily.Default,
    align: TextAlign? = null,
    maxLines: Int = Int.MAX_VALUE
) {
    val resolved = color ?: CuckooTheme.colors.label
    // TextStyle 的主构造函数是 internal(spanStyle, paragraphStyle)，用 Default.copy 逐个覆盖
    val baseStyle = TextStyle.Default.copy(
        color = resolved,
        fontSize = size,
        fontWeight = weight,
        fontFamily = family
    )
    val style = if (align != null) baseStyle.copy(textAlign = align) else baseStyle
    BasicText(
        text = text,
        modifier = modifier,
        style = style,
        maxLines = maxLines
    )
}

/**
 * 玻璃分组卡：三层材质（光晕底 → 半透明白玻璃 → 1px 亮边 + 柔阴影）。
 * 真正的 backdrop-blur 需要 RenderEffect + 背景采样（M1 补）；骨架在 API<31 直接
 * 降级为不透明纯白卡 + 浅边，保证正文对比度 ≥4.5:1（设计稿 §8）。
 */
@Composable
fun GlassCard(
    title: String,
    endpoint: String,
    modifier: Modifier = Modifier,
    content: @Composable ColumnScope.() -> Unit
) {
    val c = CuckooTheme.colors
    val s = CuckooTheme.spacing
    val shape = RoundedCornerShape(s.radius)
    // 外层 1dp 固定实色轮廓：不依赖背景渐变/半透明阴影，所有卡片边框 100% 一致；
    // 内层保留原型白色亮边，形成「固定细线 + 白色高光」的玻璃边。
    Box(
        modifier
            .fillMaxWidth()
            .clip(shape)
            .background(c.cardOutline)
            .padding(1.dp)
    ) {
        Box(
            Modifier
                .clip(shape)
                .background(c.glass)
                .border(1.dp, c.stroke, shape)
                .padding(s.card)
        ) {
            Column(verticalArrangement = Arrangement.spacedBy(s.row)) {
                if (title.isNotEmpty() || endpoint.isNotEmpty()) {
                    Row(
                        Modifier.fillMaxWidth(),
                        horizontalArrangement = Arrangement.SpaceBetween,
                        verticalAlignment = Alignment.CenterVertically
                    ) {
                        CkText(title, size = 13.sp, weight = FontWeight.SemiBold, color = c.label)
                        if (endpoint.isNotEmpty()) EndpointChip(endpoint)
                    }
                }
                content()
            }
        }
    }
}

/** 原型 .ep：6px 圆角方块 + 等宽 10sp，不是胶囊 */
@Composable
fun EndpointChip(text: String) {
    val c = CuckooTheme.colors
    val shape = RoundedCornerShape(6.dp)
    Box(
        Modifier
            .clip(shape)
            .background(Color.White.copy(alpha = 0.48f))
            .border(1.dp, c.separator, shape)
            .padding(horizontal = 7.dp, vertical = 3.dp)
    ) {
        CkText(text, size = 10.sp, color = c.tertiary, family = FontFamily.Monospace)
    }
}

/**
 * 顶部工具行（原型 .navbar，修正设计稿的导航逻辑）：
 *  - 四个主 tab 页（总览 / 显示 / 应用 / 内容）是平级导航，左侧显示设备胶囊，
 *    不显示「返回」—— 主 tab 之间靠底部胶囊 Tab Bar 切换，返回按钮在语义上不成立。
 *  - 从主 tab 下钻的二级页（应用详情 / 设置 / 设备发现 / 配网向导）左侧显示
 *    蓝色「‹ 返回」+ 24sp 页标题。
 *  - 右侧齿轮在【所有页面】一致显示，不做隐藏处理；二级页的 onSettings 由
 *    CuckooRoot 统一注入有效回调，避免出现点了没反应的死按钮。
 */
@Composable
fun ToolRow(
    deviceName: String,
    showBack: Boolean = false,
    title: String = "",
    onSettings: () -> Unit = {},
    onBack: () -> Unit = {}
) {
    val c = CuckooTheme.colors
    Column(Modifier.fillMaxWidth().padding(horizontal = 16.dp, vertical = 2.dp)) {
        Row(
            Modifier.fillMaxWidth().height(30.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            if (showBack) {
                BackButton(onBack)
            } else {
                DeviceCapsule(deviceName)
            }
            Spacer(Modifier.weight(1f))
            GearButton(onSettings)
        }
        if (title.isNotEmpty()) {
            CkText(title, size = 24.sp, weight = FontWeight.Bold, color = c.label)
        }
    }
}

@Composable
private fun DeviceCapsule(name: String) {
    val c = CuckooTheme.colors
    Row(
        Modifier
            .clip(CircleShape)
            .background(c.glass)
            .border(1.dp, c.stroke, CircleShape)
            .padding(horizontal = 10.dp, vertical = 5.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(6.dp)
    ) {
        Canvas(Modifier.size(7.dp)) {
            drawCircle(c.green, size.minDimension / 2, center)
        }
        CkText(name, size = 11.5.sp, family = FontFamily.Monospace, color = c.label)
    }
}

@Composable
private fun BackButton(onClick: () -> Unit) {
    val c = CuckooTheme.colors
    Row(Modifier.clickable(onClick = onClick), verticalAlignment = Alignment.CenterVertically) {
        CkText("‹", size = 19.sp, color = c.accent)
        CkText(" 返回", size = 14.sp, color = c.accent)
    }
}

@Composable
private fun GearButton(onClick: () -> Unit) {
    val c = CuckooTheme.colors
    Box(
        Modifier
            .size(30.dp)
            .clip(CircleShape)
            .background(c.glass)
            .border(1.dp, c.stroke, CircleShape)
            .clickable(onClick = onClick),
        contentAlignment = Alignment.Center
    ) {
        // 原型 ICON.gear：中心圆孔 + 8 齿轮廓（stroke、无填充）。
        // 骨架阶段曾误画成「实心圆 + 圆环」的靶心，这里改回标准齿轮。
        Canvas(Modifier.size(16.dp)) {
            val s = size.minDimension
            val cx = center.x
            val cy = center.y
            val stroke = 1.6.dp.toPx()
            val inner = s * 0.27f
            val outer = s * 0.46f
            val teeth = 8
            val step = (2.0 * kotlin.math.PI / teeth).toFloat()

            fun point(angle: Float, radius: Float) = Offset(
                cx + kotlin.math.cos(angle) * radius,
                cy + kotlin.math.sin(angle) * radius
            )

            val gear = Path()
            for (i in 0 until teeth) {
                val a = i * step - (kotlin.math.PI / 2f).toFloat()
                val pts = listOf(
                    point(a, inner),
                    point(a + step * 0.20f, inner),
                    point(a + step * 0.30f, outer),
                    point(a + step * 0.70f, outer),
                    point(a + step * 0.80f, inner),
                    point(a + step, inner)
                )
                if (i == 0) gear.moveTo(pts[0].x, pts[0].y)
                for (j in 1 until pts.size) gear.lineTo(pts[j].x, pts[j].y)
            }
            gear.close()
            drawPath(gear, c.secondary, style = Stroke(width = stroke))
            drawCircle(c.secondary, s * 0.115f, center, style = Stroke(width = stroke))
        }
    }
}

/** iOS 开关：51×31 胶囊，开启绿 + 白 knob，点击整行也可切换 */
@Composable
fun IosSwitch(checked: Boolean, onCheckedChange: (Boolean) -> Unit) {
    val c = CuckooTheme.colors
    Box(
        Modifier
            .size(width = 51.dp, height = 31.dp)
            .clip(CircleShape)
            .background(if (checked) c.green else argb(0x29162444))
            .border(1.dp, if (checked) Color.Transparent else c.separator, CircleShape)
            .clickable { onCheckedChange(!checked) },
        contentAlignment = if (checked) Alignment.CenterEnd else Alignment.CenterStart
    ) {
        Box(
            Modifier
                .padding(2.dp)
                .size(27.dp)
                .shadow(2.dp, CircleShape)
                .clip(CircleShape)
                .background(Color.White)
        )
    }
}

/** 分段控件：浅灰底 + 纯白滑块，选中态不用主色填充（原型 .seg） */
@Composable
fun SegmentedControl(items: List<String>, selected: Int, onSelect: (Int) -> Unit) {
    val c = CuckooTheme.colors
    Row(
        Modifier
            .fillMaxWidth()
            .height(34.dp)
            .clip(RoundedCornerShape(11.dp))
            .background(argb(0x12162444))
            .border(1.dp, c.separator, RoundedCornerShape(11.dp))
            .padding(2.dp)
    ) {
        items.forEachIndexed { index, label ->
            val on = index == selected
            Box(
                Modifier
                    .weight(1f)
                    .fillMaxHeight()
                    .shadow(if (on) 3.dp else 0.dp, RoundedCornerShape(9.dp))
                    .clip(RoundedCornerShape(9.dp))
                    .background(if (on) Color.White else Color.Transparent)
                    .clickable { onSelect(index) },
                contentAlignment = Alignment.Center
            ) {
                CkText(
                    label,
                    size = 12.sp,
                    color = if (on) c.label else c.secondary,
                    weight = if (on) FontWeight.SemiBold else FontWeight.Normal
                )
            }
        }
    }
}

private fun fractionFromX(x: Float, width: Float): Float =
    if (width <= 0f) 0f else (x / width).coerceIn(0f, 1f)

private fun valueAt(fraction: Float, range: ClosedFloatingPointRange<Float>): Float =
    range.start + (range.endInclusive - range.start) * fraction

/** 5px 细轨 + 24px 白 thumb + 蓝色已填充段；拖动停止后由调用方防抖提交 */
@Composable
fun GlassSlider(
    value: Float,
    range: ClosedFloatingPointRange<Float> = 0f..255f,
    onValueChange: (Float) -> Unit,
    onCommit: (Float) -> Unit,
    modifier: Modifier = Modifier
) {
    val c = CuckooTheme.colors
    var local by remember(value) { mutableStateOf(value) }
    val fraction = ((local - range.start) / (range.endInclusive - range.start)).coerceIn(0f, 1f)

    Canvas(
        modifier
            .fillMaxWidth()
            .height(28.dp)
            .pointerInput(Unit) {
                detectHorizontalDragGestures(
                    onDragStart = { offset ->
                        local = valueAt(fractionFromX(offset.x, size.width.toFloat()), range)
                        onValueChange(local)
                    },
                    onDragEnd = { onCommit(local) },
                    onDragCancel = { onCommit(local) }
                ) { change, _ ->
                    local = valueAt(fractionFromX(change.position.x, size.width.toFloat()), range)
                    onValueChange(local)
                }
            }
            .pointerInput(Unit) {
                detectTapGestures { offset ->
                    local = valueAt(fractionFromX(offset.x, size.width.toFloat()), range)
                    onValueChange(local)
                    onCommit(local)
                }
            }
    ) {
        val w = size.width
        val cy = size.height / 2
        val thumbR = 12.dp.toPx()
        val trackH = 5.dp.toPx()
        val fx = (w * fraction).coerceIn(thumbR, w - thumbR)
        drawRoundRect(
            color = argb(0x29162444),
            topLeft = Offset(0f, cy - trackH / 2),
            size = Size(w, trackH),
            cornerRadius = CornerRadius(trackH / 2)
        )
        drawRoundRect(
            color = c.accent,
            topLeft = Offset(0f, cy - trackH / 2),
            size = Size(fx, trackH),
            cornerRadius = CornerRadius(trackH / 2)
        )
        drawCircle(Color.White, thumbR, Offset(fx, cy))
        drawCircle(
            argb(0x19162444), thumbR, Offset(fx, cy),
            style = Stroke(width = 1.dp.toPx())
        )
    }
}

/** 椭圆端头悬浮玻璃胶囊 Tab Bar：选中项是蓝色玻璃高亮块（原型 .tabbar） */
@Composable
fun CapsuleTabBar(selected: Int, onSelect: (Int) -> Unit) {
    val c = CuckooTheme.colors
    val labels = listOf("总览", "显示", "应用", "内容")
    Row(
        Modifier
            .fillMaxWidth()
            .height(56.dp)
            .shadow(
                elevation = 10.dp,
                shape = CircleShape,
                ambientColor = argb(0x141B345C),
                spotColor = argb(0x141B345C)
            )
            .clip(CircleShape)
            .background(c.glass)
            .border(1.dp, c.stroke, CircleShape)
            .padding(horizontal = 6.dp),
        verticalAlignment = Alignment.CenterVertically
    ) {
        labels.forEachIndexed { index, label ->
            val on = index == selected
            Box(
                Modifier
                    .weight(1f)
                    .fillMaxHeight()
                    .padding(vertical = 6.dp)
                    .clip(CircleShape)
                    .background(if (on) c.accent else Color.Transparent)
                    .clickable { onSelect(index) },
                contentAlignment = Alignment.Center
            ) {
                Row(
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(5.dp)
                ) {
                    TabIcon(index, if (on) Color.White else c.tertiary)
                    CkText(label, size = 11.sp, color = if (on) Color.White else c.tertiary)
                }
            }
        }
    }
}

@Composable
private fun TabIcon(index: Int, tint: Color) {
    Canvas(Modifier.size(16.dp)) {
        val s = size.minDimension
        when (index) {
            0 -> {
                drawCircle(tint, s * 0.40f, center, style = Stroke(width = 1.8.dp.toPx()))
                drawLine(tint, center, Offset(center.x, center.y - s * 0.26f), 1.8.dp.toPx())
                drawLine(tint, center, Offset(center.x + s * 0.20f, center.y + s * 0.08f), 1.8.dp.toPx())
            }
            1 -> {
                drawCircle(tint, s * 0.22f, center, style = Stroke(width = 1.8.dp.toPx()))
                for (i in 0 until 8) {
                    val a = i * 3.1415926f / 4f
                    val r0 = s * 0.32f
                    val r1 = s * 0.46f
                    drawLine(
                        tint,
                        Offset(center.x + kotlin.math.cos(a) * r0, center.y + kotlin.math.sin(a) * r0),
                        Offset(center.x + kotlin.math.cos(a) * r1, center.y + kotlin.math.sin(a) * r1),
                        1.6.dp.toPx()
                    )
                }
            }
            2 -> {
                drawRect(tint, Offset(0f, 0f), Size(s * 0.42f, s * 0.42f))
                drawRect(tint, Offset(s * 0.58f, 0f), Size(s * 0.42f, s * 0.42f))
                drawRect(tint, Offset(0f, s * 0.58f), Size(s * 0.42f, s * 0.42f))
                drawRect(tint, Offset(s * 0.58f, s * 0.58f), Size(s * 0.42f, s * 0.42f))
            }
            else -> {
                drawRoundRect(
                    tint,
                    topLeft = Offset(0f, s * 0.18f),
                    size = Size(s * 0.86f, s * 0.62f),
                    cornerRadius = CornerRadius(s * 0.20f),
                    style = Stroke(width = 1.8.dp.toPx())
                )
                drawLine(tint, Offset(s * 0.18f, s * 0.82f), Offset(s * 0.34f, s * 0.98f), 1.8.dp.toPx())
            }
        }
    }
}

/**
 * 点阵预览（原型 .matrix-wrap）：深色渐变外框 + 纯黑 #050609 画布。
 * 亮度按原型 alpha = max(.14, brightness/110) 衰减像素；power=false 只留黑屏。
 */
@Composable
fun MatrixPreview(
    pixels: IntArray,
    power: Boolean,
    brightness: Int = 64,
    updatedAt: String,
    modifier: Modifier = Modifier
) {
    val c = CuckooTheme.colors
    Column(modifier.fillMaxWidth()) {
        Box(
            Modifier
                .fillMaxWidth()
                .aspectRatio(4f)
                .clip(RoundedCornerShape(14.dp))
                .background(Brush.verticalGradient(listOf(argb(0xFF160D09), c.matrixBg)))
                .border(1.dp, argb(0x38162444), RoundedCornerShape(14.dp))
                .padding(8.dp)
        ) {
            Canvas(Modifier.fillMaxSize()) {
                if (!power) return@Canvas
                val alpha = (brightness / 110f).coerceAtLeast(0.14f)
                val cell = size.width / 32f
                val gap = 1.dp.toPx()
                for (y in 0 until 8) {
                    for (x in 0 until 32) {
                        val rgb = pixels.getOrElse(y * 32 + x) { 0 }
                        if (rgb == 0) continue
                        val argbInt = (0xFF000000).toInt() or (rgb and 0xFFFFFF)
                        drawRoundRect(
                            color = Color(argbInt).copy(alpha = alpha),
                            topLeft = Offset(x * cell + gap / 2, y * cell + gap / 2),
                            size = Size(cell - gap, cell - gap),
                            cornerRadius = CornerRadius(1.5.dp.toPx())
                        )
                    }
                }
            }
            if (!power) {
                CkText("屏幕已关闭", Modifier.align(Alignment.Center), size = 12.sp, color = Color.White)
            }
        }
        Spacer(Modifier.height(10.dp))
        MatrixFoot(updatedAt)
    }
}

/** 原型 .matrix-foot：更新时间 + 32 × 8 标签 */
@Composable
fun MatrixFoot(updatedAt: String) {
    Row(
        Modifier.fillMaxWidth(),
        horizontalArrangement = Arrangement.SpaceBetween,
        verticalAlignment = Alignment.CenterVertically
    ) {
        CkText(updatedAt, size = 11.sp, color = CuckooTheme.colors.tertiary)
        Pill("32 × 8")
    }
}

/** dirty 时浮出：原型 .savebar 为整条白玻璃横条（hint + 主按钮），由 Scaffold 绝对定位 */
@Composable
fun SaveBar(count: Int, hint: String, label: String = "保存", onSave: () -> Unit) {
    if (count <= 0) return
    val c = CuckooTheme.colors
    Column(Modifier.fillMaxWidth()) {
        Box(Modifier.fillMaxWidth().height(1.dp).background(c.separator))
        Row(
            Modifier
                .fillMaxWidth()
                .background(c.glass)
                .padding(horizontal = 14.dp, vertical = 10.dp),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(10.dp)
        ) {
            CkText(hint, size = 11.sp, color = c.secondary, modifier = Modifier.weight(1f))
            PrimaryButton(label, onClick = onSave)
        }
    }
}

@Composable
fun StatusBanner(text: String, warning: Boolean = false) {
    val c = CuckooTheme.colors
    Box(
        Modifier
            .fillMaxWidth()
            .clip(RoundedCornerShape(12.dp))
            .background(c.glass)
            .border(1.dp, c.stroke, RoundedCornerShape(12.dp))
            .padding(10.dp)
    ) {
        CkText(text, size = 12.sp, color = if (warning) c.orange else c.secondary)
    }
}

/** 原型 .row：左侧 label（13.5sp 主 + 11sp 说明），右侧控件，行间 1px 分隔线 */
@Composable
fun RowItem(
    name: String,
    desc: String? = null,
    divider: Boolean = true,
    right: @Composable RowScope.() -> Unit
) {
    val c = CuckooTheme.colors
    Column(Modifier.fillMaxWidth()) {
        if (divider) {
            Box(Modifier.fillMaxWidth().height(1.dp).background(c.separator))
        }
        Row(
            Modifier.fillMaxWidth().padding(vertical = 8.dp),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(10.dp)
        ) {
            Column(Modifier.weight(1f)) {
                CkText(name, size = 13.5.sp)
                if (!desc.isNullOrEmpty()) {
                    CkText(desc, size = 11.sp, color = c.secondary)
                }
            }
            right()
        }
    }
}

/** 原型 .kv：左右对齐的键值行 */
@Composable
fun KvRow(label: String, value: String, valueColor: Color? = null) {
    val c = CuckooTheme.colors
    Row(
        Modifier.fillMaxWidth().padding(vertical = 6.dp),
        horizontalArrangement = Arrangement.SpaceBetween,
        verticalAlignment = Alignment.CenterVertically
    ) {
        CkText(label, size = 12.sp, color = c.secondary)
        CkText(value, size = 12.sp, color = valueColor ?: c.label, family = FontFamily.Monospace)
    }
}

/** 兼容旧调用名 */
@Composable
fun InfoRow(label: String, value: String) = KvRow(label, value)

/** 原型 .note-line：灰底说明条 */
@Composable
fun NoteLine(text: String) {
    val c = CuckooTheme.colors
    val shape = RoundedCornerShape(11.dp)
    Box(
        Modifier
            .fillMaxWidth()
            .clip(shape)
            .background(Color.White.copy(alpha = 0.48f))
            .border(1.dp, c.separator, shape)
            .padding(horizontal = 10.dp, vertical = 8.dp)
    ) {
        CkText(text, size = 10.5.sp, color = c.secondary)
    }
}

/** 原型 .warnbox：橙色警示条 */
@Composable
fun WarnBox(text: String) {
    val shape = RoundedCornerShape(12.dp)
    Box(
        Modifier
            .fillMaxWidth()
            .clip(shape)
            .background(argb(0xFFFFF7EA))
            .border(1.dp, argb(0xFFE8C69A), shape)
            .padding(horizontal = 10.dp, vertical = 9.dp)
    ) {
        CkText(text, size = 11.sp, color = argb(0xFF8F5000))
    }
}

/** 原型 .btn.primary */
@Composable
fun PrimaryButton(
    text: String,
    modifier: Modifier = Modifier,
    enabled: Boolean = true,
    onClick: () -> Unit
) {
    val c = CuckooTheme.colors
    Box(
        modifier
            .clip(RoundedCornerShape(14.dp))
            .background(if (enabled) c.accent else c.accent.copy(alpha = 0.4f))
            .clickable(enabled = enabled, onClick = onClick)
            .padding(horizontal = 14.dp, vertical = 10.dp),
        contentAlignment = Alignment.Center
    ) {
        CkText(text, size = 13.5.sp, color = Color.White, weight = FontWeight.SemiBold)
    }
}

/** 原型 .btn.tonal：白玻璃 + 蓝字 */
@Composable
fun TonalButton(text: String, modifier: Modifier = Modifier, onClick: () -> Unit) {
    val c = CuckooTheme.colors
    Box(
        modifier
            .clip(RoundedCornerShape(14.dp))
            .background(Color.White.copy(alpha = 0.82f))
            .border(1.dp, argb(0xFFD2E1FA), RoundedCornerShape(14.dp))
            .clickable(onClick = onClick)
            .padding(horizontal = 14.dp, vertical = 10.dp),
        contentAlignment = Alignment.Center
    ) {
        CkText(text, size = 13.5.sp, color = c.accent, weight = FontWeight.SemiBold)
    }
}

/** 原型 .btn.ghost */
@Composable
fun GhostButton(text: String, modifier: Modifier = Modifier, onClick: () -> Unit) {
    Box(
        modifier
            .clip(RoundedCornerShape(14.dp))
            .clickable(onClick = onClick)
            .padding(horizontal = 14.dp, vertical = 10.dp),
        contentAlignment = Alignment.Center
    ) {
        CkText(text, size = 13.5.sp, color = CuckooTheme.colors.secondary, weight = FontWeight.SemiBold)
    }
}

/** 原型 .pill：浅灰胶囊标签，可带绿点；也用于颜色徽标 */
@Composable
fun Pill(
    text: String,
    dot: Boolean = false,
    background: Color? = null,
    foreground: Color? = null
) {
    val c = CuckooTheme.colors
    Row(
        Modifier
            .clip(CircleShape)
            .background(background ?: Color.White.copy(alpha = 0.48f))
            .border(1.dp, c.separator, CircleShape)
            .padding(horizontal = 9.dp, vertical = 4.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(5.dp)
    ) {
        if (dot) {
            Canvas(Modifier.size(7.dp)) { drawCircle(c.green, size.minDimension / 2, center) }
        }
        CkText(text, size = 11.sp, color = foreground ?: c.secondary)
    }
}

/** 原型 .chip：可点击的圆角标签 */
@Composable
fun Chip(text: String, selected: Boolean = false, onClick: () -> Unit) {
    val c = CuckooTheme.colors
    Box(
        Modifier
            .clip(CircleShape)
            .background(if (selected) c.accent else Color.White.copy(alpha = 0.62f))
            .border(1.dp, if (selected) Color.Transparent else c.separator, CircleShape)
            .clickable(onClick = onClick)
            .padding(horizontal = 11.dp, vertical = 7.dp)
    ) {
        CkText(text, size = 12.sp, color = if (selected) Color.White else c.secondary)
    }
}

/** 原型 .txt 输入框 */
@Composable
fun CkInput(
    value: String,
    onValueChange: (String) -> Unit,
    placeholder: String,
    modifier: Modifier = Modifier,
    keyboardType: KeyboardType = KeyboardType.Text
) {
    val c = CuckooTheme.colors
    val shape = RoundedCornerShape(11.dp)
    BasicTextField(
        value = value,
        onValueChange = onValueChange,
        modifier = modifier
            .fillMaxWidth()
            .clip(shape)
            .background(Color.White.copy(alpha = 0.48f))
            .border(1.dp, c.separator, shape)
            .padding(horizontal = 11.dp, vertical = 9.dp),
        textStyle = TextStyle(fontSize = 13.sp, color = c.label),
        singleLine = true,
        keyboardOptions = KeyboardOptions(keyboardType = keyboardType),
        decorationBox = { inner ->
            Box(contentAlignment = Alignment.CenterStart) {
                if (value.isEmpty()) CkText(placeholder, size = 13.sp, color = c.tertiary)
                inner()
            }
        }
    )
}

/**
 * 原型 .sel 下拉：骨架阶段以「点击循环切换」模拟，M1 接 capabilities 枚举后改为真实列表。
 */
@Composable
fun CkSelect(options: List<String>, selected: String, onSelect: (String) -> Unit) {
    val c = CuckooTheme.colors
    val shape = RoundedCornerShape(11.dp)
    Row(
        Modifier
            .width(118.dp)
            .clip(shape)
            .background(Color.White.copy(alpha = 0.48f))
            .border(1.dp, c.separator, shape)
            .clickable {
                val i = options.indexOf(selected)
                onSelect(options[(i + 1 + options.size) % options.size])
            }
            .padding(horizontal = 11.dp, vertical = 8.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.SpaceBetween
    ) {
        CkText(selected, size = 12.5.sp)
        CkText("⌄", size = 12.sp, color = c.tertiary)
    }
}

/** 原型 .step：5 段进度条 */
@Composable
fun StepProgress(current: Int, total: Int = 5) {
    val c = CuckooTheme.colors
    Row(horizontalArrangement = Arrangement.spacedBy(6.dp), modifier = Modifier.fillMaxWidth()) {
        repeat(total) { i ->
            Box(
                Modifier
                    .weight(1f)
                    .height(4.dp)
                    .clip(CircleShape)
                    .background(if (i <= current) c.accent else argb(0x1E102444))
            )
        }
    }
}

/** 原型 .mini-grid：8×8 深色小图标预览 */
@Composable
fun MiniIconGrid() {
    val bright = listOf(6, 7, 14, 15, 22, 23, 30, 31, 38, 39)
    Canvas(Modifier.size(38.dp)) {
        val cell = size.width / 8f
        drawRoundRect(argb(0xFF160E0A), cornerRadius = CornerRadius(6.dp.toPx()))
        for (i in 0 until 64) {
            val x = i % 8
            val y = i / 8
            val color = when {
                i in bright -> argb(0xFFFFB000)
                i % 9 == 0 -> argb(0xFFFFC46B)
                else -> Color.White.copy(alpha = 0.055f)
            }
            drawRect(
                color,
                Offset(x * cell + 1f, y * cell + 1f),
                Size(cell - 2f, cell - 2f)
            )
        }
    }
}

/** 原型 .app-row：当前项蓝条 + 拖拽把手 + 名称/描述 + 开关 + 详情 */
@Composable
fun AppRow(
    name: String,
    desc: String,
    duration: String,
    isCurrent: Boolean,
    enabled: Boolean,
    onToggle: (Boolean) -> Unit,
    onDetail: () -> Unit
) {
    val c = CuckooTheme.colors
    Row(
        Modifier.fillMaxWidth().padding(vertical = 9.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(8.dp)
    ) {
        Box(
            Modifier
                .width(3.dp)
                .height(30.dp)
                .clip(RoundedCornerShape(3.dp))
                .background(if (isCurrent) c.accent else Color.Transparent)
        )
        CkText("⠿", size = 14.sp, color = c.tertiary)
        Column(Modifier.weight(1f)) {
            CkText(name, size = 13.5.sp, weight = FontWeight.SemiBold)
            CkText("$desc · $duration", size = 10.5.sp, color = c.secondary)
        }
        IosSwitch(enabled, onToggle)
        Box(
            Modifier
                .clip(RoundedCornerShape(10.dp))
                .clickable(onClick = onDetail)
                .padding(horizontal = 8.dp, vertical = 6.dp)
        ) {
            CkText("详情", size = 11.sp, color = c.secondary)
        }
    }
}

/** 原型 .queue-item：编号方块 + 标题/说明 */
@Composable
fun QueueItem(index: Int, title: String, subtitle: String) {
    val c = CuckooTheme.colors
    Row(
        Modifier.fillMaxWidth().padding(vertical = 8.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(9.dp)
    ) {
        Box(
            Modifier
                .size(21.dp)
                .clip(RoundedCornerShape(7.dp))
                .background(Color.White.copy(alpha = 0.48f)),
            contentAlignment = Alignment.Center
        ) {
            CkText(index.toString(), size = 10.sp, color = c.secondary)
        }
        Column(Modifier.weight(1f)) {
            CkText(title, size = 12.sp, weight = FontWeight.SemiBold)
            CkText(subtitle, size = 11.sp, color = c.secondary)
        }
    }
}

/** 次级文字按钮，保留兼容旧调用 */
@Composable
fun TextAction(text: String, modifier: Modifier = Modifier, onClick: () -> Unit) {
    val c = CuckooTheme.colors
    Box(
        modifier
            .clip(RoundedCornerShape(10.dp))
            .background(Color.White.copy(alpha = 0.60f))
            .border(1.dp, c.separator, RoundedCornerShape(10.dp))
            .clickable(onClick = onClick)
            .padding(horizontal = 12.dp, vertical = 8.dp)
    ) {
        CkText(text, size = 12.sp, color = c.accent)
    }
}
