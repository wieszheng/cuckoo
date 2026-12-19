package com.cuckoo.control.di

import android.content.Context
import com.cuckoo.control.BuildConfig
import com.cuckoo.control.data.local.DeviceStore
import com.cuckoo.control.data.local.TokenVault
import com.cuckoo.control.data.remote.AuthInterceptor
import com.cuckoo.control.data.remote.CuckooHttp
import com.cuckoo.control.data.remote.ErrorInterceptor
import com.cuckoo.control.data.remote.HostGuardInterceptor
import com.cuckoo.control.data.remote.RetryInterceptor
import com.cuckoo.control.data.remote.DeviceRepository
import com.cuckoo.control.domain.ConnectionStateMachine
import com.cuckoo.control.platform.NetworkBinder
import com.cuckoo.control.platform.NsdDiscovery
import com.cuckoo.control.platform.WifiConnector
import okhttp3.OkHttpClient
import retrofit2.Retrofit
import java.util.concurrent.TimeUnit

/**
 * 骨架阶段的手动依赖容器（零注解处理器，最大化首次 Sync/编译成功率）。
 * M1 按《04-技术实现方案.md》§1.2 换成 Hilt + Room 时，只需替换本文件与 data/local。
 */
object AppContainer {
    lateinit var appContext: Context
    val demoMode: Boolean = BuildConfig.DEMO_MODE
    val enableOta: Boolean = BuildConfig.ENABLE_OTA

    lateinit var deviceStore: DeviceStore
    lateinit var tokenVault: TokenVault
    lateinit var http: CuckooHttp
    lateinit var repository: DeviceRepository
    lateinit var connection: ConnectionStateMachine
    lateinit var networkBinder: NetworkBinder
    lateinit var nsdDiscovery: NsdDiscovery
    lateinit var wifiConnector: WifiConnector

    fun init(context: Context) {
        appContext = context.applicationContext
        deviceStore = DeviceStore(appContext)
        tokenVault = TokenVault(appContext)

        val client = OkHttpClient.Builder()
            .connectTimeout(3, TimeUnit.SECONDS)
            .readTimeout(3, TimeUnit.SECONDS)
            .writeTimeout(3, TimeUnit.SECONDS)
            .addInterceptor(HostGuardInterceptor())
            .addInterceptor(AuthInterceptor(tokenVault))
            .addInterceptor(RetryInterceptor())
            .addInterceptor(ErrorInterceptor())
            .build()

        // baseUrl 仅作占位；真实 URL 由 ApiRoutes 按当前设备 host 拼接（host 会随 DHCP 变化）
        http = Retrofit.Builder()
            .baseUrl("http://127.0.0.1/")
            .client(client)
            .build()
            .create(CuckooHttp::class.java)

        repository = DeviceRepository(http, demoMode).apply {
            host = deviceStore.currentHost
        }
        connection = ConnectionStateMachine()
        networkBinder = NetworkBinder(appContext)
        nsdDiscovery = NsdDiscovery(appContext)
        wifiConnector = WifiConnector.create(appContext)
    }
}
