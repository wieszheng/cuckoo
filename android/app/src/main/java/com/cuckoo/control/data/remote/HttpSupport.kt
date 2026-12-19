package com.cuckoo.control.data.remote

import com.cuckoo.control.data.local.TokenVault
import kotlinx.serialization.json.Json
import kotlinx.serialization.json.JsonElement
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.jsonObject
import okhttp3.Interceptor
import okhttp3.Response
import java.io.IOException

data class ApiError(
    val httpCode: Int,
    val code: String,
    val message: String,
    val field: String? = null
)

class ApiException(val apiError: ApiError) : IOException(apiError.message)

private fun JsonElement?.text(): String? =
    (this as? JsonPrimitive)?.content?.takeIf { it.isNotBlank() }

object ApiErrorParser {
    fun parse(httpCode: Int, raw: String): ApiError {
        val err = runCatching {
            Json.parseToJsonElement(raw).jsonObject["error"]?.jsonObject
        }.getOrNull()
        return ApiError(
            httpCode = httpCode,
            code = err?.get("code").text() ?: "httpError",
            message = err?.get("message").text() ?: "请求失败 ($httpCode)",
            field = err?.get("field").text()
        )
    }
}

/** 只允许局域网 / .local 目标，杜绝凭据误发公网（Q5） */
class HostGuardInterceptor : Interceptor {
    override fun intercept(chain: Interceptor.Chain): Response {
        val host = chain.request().url.host
        if (!isLan(host)) throw IOException("非局域网目标已拦截：$host")
        return chain.proceed(chain.request())
    }

    private fun isLan(host: String): Boolean {
        if (host == "127.0.0.1" || host == "192.168.4.1") return true
        if (host.startsWith("10.") || host.startsWith("192.168.")) return true
        if (host.startsWith("172.")) {
            val second = host.removePrefix("172.").substringBefore(".").toIntOrNull() ?: return false
            if (second in 16..31) return true
        }
        return host.startsWith("NeoClock_") || host.endsWith(".local")
    }
}

/** /api/v1/... 与 /update 注入 X-Auth-Token；配网页路由不带（API.md §11） */
class AuthInterceptor(private val vault: TokenVault) : Interceptor {
    override fun intercept(chain: Interceptor.Chain): Response {
        val request = chain.request()
        val path = request.url.encodedPath
        val needsToken = path.startsWith("/api/v1/") || path == "/update"
        val token = if (needsToken) vault.currentToken() else null
        val next = if (!token.isNullOrEmpty()) {
            request.newBuilder().header("X-Auth-Token", token).build()
        } else {
            request
        }
        return chain.proceed(next)
    }
}

/** 仅幂等 GET 最多重试 1 次；写操作与 ApiException 不重试 */
class RetryInterceptor : Interceptor {
    override fun intercept(chain: Interceptor.Chain): Response {
        val request = chain.request()
        return try {
            chain.proceed(request)
        } catch (e: IOException) {
            if (e is ApiException || request.method != "GET") throw e
            chain.proceed(request)
        }
    }
}

/** 非 2xx 统一解析为 ApiError，业务层只见类型化异常 */
class ErrorInterceptor : Interceptor {
    override fun intercept(chain: Interceptor.Chain): Response {
        val response = chain.proceed(chain.request())
        if (response.isSuccessful) return response
        val raw = runCatching { response.peekBody(64 * 1024).string() }.getOrDefault("")
        val error = ApiErrorParser.parse(response.code, raw)
        response.close()
        throw ApiException(error)
    }
}
