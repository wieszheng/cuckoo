package com.cuckoo.control.util

import kotlinx.serialization.json.Json
import kotlinx.serialization.json.jsonObject
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

/** 骨架演示态：不连真设备也能看到晨光白界面与走字点阵。M1 关闭 DEMO_MODE 即走真实 /api/v1 */
object DemoData {
    private fun obj(raw: String) = Json.parseToJsonElement(raw).jsonObject

    val capabilities = obj(
        """{"version":"0.1.0","width":32,"height":8,"icons":{"maxBytes":32768,"maxNameLength":31,"formats":["nci2-rgb565","nci2-rgb565-vartime"]},"transitions":["random","slide","dim","zoom","rotate","pixelate","curtain","ripple","blink","reload","fade","cover","uncover","split","blinds","blocks","flash","diamond","wave","rain","melt","interlace","none"],"auth":{"apiAuthEnabled":false,"apiTokenSet":false,"authHeader":"X-Auth-Token"}}"""
    )

    val system = obj("""{"apiAuthEnabled":false,"apiTokenSet":false,"authHeader":"X-Auth-Token"}""")

    val version = obj("""{"version":"0.1.0"}""")

    val device = obj(
        """{"id":"NeoClock_a1b2c3","hostname":"NeoClock_a1b2c3","ip":"192.168.1.42","apIp":"192.168.4.1","wifiConnected":true,"rssi":-58,"uptimeMs":3600000,"freeHeap":180000,"ntpTz":"CST-8","ntpServer":"ntp.aliyun.com"}"""
    )

    val display = obj(
        """{"width":32,"height":8,"brightness":64,"actualBrightness":64,"power":true,"currentApp":"Time","appDurationMs":7000,"transition":"slide","transitionDirection":"normal","transitionDurationMs":450,"timeFormat":"HH:mm","dateFormat":"MM-DD","showWeekday":true,"textColor":"#FFFFFF","nightMode":false,"nightBrightness":8,"nightStartHour":23,"nightEndHour":7,"gamma":2.2,"autoBrightness":false,"ldrRaw":1200}"""
    )

    val apps = obj(
        """{"apps":[{"name":"Time","enabled":true,"durationMs":null,"icon":null,"defaultIcon":"time"},{"name":"Date","enabled":true,"durationMs":null,"icon":null,"defaultIcon":"date"},{"name":"Cuckoo","enabled":true,"durationMs":null,"icon":null,"defaultIcon":"cuckoo"},{"name":"Counter","enabled":true,"durationMs":null,"icon":null,"defaultIcon":"counter"},{"name":"Weather","enabled":true,"durationMs":15000,"icon":null,"defaultIcon":"weather"},{"name":"Countdown","enabled":false,"durationMs":null,"icon":null,"defaultIcon":"countdown"},{"name":"Wind","enabled":true,"durationMs":null,"icon":null,"defaultIcon":"wind"}]}"""
    )

    val notifications = obj("""{"active":false,"queuedCount":0,"queue":[]}""")

    val icons = obj("""{"builtin":["boot","cuckoo","time","date","weather","wind"],"stored":[]}""")

    val weather = obj(
        """{"source":"open-meteo","updatedAgoSec":42,"lastFetchOk":true,"lastError":"","temp":23.5,"code":1,"text":"晴","windSpeed":3.2,"lat":35.4,"lon":119.5,"autoUpdate":true,"intervalMin":30}"""
    )
}

/**
 * 32×8 演示帧：逐像素对齐 prototype.html 的 drawMatrix ——
 * 左侧 8×8 太阳图标（琥珀）、右侧 24px 时间居中（白色 + 冒号呼吸）、底行 7 组星期条。
 */
