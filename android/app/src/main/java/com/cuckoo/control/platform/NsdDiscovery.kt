package com.cuckoo.control.platform

import android.content.Context
import android.net.nsd.NsdManager
import android.net.nsd.NsdServiceInfo

/**
 * 发现：_neoclock._tcp. 优先，必须 resolveService() 拿到 IP 再拼 URL。
 * Android 系统 DNS 通常不解析 .local，直接把 .local 丢给 OkHttp 会失败（PRD §4.2）。
 */
class NsdDiscovery(context: Context) {
    private val nsdManager = context.getSystemService(Context.NSD_SERVICE) as NsdManager
    private var listener: NsdManager.DiscoveryListener? = null
    private var onFound: ((String, String) -> Unit)? = null

    fun start(onFound: (hostname: String, ip: String) -> Unit) {
        stop()
        this.onFound = onFound
        val cb = object : NsdManager.DiscoveryListener {
            override fun onDiscoveryStarted(regType: String) = Unit
            override fun onServiceFound(service: NsdServiceInfo) = resolve(service)
            override fun onServiceLost(service: NsdServiceInfo) = Unit
            override fun onDiscoveryStopped(regType: String) = Unit
            override fun onStartDiscoveryFailed(regType: String, errorCode: Int) = Unit
            override fun onStopDiscoveryFailed(regType: String, errorCode: Int) = Unit
        }
        listener = cb
        nsdManager.discoverServices("_neoclock._tcp.", NsdManager.PROTOCOL_DNS_SD, cb)
    }

    @Suppress("DEPRECATION")
    private fun resolve(service: NsdServiceInfo) {
        nsdManager.resolveService(service, object : NsdManager.ResolveListener {
            override fun onResolveFailed(serviceInfo: NsdServiceInfo, errorCode: Int) = Unit
            override fun onServiceResolved(serviceInfo: NsdServiceInfo) {
                val ip = serviceInfo.host?.hostAddress ?: return
                onFound?.invoke(serviceInfo.serviceName ?: "NeoClock", ip)
            }
        })
    }

    fun stop() {
        listener?.let { runCatching { nsdManager.stopServiceDiscovery(it) } }
        listener = null
        onFound = null
    }
}
