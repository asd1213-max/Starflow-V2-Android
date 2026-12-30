# 新增平台适配器指南

所有平台都走 `com.example.quotafloat.data.provider.QuotaProvider` 契约，核心逻辑不出现 `when (providerId)` 分支。

## 1. 契约

```kotlin
interface QuotaProvider {
    val definition: ProviderDefinition
    suspend fun validateCredential(apiKey: String): Result<AccountInfo>
    suspend fun fetchQuota(apiKey: String): Result<QuotaSnapshot>
}
```

- `ProviderDefinition`：id、显示名、控制台链接、鉴权方式（Bearer/原始 Key）、能力集合（BALANCE/QUOTA_WINDOWS/MCP_QUOTA）、接口可信度（OFFICIAL/COMMUNITY/MANUAL）、数据来源说明（会显示在详情页）。
- `AccountInfo`：测活成功后返回的平台标签与补充说明。
- `QuotaSnapshot`：
  - `balances`：余额列表（`Balance` 字段可空：币种/总额/赠金/充值/已用，使用 `BigDecimal`）；
  - `windows`：额度窗口（`QuotaWindow`：id/标签/总量/已用/剩余百分比/重置时间）；
  - `fetchedAt`、`status`（Success/Unavailable/Error）、`sourceNote`。

## 2. 步骤

1. 在 `app/src/main/java/com/example/quotafloat/data/provider/<id>/` 新建 `XxxProvider.kt`：
   - 定义 Retrofit `@GET` 接口（返回 `Response<XxxResponse>`，便于判断 HTTP 状态码）；
   - 定义 `@Serializable` DTO，字段用 `@SerialName` 对齐接口 JSON；
   - 实现 `QuotaProvider`，方法体内使用 `safeCall { ... }` 包装：
     - 空白 Key → `QuotaError.Unauthorized()`；
     - 非 2xx → `quotaErrorForHttp(response.code(), Retry-After)`；
     - 业务码非成功/缺字段 → `QuotaError.Parse(...)`；
     - 余额金额字符串用 `toBigDecimalOrNull()`，数字用 `BigDecimal.valueOf(...)`；
     - `sourceNote` 写清是否官方接口/非官方接口可能变更。
2. 在 `di/AppContainer.kt` 的 `ProviderRegistry` 列表中注册：

   ```kotlin
   XxxProvider(NetworkClient.createService("https://api.example.com/", XxxApi::class.java))
   ```

   平台选择列表、账号管理、详情页控制台链接会自动使用新 definition。
3. 在 `app/src/test/resources/fixtures/<id>/` 准备脱敏 JSON fixture：`success.json`、`error_401.json`、`error_429.json`、`malformed.json`；在 `ProviderAdaptersTest.kt` 中：
   - 成功用例：断言余额/窗口字段、请求路径与鉴权头；
   - 401/429/畸形响应：断言 `QuotaError.Unauthorized/RateLimited/Parse`。
4. 更新 `README.md` 平台支持表与 `docs/CHANGELOG.md`。

## 3. 约定与注意

- 禁止编造端点/字段：先核对官方文档；只能找到社区端点时在 `definition.trust` 标 `COMMUNITY`，`sourceNote` 标“非官方，可能变更”，解析要容错。
- 原始 Key 鉴权（如智谱监控接口）用 `AuthType.RAW_KEY`，Header 直接放 `apiKey`，不要加 `Bearer`。
- 只有额度窗口没有余额的平台：`balances` 可为空；总览会优先显示剩余百分比。历史曲线会记录首个余额或最小剩余百分比。
- 新增依赖/权限：如平台需要额外域名，HTTPS 配置已允许所有 HTTPS；不要放开明文流量。
