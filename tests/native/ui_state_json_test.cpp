#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "ui_state/event_queue.h"
#include "ui_state/fake_ui_state.h"
#include "ui_state/ui_state_json.h"
#include "ui_state/ui_state_store.h"

namespace {

int failures = 0;

void check(bool condition, const char* what) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", what);
        ++failures;
    }
}

void testParseFakeState() {
    quota::UiState state;
    std::string error;
    check(quota::parseUiStateJson(quota::fakeUiStateJson(), state, &error), "fake json parses");
    check(state.revision == 1, "revision parsed");
    check(!state.refreshing, "refreshing parsed");
    check(state.lastRefreshText == "21:30", "lastRefreshText parsed");
    check(state.accounts.size() == 5, "five fake accounts");
    if (state.accounts.size() == 5) {
        check(state.accounts[0].id == "deepseek-main", "account id");
        check(state.accounts[0].platform == "DeepSeek", "platform");
        check(state.accounts[0].alias == "Main Key", "alias");
        check(state.accounts[0].primaryValue == "12.34 CNY", "primary value");
        check(state.accounts[0].status == 0, "status normal");
        check(state.accounts[4].status == 3, "status invalid");
    }
}

void testRoundTrip() {
    quota::UiState original;
    check(quota::parseUiStateJson(quota::fakeUiStateJson(), original), "parse original");
    original.accounts[1].alias = "Coding \"Plan\" \\ 中文";
    original.selectedAccountId = "deepseek-main";
    original.detail.present = true;
    original.detail.accountId = "deepseek-main";
    original.detail.platform = "DeepSeek";
    original.detail.alias = "Main Key";
    original.detail.status = 0;
    original.detail.consoleUrl = "https://platform.deepseek.com/";
    original.detail.sourceNote = "DeepSeek 官方接口 GET /user/balance";
    original.detail.lastRefreshText = "21:30";
    original.detail.balances.push_back(quota::UiBalance{"CNY", "110.00", "10.00", "100.00"});
    original.detail.windows.push_back(quota::UiWindow{"5h window", 72.0, "22:00"});
    original.history.present = true;
    original.history.accountId = "deepseek-main";
    original.history.rangeDays = 30;
    original.history.currency = "CNY";
    original.history.points.push_back(quota::UiHistoryPoint{1700000000000LL, 110.25});
    original.history.points.push_back(quota::UiHistoryPoint{1700086400000LL, 100.5});
    original.history.hasAverage = true;
    original.history.averagePerDay = 9.75;
    original.history.hasEstimate = true;
    original.history.estimatedDaysRemaining = 10.31;
    const std::string encoded = quota::uiStateToJson(original);
    quota::UiState decoded;
    std::string error;
    check(quota::parseUiStateJson(encoded, decoded, &error), "parse round-trip");
    check(decoded.revision == original.revision, "round-trip revision");
    check(decoded.accounts.size() == original.accounts.size(), "round-trip account count");
    if (decoded.accounts.size() == original.accounts.size()) {
        for (size_t i = 0; i < decoded.accounts.size(); ++i) {
            check(decoded.accounts[i].id == original.accounts[i].id, "round-trip id");
            check(decoded.accounts[i].alias == original.accounts[i].alias, "round-trip alias escapes");
            check(decoded.accounts[i].primaryValue == original.accounts[i].primaryValue, "round-trip value");
            check(decoded.accounts[i].status == original.accounts[i].status, "round-trip status");
        }
    }
    check(decoded.selectedAccountId == "deepseek-main", "round-trip selected account");
    check(decoded.detail.present && decoded.detail.balances.size() == 1, "round-trip detail");
    if (decoded.detail.present && decoded.detail.balances.size() == 1) {
        check(decoded.detail.balances[0].currency == "CNY", "detail balance currency");
        check(decoded.detail.balances[0].total == "110.00", "detail balance total");
        check(decoded.detail.windows.size() == 1 && decoded.detail.windows[0].remainingPercent == 72.0,
              "detail window");
    }
    check(decoded.history.present && decoded.history.points.size() == 2, "round-trip history");
    check(decoded.history.hasAverage && decoded.history.averagePerDay == 9.75, "history average");
    check(decoded.history.hasEstimate && decoded.history.rangeDays == 30, "history estimate/range");

    quota::UiState unicode;
    check(quota::parseUiStateJson(
              R"({"revision":2,"accounts":[{"id":"u","platform":"\u4e2d\u6587","status":99}]})",
              unicode, &error),
          "unicode escape parsed");
    check(unicode.accounts.size() == 1 && unicode.accounts[0].platform == "中文", "unicode decoded");
    check(unicode.accounts[0].status == 3, "status clamped");
}

