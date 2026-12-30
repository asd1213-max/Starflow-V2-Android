package com.example.quotafloat.data.provider

import com.example.quotafloat.data.model.QuotaError
import com.example.quotafloat.data.model.SnapshotStatus
import com.example.quotafloat.data.provider.moonshot.MoonshotApi
import com.example.quotafloat.data.provider.moonshot.MoonshotProvider
import com.example.quotafloat.data.provider.openrouter.OpenRouterApi
import com.example.quotafloat.data.provider.openrouter.OpenRouterProvider
import com.example.quotafloat.data.provider.siliconflow.SiliconFlowApi
import com.example.quotafloat.data.provider.siliconflow.SiliconFlowProvider
import com.example.quotafloat.data.provider.zhipu.ZhipuApi
import com.example.quotafloat.data.provider.zhipu.ZhipuProvider
import kotlinx.coroutines.test.runTest
import kotlinx.serialization.json.Json
import okhttp3.MediaType.Companion.toMediaType
import okhttp3.OkHttpClient
import okhttp3.mockwebserver.MockResponse
import okhttp3.mockwebserver.MockWebServer
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import retrofit2.Retrofit
import retrofit2.converter.kotlinx.serialization.asConverterFactory
import java.math.BigDecimal

class ProviderAdaptersTest {
    private lateinit var server: MockWebServer
    private val json = Json { ignoreUnknownKeys = true }

    @Before
    fun setUp() {
        server = MockWebServer()
        server.start()
    }

    @After
    fun tearDown() {
        server.shutdown()
    }

    private fun <T> api(basePath: String, cls: Class<T>): T {
        val client = OkHttpClient.Builder().retryOnConnectionFailure(false).build()
        return Retrofit.Builder()
            .baseUrl(server.url(basePath))
            .client(client)
            .addConverterFactory(json.asConverterFactory("application/json".toMediaType()))
            .build()
            .create(cls)
    }

    private fun fixture(provider: String, name: String): String {
        val stream = checkNotNull(javaClass.getResourceAsStream("/fixtures/$provider/$name")) {
            "missing fixture $provider/$name"
        }
        return stream.bufferedReader().use { it.readText() }
    }

    private fun enqueue(
        provider: String,
        file: String,
        code: Int = 200,
        retryAfter: String? = null,
    ) {
        val response = MockResponse()
            .setResponseCode(code)
            .setHeader("Content-Type", "application/json")
            .setBody(fixture(provider, file))
        if (retryAfter != null) response.setHeader("Retry-After", retryAfter)
        server.enqueue(response)
    }

    @Test
    fun zhipuSuccessParsesWindowsAndRawKeyHeader() = runTest {
        enqueue("zhipu", "success.json")
        val provider = ZhipuProvider(api("/", ZhipuApi::class.java), clock = { 123L })
        val result = provider.fetchQuota("id.secret")
        assertTrue(result.isSuccess)
        val snapshot = result.getOrThrow()
        assertEquals(SnapshotStatus.Success, snapshot.status)
        assertEquals(3, snapshot.windows.size)
        val fiveHour = snapshot.windows.first { it.id == "prompt-5h" }
        assertEquals(99.0, fiveHour.remainingPercent!!, 0.001)
        assertEquals(1778753640304L, fiveHour.resetAt)
        val week = snapshot.windows.first { it.id == "prompt-week" }
        assertEquals(70.0, week.remainingPercent!!, 0.001)
        val mcp = snapshot.windows.first { it.id == "mcp-month" }
        assertEquals(80.0, mcp.remainingPercent!!, 0.001)
        assertEquals(100.0, mcp.total!!, 0.001)
        assertEquals(20.0, mcp.used!!, 0.001)
        assertTrue(mcp.label.contains("80/100"))
        assertTrue(snapshot.sourceNote!!.contains("pro"))

        val request = server.takeRequest()
        assertEquals("GET", request.method)
        assertEquals("/api/monitor/usage/quota/limit", request.path)
        assertEquals("id.secret", request.getHeader("Authorization"))
    }

    @Test
    fun moonshotSuccessParsesBalance() = runTest {
        enqueue("moonshot", "success.json")
        val provider = MoonshotProvider(api("/", MoonshotApi::class.java), clock = { 123L })
        val result = provider.fetchQuota("sk-moonshot")
        assertTrue(result.isSuccess)
        val balance = result.getOrThrow().balances.single()
        assertEquals("CNY", balance.currency)
        assertEquals(49.58894, balance.total!!.toDouble(), 1e-6)
        assertEquals(46.58893, balance.granted!!.toDouble(), 1e-6)
        assertEquals(3.00001, balance.toppedUp!!.toDouble(), 1e-6)
        val request = server.takeRequest()
        assertEquals("/v1/users/me/balance", request.path)
        assertEquals("Bearer sk-moonshot", request.getHeader("Authorization"))
    }

