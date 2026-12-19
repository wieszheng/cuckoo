package com.cuckoo.control.data.remote

import com.cuckoo.control.util.DemoData
import com.cuckoo.control.util.DemoFrame
import kotlinx.serialization.json.Json
import kotlinx.serialization.json.JsonElement
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.jsonArray
import kotlinx.serialization.json.jsonObject
import kotlinx.serialization.json.jsonPrimitive
import kotlinx.serialization.json.intOrNull
import okhttp3.MediaType.Companion.toMediaType
import okhttp3.MultipartBody
import okhttp3.RequestBody
import okhttp3.RequestBody.Companion.toRequestBody
import okhttp3.ResponseBody

/**
 * 契约驱动仓库：所有请求经此层，UI 不碰 HTTP；写操作成功后由 ViewModel 回读刷新。
 * demo=true 时返回演示数据，不发任何网络请求（骨架可离线运行看效果）。
 */
class DeviceRepository(private val http: CuckooHttp, private val demo: Boolean) {
    var host: String = ""

    private val jsonType = "application/json; charset=utf-8".toMediaType()
    private val octetType = "application/octet-stream".toMediaType()

    private fun api(path: String) = ApiRoutes.api(host, path)
    private fun prov(path: String) = ApiRoutes.provision(path = path)
    private fun body(fields: Map<String, JsonElement>): RequestBody =
        JsonObject(fields).toString().toRequestBody(jsonType)

    private fun parse(rb: ResponseBody): JsonObject = rb.use {
        Json.parseToJsonElement(it.string()).jsonObject
    }

    suspend fun capabilities(): JsonObject =
        if (demo) DemoData.capabilities else parse(http.get(api(ApiRoutes.CAPABILITIES)))

    suspend fun version(): JsonObject =
        if (demo) DemoData.version else parse(http.get(api(ApiRoutes.VERSION)))

    suspend fun device(): JsonObject =
        if (demo) DemoData.device else parse(http.get(api(ApiRoutes.DEVICE)))

    suspend fun display(): JsonObject =
        if (demo) DemoData.display else parse(http.get(api(ApiRoutes.DISPLAY)))

    suspend fun apps(): JsonObject =
        if (demo) DemoData.apps else parse(http.get(api(ApiRoutes.APPS)))

    suspend fun notifications(): JsonObject =
        if (demo) DemoData.notifications else parse(http.get(api(ApiRoutes.NOTIFICATIONS)))

    suspend fun icons(): JsonObject =
        if (demo) DemoData.icons else parse(http.get(api(ApiRoutes.ICONS)))

    suspend fun weather(): JsonObject =
        if (demo) DemoData.weather else parse(http.get(api(ApiRoutes.WEATHER)))

    suspend fun system(): JsonObject =
        if (demo) DemoData.system else parse(http.get(api(ApiRoutes.SYSTEM)))

    suspend fun screen(): IntArray {
        if (demo) return DemoFrame.current()
        val root = parse(http.get(api(ApiRoutes.DISPLAY_SCREEN)))
        val arr = root["pixels"]?.jsonArray ?: return IntArray(256)
        return IntArray(256) { i -> arr.getOrNull(i)?.jsonPrimitive?.intOrNull ?: 0 }
    }

    /** PATCH /display 增量语义：只提交 dirty 字段，串行调用由 ViewModel 保证 */
    suspend fun patchDisplay(fields: Map<String, JsonElement>): JsonObject =
        if (demo) DemoData.display else parse(http.patch(api(ApiRoutes.DISPLAY), body(fields)))

    suspend fun patchAppSettings(name: String, fields: Map<String, JsonElement>): JsonObject =
        if (demo) JsonObject(emptyMap()) else parse(http.patch(api(ApiRoutes.appSettings(name)), body(fields)))

    suspend fun putOrder(fields: Map<String, JsonElement>): JsonObject =
        if (demo) DemoData.apps else parse(http.put(api(ApiRoutes.APPS_ORDER), body(fields)))

    suspend fun nextApp(): JsonObject =
        if (demo) DemoData.apps else parse(http.post(api(ApiRoutes.APPS_NEXT), body(emptyMap())))

    suspend fun previousApp(): JsonObject =
        if (demo) DemoData.apps else parse(http.post(api(ApiRoutes.APPS_PREVIOUS), body(emptyMap())))

    suspend fun setActive(name: String): JsonObject =
        if (demo) DemoData.apps else parse(http.put(api(ApiRoutes.APPS_ACTIVE), body(mapOf("name" to JsonPrimitive(name)))))

    suspend fun sendNotification(fields: Map<String, JsonElement>): JsonObject =
        if (demo) DemoData.notifications else parse(http.post(api(ApiRoutes.NOTIFICATIONS), body(fields)))

    suspend fun clearQueue(name: String? = null): JsonObject {
        if (demo) return DemoData.notifications
        val base = api(ApiRoutes.NOTIFICATIONS_QUEUE)
        val url = if (name.isNullOrEmpty()) base else "$base?name=$name"
        return parse(http.delete(url))
    }

    suspend fun setSystem(fields: Map<String, JsonElement>): JsonObject =
        if (demo) DemoData.system else parse(http.put(api(ApiRoutes.SYSTEM), body(fields)))

    suspend fun provisionScan(): JsonObject =
        if (demo) Json.parseToJsonElement("""{"networks":[{"ssid":"HomeWiFi","rssi":-45},{"ssid":"Office-5G","rssi":-62}]}""").jsonObject
        else parse(http.get(prov(ApiRoutes.PROV_SCAN)))

    /** POST /connect 成功后设备约 1.5s 重启，调用方必须立刻停止 /status 轮询 */
    suspend fun provisionConnect(ssid: String, password: String): JsonObject {
        if (demo) return Json.parseToJsonElement("""{"ok":1,"rebootRequired":true}""").jsonObject
        return parse(
            http.post(
                prov(ApiRoutes.PROV_CONNECT),
                body(mapOf("ssid" to JsonPrimitive(ssid), "password" to JsonPrimitive(password)))
            )
        )
    }

    /** GET /restart 属配网页路由，不受令牌保护（UI 需标注，Gap G-01） */
    suspend fun restart(): JsonObject =
        if (demo) Json.parseToJsonElement("""{"ok":true}""").jsonObject
        else parse(http.get(ApiRoutes.provision(host = host, path = ApiRoutes.PROV_RESTART)))

    /** 图标上传：原始字节 octet-stream，非 multipart；上传前须过 NciValidator */
    suspend fun uploadIcon(name: String, bytes: ByteArray): JsonObject {
        if (demo) return DemoData.icons
        return parse(http.uploadIcon(api(ApiRoutes.icon(name)), bytes.toRequestBody(octetType)))
    }

    /** OTA：multipart（字段名任意），成功 200 后设备自动重启 → 调用方进 RECONNECTING */
    suspend fun ota(bytes: ByteArray): JsonObject {
        if (demo) return Json.parseToJsonElement("""{"ok":true}""").jsonObject
        val fileBody = bytes.toRequestBody(octetType)
        val multipart = MultipartBody.Builder()
            .setType(MultipartBody.FORM)
            .addFormDataPart("firmware", "firmware.bin", fileBody)
            .build()
        return parse(http.ota(ApiRoutes.ota(host), multipart))
    }
}
