package com.example.quotafloat.di

import android.content.Context
import com.example.quotafloat.bridge.UiStatePublisher
import com.example.quotafloat.data.db.AccountRepository
import com.example.quotafloat.data.db.QuotaDatabase
import com.example.quotafloat.data.db.QuotaRepository
import com.example.quotafloat.data.network.NetworkClient
import com.example.quotafloat.data.provider.ProviderRegistry
import com.example.quotafloat.data.provider.deepseek.DeepSeekApi
import com.example.quotafloat.data.provider.deepseek.DeepSeekProvider
import com.example.quotafloat.data.provider.moonshot.MoonshotApi
import com.example.quotafloat.data.provider.moonshot.MoonshotProvider
import com.example.quotafloat.data.provider.openrouter.OpenRouterApi
import com.example.quotafloat.data.provider.openrouter.OpenRouterProvider
import com.example.quotafloat.data.provider.siliconflow.SiliconFlowApi
import com.example.quotafloat.data.provider.siliconflow.SiliconFlowProvider
import com.example.quotafloat.data.provider.zhipu.ZhipuApi
import com.example.quotafloat.data.provider.zhipu.ZhipuProvider
import com.example.quotafloat.data.security.CredentialCipher
import com.example.quotafloat.data.settings.SettingsRepository
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob

// 手动 DI：项目依赖关系线性、规模可控，避免引入 Hilt 的注解处理器与构建开销。
class AppContainer(context: Context) {
    val appScope = CoroutineScope(SupervisorJob() + Dispatchers.Default)
    val database = QuotaDatabase.create(context)
    val credentialCipher = CredentialCipher()
    val accountRepository = AccountRepository(database.accountDao(), credentialCipher)
    val settingsRepository = SettingsRepository(context)
    val providers = ProviderRegistry(
        listOf(
            DeepSeekProvider(
                NetworkClient.createService("https://api.deepseek.com/", DeepSeekApi::class.java),
            ),
            ZhipuProvider(
                NetworkClient.createService("https://bigmodel.cn/", ZhipuApi::class.java),
            ),
            MoonshotProvider(
                NetworkClient.createService("https://api.moonshot.cn/", MoonshotApi::class.java),
            ),
            SiliconFlowProvider(
                NetworkClient.createService("https://api.siliconflow.cn/", SiliconFlowApi::class.java),
            ),
            OpenRouterProvider(
                NetworkClient.createService("https://openrouter.ai/api/v1/", OpenRouterApi::class.java),
            ),
        ),
    )
    val quotaRepository = QuotaRepository(
        accountRepository,
        providers,
        database.snapshotDao(),
        database.usageRecordDao(),
    )
    val uiStatePublisher = UiStatePublisher(accountRepository, providers, quotaRepository, settingsRepository)
}
