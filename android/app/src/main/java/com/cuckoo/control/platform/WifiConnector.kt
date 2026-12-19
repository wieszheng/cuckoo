package com.cuckoo.control.platform

import android.content.Context
import android.net.ConnectivityManager
import android.net.Network
import android.net.NetworkCapabilities
import android.net.NetworkRequest
import android.net.wifi.WifiConfiguration
import android.net.wifi.WifiManager
import android.net.wifi.WifiNetworkSpecifier
import android.os.Build
import androidx.annotation.RequiresApi

/** 方案 §4.5：Android 10+ / 9- 两套实现，SDK 分支只收敛在本文件 */
interface WifiConnector {
    fun connectToAp(ssid: String, password: String, onResult: (Boolean) -> Unit)
    fun release()

    companion object {
        fun create(context: Context): WifiConnector =
            if (Build.VERSION.SDK_INT >= 29) SpecifierConnector(context) else LegacyConnector(context)
    }
}

@RequiresApi(29)
private class SpecifierConnector(private val context: Context) : WifiConnector {
    private val cm = context.getSystemService(ConnectivityManager::class.java)
    private var callback: ConnectivityManager.NetworkCallback? = null

    override fun connectToAp(ssid: String, password: String, onResult: (Boolean) -> Unit) {
        release()
        val specBuilder = WifiNetworkSpecifier.Builder().setSsid(ssid)
        // 开放网络（空密码）合法：固件只校验 ssid 非空
        if (password.isNotEmpty()) specBuilder.setWpa2Passphrase(password)
        val request = NetworkRequest.Builder()
            .addTransportType(NetworkCapabilities.TRANSPORT_WIFI)
            .removeCapability(NetworkCapabilities.NET_CAPABILITY_INTERNET)
            .setNetworkSpecifier(specBuilder.build())
            .build()
        val cb = object : ConnectivityManager.NetworkCallback() {
            override fun onAvailable(network: Network) {
                cm.bindProcessToNetwork(network)
                onResult(true)
            }

            override fun onUnavailable() = onResult(false)
        }
        callback = cb
        cm.requestNetwork(request, cb)
    }

    override fun release() {
        callback?.let { runCatching { cm.unregisterNetworkCallback(it) } }
        callback = null
    }
}

@Suppress("DEPRECATION")
private class LegacyConnector(private val context: Context) : WifiConnector {
    private val wifiManager =
        context.applicationContext.getSystemService(Context.WIFI_SERVICE) as WifiManager

    override fun connectToAp(ssid: String, password: String, onResult: (Boolean) -> Unit) {
        val config = WifiConfiguration().apply {
            SSID = "\"$ssid\""
            if (password.isEmpty()) {
                allowedKeyManagement.set(WifiConfiguration.KeyMgmt.NONE)
            } else {
                preSharedKey = "\"$password\""
            }
        }
        val networkId = wifiManager.addNetwork(config)
        onResult(networkId != -1 && wifiManager.enableNetwork(networkId, true))
    }

    override fun release() = Unit
}
