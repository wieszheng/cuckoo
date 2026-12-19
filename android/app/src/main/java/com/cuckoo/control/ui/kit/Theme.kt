package com.cuckoo.control.ui.kit

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.staticCompositionLocalOf
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp

/** 避免 0xAARRGGBB 字面量在 Kotlin 里被推断为 Long 而与 Color(Int) 冲突 */
internal fun argb(hex: Long): Color = Color(
    red = ((hex shr 16) and 0xFF).toInt(),
    green = ((hex shr 8) and 0xFF).toInt(),
    blue = (hex and 0xFF).toInt(),
    alpha = ((hex shr 24) and 0xFF).toInt()
)

/** 设计稿 v0.4「晨光白」token（§2.2） */
data class CuckooColors(
    val accent: Color,
    val accentHi: Color,
    val green: Color,
    val orange: Color,
    val red: Color,
    val label: Color,
    val secondary: Color,
    val tertiary: Color,
    val glass: Color,
    val stroke: Color,
    val cardOutline: Color,
    val separator: Color,
    val matrixBg: Color
)

val DawnLight = CuckooColors(
    accent = argb(0xFF0A62E8),
    accentHi = argb(0xFF3D8BFF),
    green = argb(0xFF0E8A47),
    orange = argb(0xFFC26A00),
    red = argb(0xFFC0362C),
    label = argb(0xFF16202F),
    secondary = argb(0xFF4C5D72),
    tertiary = argb(0xFF60728A),
    // 边框与卡片底色一律用不透明实色：半透明 token 叠在渐变+光晕背景上，
    // 会让同一张卡在不同滚动位置呈现不同深浅（真机实测的「边框颜色不一致」）。
    // glass 固定后，卡片内部所有半透明白填充的显色也随之固定。
    glass = argb(0xFFFAFCFF),
    stroke = Color.White,
    cardOutline = argb(0xFFDCE5F0),
    separator = argb(0xFFE3E9F1),
    matrixBg = argb(0xFF050609)
)

val LocalCuckooColors = staticCompositionLocalOf { DawnLight }

/** 紧凑为密度下限；大字体 / 省电模式自动回退宽松档（设计稿 §8） */
data class Spacing(
    val page: Dp,
    val card: Dp,
    val between: Dp,
    val control: Dp,
    val row: Dp,
    val radius: Dp,
    val bottom: Dp
)

object CuckooSpacing {
    val Compact = Spacing(14.dp, 13.dp, 10.dp, 8.dp, 8.dp, 18.dp, 112.dp)
    val Relaxed = Spacing(16.dp, 16.dp, 14.dp, 11.dp, 11.dp, 20.dp, 122.dp)
}

val LocalSpacing = staticCompositionLocalOf { CuckooSpacing.Compact }

object CuckooTheme {
    val colors: CuckooColors
        @Composable get() = LocalCuckooColors.current
    val spacing: Spacing
        @Composable get() = LocalSpacing.current
}

@Composable
fun CuckooTheme(content: @Composable () -> Unit) {
    val relaxed = LocalConfiguration.current.fontScale >= 1.3f
    val spacing = if (relaxed) CuckooSpacing.Relaxed else CuckooSpacing.Compact
    CompositionLocalProvider(
        LocalCuckooColors provides DawnLight,
        LocalSpacing provides spacing
    ) {
        Box(Modifier.fillMaxSize()) {
            AuroraBackground()
            content()
        }
    }
}

/** 雾白渐变底 + 三处低饱和静止光晕；不进内容区、不做漂浮动画 */
@Composable
internal fun AuroraBackground() {
    Box(
        Modifier.fillMaxSize().background(
            Brush.verticalGradient(listOf(Color.White, argb(0xFFEDF3FB), argb(0xFFDCE8F6)))
        )
    )
    Box(
        Modifier.fillMaxSize().background(
            Brush.radialGradient(
                listOf(argb(0x9F8FC4FF), Color.Transparent),
                center = Offset(120f, 100f), radius = 780f
            )
        )
    )
    Box(
        Modifier.fillMaxSize().background(
            Brush.radialGradient(
                listOf(argb(0x75C3B2FF), Color.Transparent),
                center = Offset(900f, 520f), radius = 720f
            )
        )
    )
    Box(
        Modifier.fillMaxSize().background(
            Brush.radialGradient(
                listOf(argb(0x6B9FE3D6), Color.Transparent),
                center = Offset(450f, 1500f), radius = 700f
            )
        )
    )
}
