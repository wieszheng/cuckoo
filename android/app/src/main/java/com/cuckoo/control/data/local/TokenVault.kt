package com.cuckoo.control.data.local

import android.content.Context
import android.security.keystore.KeyGenParameterSpec
import android.security.keystore.KeyProperties
import android.util.Base64
import java.security.KeyStore
import javax.crypto.Cipher
import javax.crypto.KeyGenerator
import javax.crypto.spec.GCMParameterSpec

/** token 加密存储、不回显、不写日志（FR-H02 / PRD §9） */
class TokenVault(context: Context) {
    private val alias = "cuckoo_api_token"
    private val prefs = context.getSharedPreferences("cuckoo_vault", Context.MODE_PRIVATE)
    private val keyStore: KeyStore = KeyStore.getInstance("AndroidKeyStore").apply { load(null) }

    init {
        if (!keyStore.containsAlias(alias)) {
            val spec = KeyGenParameterSpec.Builder(
                alias,
                KeyProperties.PURPOSE_ENCRYPT or KeyProperties.PURPOSE_DECRYPT
            )
                .setBlockModes(KeyProperties.BLOCK_MODE_GCM)
                .setEncryptionPaddings(KeyProperties.ENCRYPTION_PADDING_NONE)
                .setKeySize(256)
                .build()
            KeyGenerator.getInstance(KeyProperties.KEY_ALGORITHM_AES, "AndroidKeyStore").apply {
                init(spec)
                generateKey()
            }
        }
    }

    /** 令牌 8..32 字符；apiTokenSet 不回显，App 也不提供「查看当前令牌」 */
    fun save(token: String) {
        if (token.length !in 8..32) return
        val cipher = Cipher.getInstance("AES/GCM/NoPadding")
        cipher.init(Cipher.ENCRYPT_MODE, keyStore.getKey(alias, null))
        val encrypted = cipher.doFinal(token.toByteArray(Charsets.UTF_8))
        prefs.edit()
            .putString("iv", Base64.encodeToString(cipher.iv, Base64.DEFAULT))
            .putString("cipher", Base64.encodeToString(encrypted, Base64.DEFAULT))
            .apply()
    }

    fun currentToken(): String? {
        val iv = prefs.getString("iv", null) ?: return null
        val cipherText = prefs.getString("cipher", null) ?: return null
        return runCatching {
            val cipher = Cipher.getInstance("AES/GCM/NoPadding")
            cipher.init(
                Cipher.DECRYPT_MODE,
                keyStore.getKey(alias, null),
                GCMParameterSpec(128, Base64.decode(iv, Base64.DEFAULT))
            )
            String(cipher.doFinal(Base64.decode(cipherText, Base64.DEFAULT)), Charsets.UTF_8)
        }.getOrNull()
    }

    /** 只擦除 App 侧本地凭据，不等于固件恢复出厂 */
    fun clear() = prefs.edit().clear().apply()
}