void testInvalidJson() {
    quota::UiState target;
    target.revision = 42;
    target.accounts.resize(1);
    std::string error;
    const char* bad[] = {
        "",
        "{",
        "[]",
        R"({"accounts":{}})",
        R"({"accounts":[{"platform":"x"}]})",
        R"({"revision":1} trailing)",
    };
    for (const char* json : bad) {
        check(!quota::parseUiStateJson(json, target, &error), "invalid json rejected");
    }
    check(target.revision == 42 && target.accounts.size() == 1, "failed parse keeps old target");

    // 可选字段类型不符时按宽松策略忽略该字段
    quota::UiState lenient;
    check(quota::parseUiStateJson(
              R"({"accounts":[{"id":"x","status":"bad"}]} )", lenient, &error),
          "lenient optional field type");
    check(lenient.accounts.size() == 1 && lenient.accounts[0].status == 0, "lenient status default");
}

void testStoreAndQueue() {
    quota::UiStateStore store;
    quota::UiState state;
    check(quota::parseUiStateJson(quota::fakeUiStateJson(), state), "parse for store");
    store.set(state);
    auto snapshot = store.get();
    check(snapshot && snapshot->accounts.size() == 5, "store snapshot");

    quota::UiState anonymous;
    anonymous.accounts.push_back(quota::UiAccount{"a", "P", "", "1", "", 0});
    store.set(anonymous);
    check(store.revision() == 2, "store auto-increments revision");

    quota::EventQueue queue;
    quota::UiEvent first;
    first.type = quota::UiEventType::AccountSelected;
    first.target = "deepseek-main";
    first.value = 0;
    queue.push(first);
    quota::UiEvent second;
    second.type = quota::UiEventType::SliderChanged;
    second.target = "2";
    second.value = 0.54;
    queue.push(second);
    check(queue.size() == 2, "queue size");
    std::vector<quota::UiEvent> events = queue.drain();
    check(events.size() == 2 && queue.size() == 0, "queue drained");
    const std::string json = quota::eventsToJson(events);
    check(json.find("\"account_selected\"") != std::string::npos, "event name serialized");
    check(json.find("\"target\":\"deepseek-main\"") != std::string::npos, "event target serialized");
    check(json.find("\"value\":0.54") != std::string::npos, "event value serialized");

    quota::EventQueue more;
    quota::UiEvent console;
    console.type = quota::UiEventType::OpenConsoleRequested;
    console.target = "https://platform.deepseek.com/";
    more.push(console);
    quota::UiEvent range;
    range.type = quota::UiEventType::HistoryRangeChanged;
    range.value = 30;
    more.push(range);
    const std::string moreJson = quota::eventsToJson(more.drain());
    check(moreJson.find("\"open_console_requested\"") != std::string::npos, "console event name");
    check(moreJson.find("\"history_range_changed\"") != std::string::npos, "history range event name");
}

} // namespace

int main() {
    testParseFakeState();
    testRoundTrip();
    testInvalidJson();
    testStoreAndQueue();
    if (failures) {
        std::fprintf(stderr, "%d test(s) failed\n", failures);
        return 1;
    }
    std::printf("ui_state_json_test: all tests passed\n");
    return 0;
}
