package com.cuckoo.control

import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import com.cuckoo.control.ui.kit.CuckooTheme
import com.cuckoo.control.ui.nav.CuckooRoot

class MainActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        // targetSdk 35 下 Android 15 强制 edge-to-edge：显式声明后由 ScreenScaffold
        // 用 statusBarsPadding / navigationBarsPadding 处理，避免内容被状态栏覆盖。
        enableEdgeToEdge()
        setContent {
            CuckooTheme {
                CuckooRoot()
            }
        }
    }
}
