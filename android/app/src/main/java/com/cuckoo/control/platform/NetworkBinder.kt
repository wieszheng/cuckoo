package com.cuckoo.control.platform

import android.content.Context
import android.net.ConnectivityManager
import android.net.Network
import android.net.NetworkCapabilities
import android.net.NetworkRequest

/**
 * 配网最关键一步：把进程流量显式绑定到「无互联网」的设备 AP。
 * 不 removeCapability(INTERNET) + bindProcessToNetwork，Android 会把 HTTP 请求
 * 路由到蜂窝数据，导致 http://192.168.4.1 永远连不上（PRD §4.3 步骤 ③）。
 */
class NetworkBinder(context: Context) {
    private val cm = context.getSystemService(ConnectivityManager::class.java)
    private var callback: ConnectivityManager.NetworkCallback? = null

    fun bindToAp(onAvailable: (Network) -> Unit) {
        release()
        val request = NetworkRequest.Builder()
            .addTransportType(NetworkCapabilities.TRANSPORT_WIFI)
            .removeCapability(NetworkCapabilities.NET_CAPABILITY_INTERNET)
            .build()
        val cb = object : ConnectivityManager.NetworkCallback() {
            override fun onAvailable(network: Network) {
                cm.bindProcessToNetwork(network)
                onAvailable(network)
            }
        }
        callback = cb
        cm.requestNetwork(request, cb)
    }

    /** 离开 PROVISIONING / RECONNECTING 必须解绑，否则后续家庭 WiFi 请求被错误路由 */
    fun release() {
        callback?.let { runCatching { cm.unregisterNetworkCallback(it) } }
        callback = null
        cm.bindProcessToNetwork(null)
    }
}