    @Test
    fun siliconFlowSuccessParsesBalance() = runTest {
        enqueue("siliconflow", "success.json")
        val provider = SiliconFlowProvider(api("/", SiliconFlowApi::class.java), clock = { 123L })
        val result = provider.fetchQuota("sk-sf")
        assertTrue(result.isSuccess)
        val balance = result.getOrThrow().balances.single()
        assertEquals(BigDecimal("88.88"), balance.total)
        assertEquals(BigDecimal("0.88"), balance.granted)
        assertEquals(BigDecimal("88.00"), balance.toppedUp)
        val request = server.takeRequest()
        assertEquals("/v1/user/info", request.path)
        assertEquals("Bearer sk-sf", request.getHeader("Authorization"))
    }

    @Test
    fun openRouterSuccessComputesRemainingCredits() = runTest {
        enqueue("openrouter", "success.json")
        val provider = OpenRouterProvider(api("/api/v1/", OpenRouterApi::class.java), clock = { 123L })
        val result = provider.fetchQuota("sk-or")
        assertTrue(result.isSuccess)
        val balance = result.getOrThrow().balances.single()
        assertEquals("USD", balance.currency)
        assertEquals(BigDecimal.valueOf(8.25), balance.total)
        assertEquals(BigDecimal.valueOf(10.5), balance.toppedUp)
        assertEquals(BigDecimal.valueOf(2.25), balance.used)
        val request = server.takeRequest()
        assertEquals("/api/v1/credits", request.path)
        assertEquals("Bearer sk-or", request.getHeader("Authorization"))
    }

    @Test
    fun zhipuErrorsMapToQuotaError() = runTest {
        val provider = ZhipuProvider(api("/", ZhipuApi::class.java))
        enqueue("zhipu", "error_401.json", code = 401)
        assertTrue(provider.fetchQuota("k").exceptionOrNull() is QuotaError.Unauthorized)
        enqueue("zhipu", "error_429.json", code = 429, retryAfter = "30")
        val limited = provider.fetchQuota("k").exceptionOrNull() as? QuotaError.RateLimited
        assertNotNull(limited)
        assertEquals(30L, limited!!.retryAfterSeconds)
        enqueue("zhipu", "malformed.json")
        assertTrue(provider.fetchQuota("k").exceptionOrNull() is QuotaError.Parse)
    }

    @Test
    fun moonshotErrorsMapToQuotaError() = runTest {
        val provider = MoonshotProvider(api("/", MoonshotApi::class.java))
        enqueue("moonshot", "error_401.json", code = 401)
        assertTrue(provider.fetchQuota("k").exceptionOrNull() is QuotaError.Unauthorized)
        enqueue("moonshot", "error_429.json", code = 429)
        assertTrue(provider.fetchQuota("k").exceptionOrNull() is QuotaError.RateLimited)
        enqueue("moonshot", "malformed.json")
        assertTrue(provider.fetchQuota("k").exceptionOrNull() is QuotaError.Parse)
    }

    @Test
    fun siliconFlowErrorsMapToQuotaError() = runTest {
        val provider = SiliconFlowProvider(api("/", SiliconFlowApi::class.java))
        enqueue("siliconflow", "error_401.json", code = 401)
        assertTrue(provider.fetchQuota("k").exceptionOrNull() is QuotaError.Unauthorized)
        enqueue("siliconflow", "error_429.json", code = 429)
        assertTrue(provider.fetchQuota("k").exceptionOrNull() is QuotaError.RateLimited)
        enqueue("siliconflow", "malformed.json")
        assertTrue(provider.fetchQuota("k").exceptionOrNull() is QuotaError.Parse)
    }

    @Test
    fun openRouterErrorsMapToQuotaError() = runTest {
        val provider = OpenRouterProvider(api("/api/v1/", OpenRouterApi::class.java))
        enqueue("openrouter", "error_401.json", code = 401)
        assertTrue(provider.fetchQuota("k").exceptionOrNull() is QuotaError.Unauthorized)
        enqueue("openrouter", "error_429.json", code = 429)
        assertTrue(provider.fetchQuota("k").exceptionOrNull() is QuotaError.RateLimited)
        enqueue("openrouter", "malformed.json")
        assertTrue(provider.fetchQuota("k").exceptionOrNull() is QuotaError.Parse)
    }
}