object DemoFrame {
    private val glyphs: Map<Char, IntArray> = mapOf(
        '0' to intArrayOf(0b111, 0b101, 0b101, 0b101, 0b111),
        '1' to intArrayOf(0b010, 0b110, 0b010, 0b010, 0b111),
        '2' to intArrayOf(0b111, 0b001, 0b111, 0b100, 0b111),
        '3' to intArrayOf(0b111, 0b001, 0b111, 0b001, 0b111),
        '4' to intArrayOf(0b101, 0b101, 0b111, 0b001, 0b001),
        '5' to intArrayOf(0b111, 0b100, 0b111, 0b001, 0b111),
        '6' to intArrayOf(0b111, 0b100, 0b111, 0b101, 0b111),
        '7' to intArrayOf(0b111, 0b001, 0b001, 0b001, 0b001),
        '8' to intArrayOf(0b111, 0b101, 0b111, 0b101, 0b111),
        '9' to intArrayOf(0b111, 0b101, 0b111, 0b001, 0b111),
        ':' to intArrayOf(0b000, 0b010, 0b000, 0b010, 0b000)
    )

    private val sun = arrayOf(
        "00111000", "01000100", "10000010", "10000001",
        "10000001", "01000110", "00111000", "00000000"
    )

    /** 配网向导 W01~W05 的点阵：屏幕滚动 SETUP */
    fun setup(): IntArray {
        val frame = IntArray(32 * 8)
        val letters = mapOf(
            'S' to intArrayOf(0b111, 0b100, 0b111, 0b001, 0b111),
            'E' to intArrayOf(0b111, 0b100, 0b110, 0b100, 0b111),
            'T' to intArrayOf(0b111, 0b010, 0b010, 0b010, 0b010),
            'U' to intArrayOf(0b101, 0b101, 0b101, 0b101, 0b111),
            'P' to intArrayOf(0b111, 0b101, 0b111, 0b100, 0b100)
        )
        var x = 5
        for (ch in "SETUP") {
            val glyph = letters[ch] ?: continue
            for (row in 0 until 5) {
                for (col in 0 until 3) {
                    if ((glyph[row] shr (2 - col)) and 1 == 1) {
                        val px = x + col
                        val py = row + 2
                        if (px in 0 until 32 && py in 0 until 8) frame[py * 32 + px] = 0xFFB000
                    }
                }
            }
            x += 4
        }
        return frame
    }

    fun current(): IntArray {
        val frame = IntArray(32 * 8)
        val amber = 0xFFB000
        // 左侧 8×8 太阳图标
        sun.forEachIndexed { y, row ->
            row.forEachIndexed { x, v -> if (v == '1') frame[y * 32 + x] = amber }
        }
        // 右侧 24px：时间居中，冒号 500ms 呼吸（对齐固件 ColonBreath）
        val text = SimpleDateFormat("HH:mm", Locale.CHINA).format(Date())
        val widths = text.map { if (it == ':') 2 else 4 }
        val total = widths.sum() - 1
        var x = 8 + (24 - total) / 2
        val colonVisible = System.currentTimeMillis() / 500 % 2 == 0L
        text.forEachIndexed { index, ch ->
            if (ch == ':' && !colonVisible) {
                x += widths[index]
                return@forEachIndexed
            }
            val glyph = glyphs[ch] ?: return@forEachIndexed
            for (row in 0 until 5) {
                for (col in 0 until 3) {
                    if ((glyph[row] shr (2 - col)) and 1 == 1) {
                        val px = x + col
                        val py = row + 1
                        // 原型 drawMatrix：太阳/星期条用 #FFB000，时间字模用 #FFFFFF（刻意分层）
                        if (px in 0 until 32 && py in 0 until 8) frame[py * 32 + px] = 0xFFFFFF
                    }
                }
            }
            x += widths[index]
        }
        // 底行星期条：7 组，今天高亮
        for (d in 0 until 7) {
            val bx = 6 + d * 3
            val color = if (d == 3) 0xFFAA00 else 0x001525
            frame[7 * 32 + bx] = color
            frame[7 * 32 + bx + 1] = color
        }
        return frame
    }
}
