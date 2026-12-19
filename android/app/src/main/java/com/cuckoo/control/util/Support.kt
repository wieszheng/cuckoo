package com.cuckoo.control.util

/** API.md §5.2 / §9.2 的颜色四写法与 null 清除 */
object ColorParser {
    fun parse(input: String?): Int? {
        if (input.isNullOrBlank()) return null
        val s = input.trim()
        val value = when {
            s.startsWith("[") -> {
                val parts = s.removePrefix("[").removeSuffix("]")
                    .split(",").map { it.trim().toIntOrNull() ?: return null }
                if (parts.size != 3) return null
                (parts[0] shl 16) + (parts[1] shl 8) + parts[2]
            }
            s.startsWith("0x") -> s.removePrefix("0x").toIntOrNull(16)
            s.startsWith("#") -> s.removePrefix("#").toIntOrNull(16)
            else -> s.toIntOrNull(16)
        } ?: return null
        return value and 0xFFFFFF
    }
}

/** 图标上传前本地预校验（FR-F02 / Gap G-08）：≤32 KB + NCI2 文件头 + 名称规则 */
object NciValidator {
    const val MAX_BYTES = 32 * 1024
    const val MAX_NAME_LENGTH = 31

    fun validate(name: String, bytes: ByteArray): String? = when {
        name.isBlank() -> "图标名不能为空"
        name.length > MAX_NAME_LENGTH -> "图标名最多 $MAX_NAME_LENGTH 字符"
        name.any { it.isWhitespace() || it == '/' || it == '\\' } -> "图标名含非法字符"
        bytes.size > MAX_BYTES -> "图标超过 32 KB"
        bytes.size < 4 -> "文件过短，不是 NCI2"
        String(bytes.copyOfRange(0, 4), Charsets.US_ASCII) != "NCI2" -> "不是合法的 NCI2 文件"
        else -> null
    }

    fun isReservedBoot(name: String): Boolean = name == "boot"
}

/** 无推送通道，UI 统一写「x 秒前」，不写「实时」 */
object TimeAgo {
    fun format(ms: Long): String {
        val sec = ms / 1000
        return when {
            sec < 1 -> "刚刚"
            sec < 60 -> "$sec 秒前"
            else -> "${sec / 60} 分钟前"
        }
    }
}
