package com.cuckoo.control.data.remote

import okhttp3.RequestBody
import okhttp3.ResponseBody
import retrofit2.http.Body
import retrofit2.http.DELETE
import retrofit2.http.GET
import retrofit2.http.PATCH
import retrofit2.http.POST
import retrofit2.http.PUT
import retrofit2.http.Url

/**
 * 三组接口共用一个 service，全部用 @Url 拼完整地址：
 *  /api/v1/... → ApiRoutes.api(host, ...)
 *  配网页路由  → ApiRoutes.provision(...)（不带 token）
 *  OTA        → ApiRoutes.ota(host)（multipart，带 token）
 */
interface CuckooHttp {
    @GET
    suspend fun get(@Url url: String): ResponseBody

    @POST
    suspend fun post(@Url url: String, @Body body: RequestBody): ResponseBody

    @PATCH
    suspend fun patch(@Url url: String, @Body body: RequestBody): ResponseBody

    @PUT
    suspend fun put(@Url url: String, @Body body: RequestBody): ResponseBody

    @DELETE
    suspend fun delete(@Url url: String): ResponseBody

    /** 图标上传：application/octet-stream 原始字节流，非 multipart */
    @PUT
    suspend fun uploadIcon(@Url url: String, @Body body: RequestBody): ResponseBody

    /** OTA：multipart 请求体（字段名任意），成功后设备自动重启 */
    @POST
    suspend fun ota(@Url url: String, @Body body: RequestBody): ResponseBody
}
