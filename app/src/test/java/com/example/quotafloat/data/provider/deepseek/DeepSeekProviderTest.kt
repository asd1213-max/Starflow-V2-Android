package com.example.quotafloat.data.provider.deepseek

import com.example.quotafloat.data.model.QuotaError
import com.example.quotafloat.data.model.SnapshotStatus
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

class DeepSeekProviderTest {
    private lateinit var server: MockWebServer
    private lateinit var provider: DeepSeekProvider

    @Before
    fun setUp() {
        server = MockWebServer()
        server.start()
        val json = Json { ignoreUnknownKeys = true }
        val client = OkHttpClient.Builder().retryOnConnectionFailure(false).build()
        val api = Retrofit.Builder()
            .baseUrl(server.url("/"))
            .client(client)
            .addConverterFactory(json.asConverterFactory("application/json".toMediaType()))
            .build()
            .create(DeepSeekApi::class.java)
        provider = DeepSeekProvider(api, clock = { 1700000000000L })
    }

    @After
    fun tearDown() {
        server.shutdown()
    }

    private fun fixture(name: String): String {
        val stream = checkNotNull(javaClass.getResourceAsStream("/fixtures/deepseek/$name")) {
            "missing fixture $name"
        }
        return stream.bufferedReader().use { it.readText() }
    }

    @Test
    fun successParsesBalancesAndSendsBearerHeader() = runTest {
        server.enqueue(
            MockResponse()
                .setResponseCode(200)
                .setHeader("Content-Type", "application/json")
                .setBody(fixture("success.json")),
        )
        val result = provider.fetchQuota("sk-test-123456")
        assertTrue(result.isSuccess)
        val snapshot = result.getOrThrow()
        assertEquals(SnapshotStatus.Success, snapshot.status)
        assertEquals(2, snapshot.balances.size)
        val cny = snapshot.balances[0]
        assertEquals("CNY", cny.currency)
        assertEquals(BigDecimal("110.00"), cny.total)
        assertEquals(BigDecimal("10.00"), cny.granted)
        assertEquals(BigDecimal("100.00"), cny.toppedUp)
        assertEquals(1700000000000L, snapshot.fetchedAt)

        val request = server.takeRequest()
        assertEquals("GET", request.method)
        assertEquals("/user/balance", request.path)
        assertEquals("Bearer sk-test-123456", request.getHeader("Authorization"))
        assertEquals("application/json", request.getHeader("Accept"))
    }

    @Test
    fun unauthorizedMapsToQuotaErrorUnauthorized() = runTest {
        server.enqueue(
            MockResponse()
                .setResponseCode(401)
                .setHeader("Content-Type", "application/json")
                .setBody(fixture("error_401.json")),
        )
        val result = provider.fetchQuota("sk-bad")
        assertTrue(result.isFailure)
        assertTrue(result.exceptionOrNull() is QuotaError.Unauthorized)
    }

    @Test
    fun rateLimitedMapsTo429AndRetryAfter() = runTest {
        server.enqueue(
            MockResponse()
                .setResponseCode(429)
                .setHeader("Content-Type", "application/json")
                .setHeader("Retry-After", "30")
                .setBody(fixture("error_429.json")),
        )
        val result = provider.fetchQuota("sk-test")
        val error = result.exceptionOrNull() as? QuotaError.RateLimited
        assertNotNull(error)
        assertEquals(30L, error!!.retryAfterSeconds)
    }

    @Test
    fun malformedResponseMapsToParseError() = runTest {
        server.enqueue(
            MockResponse()
                .setResponseCode(200)
                .setHeader("Content-Type", "application/json")
                .setBody(fixture("malformed.json")),
        )
        val result = provider.fetchQuota("sk-test")
        val error = result.exceptionOrNull()
        assertTrue("expected Parse but was $error", error is QuotaError.Parse)
    }

    @Test
    fun unavailableBalanceMapsToUnavailableStatus() = runTest {
        server.enqueue(
            MockResponse()
                .setResponseCode(200)
                .setHeader("Content-Type", "application/json")
                .setBody(
                    """{"is_available":false,"balance_infos":[{"currency":"CNY","total_balance":"0.00","granted_balance":"0.00","topped_up_balance":"0.00"}]}""",
                ),
        )
        val result = provider.fetchQuota("sk-test")
        assertTrue(result.isSuccess)
        assertEquals(SnapshotStatus.Unavailable, result.getOrThrow().status)
    }

    @Test
    fun validateCredentialReusesFetch() = runTest {
        server.enqueue(
            MockResponse()
                .setResponseCode(200)
                .setHeader("Content-Type", "application/json")
                .setBody(fixture("success.json")),
        )
        val result = provider.validateCredential("sk-test")
        assertTrue(result.isSuccess)
        assertEquals("DeepSeek", result.getOrThrow().label)
    }
}
