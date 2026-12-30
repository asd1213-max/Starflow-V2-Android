package com.example.quotafloat.data.db

import com.example.quotafloat.data.model.Account
import com.example.quotafloat.data.model.Credential
import com.example.quotafloat.data.security.CredentialCipher
import kotlinx.coroutines.flow.Flow
import kotlinx.coroutines.flow.map
import java.util.UUID

// 账号仓库：负责加密/解密与排序等业务规则，UI 不直接碰 DAO 与密文。
class AccountRepository(
    private val dao: AccountDao,
    private val cipher: CredentialCipher,
    private val clock: () -> Long = System::currentTimeMillis,
    private val idGenerator: () -> String = { UUID.randomUUID().toString() },
) {
    fun observeAccounts(): Flow<List<Account>> =
        dao.observeAll().map { rows -> rows.map { it.toDomain() } }

    suspend fun listAccounts(): List<Account> = dao.getAll().map { it.toDomain() }

    suspend fun findAccount(id: String): Account? = dao.getById(id)?.toDomain()

    suspend fun addAccount(providerId: String, alias: String, apiKey: String): Account {
        val credential = cipher.encrypt(apiKey)
        val entity = AccountEntity(
            id = idGenerator(),
            providerId = providerId,
            alias = alias.trim().ifEmpty { providerId },
            encryptedKey = credential.ciphertext,
            keyIv = credential.iv,
            fingerprint = credential.fingerprint,
            enabled = true,
            sortOrder = dao.maxSortOrder() + 1,
            alertThresholdPercent = null,
            createdAt = clock(),
        )
        dao.upsert(entity)
        return entity.toDomain()
    }

    suspend fun updateAlias(id: String, alias: String) {
        val next = alias.trim()
        if (next.isNotEmpty()) dao.setAlias(id, next)
    }

    suspend fun updateKey(id: String, apiKey: String) {
        val existing = dao.getById(id) ?: return
        val credential = cipher.encrypt(apiKey)
        dao.upsert(
            existing.copy(
                encryptedKey = credential.ciphertext,
                keyIv = credential.iv,
                fingerprint = credential.fingerprint,
            ),
        )
    }

    suspend fun setEnabled(id: String, enabled: Boolean) = dao.setEnabled(id, enabled)

    suspend fun deleteAccount(id: String) = dao.deleteById(id)

    suspend fun move(id: String, up: Boolean) {
        val all = dao.getAll().toMutableList()
        val index = all.indexOfFirst { it.id == id }
        if (index < 0) return
        val target = if (up) index - 1 else index + 1
        if (target !in all.indices) return
        val moved = all.removeAt(index)
        all.add(target, moved)
        all.forEachIndexed { order, entity ->
            if (entity.sortOrder != order) dao.setSortOrder(entity.id, order)
        }
    }

    suspend fun decryptKey(accountId: String): String? {
        val entity = dao.getById(accountId) ?: return null
        return cipher.decrypt(Credential(entity.encryptedKey, entity.keyIv, entity.fingerprint))
    }

    private fun AccountEntity.toDomain() = Account(
        id = id,
        providerId = providerId,
        alias = alias,
        enabled = enabled,
        sortOrder = sortOrder,
        alertThresholdPercent = alertThresholdPercent,
        keyFingerprint = fingerprint,
        createdAt = createdAt,
    )
}
