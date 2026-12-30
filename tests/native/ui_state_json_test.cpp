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
