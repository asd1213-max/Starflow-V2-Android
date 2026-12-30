#include "ui_state_json.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>

namespace quota {
namespace {

// 极简 JSON 解析器：只依赖标准 C++，避免为单一快照协议引入第三方库。
struct Json {
    enum class Type { Null, Bool, Number, String, Array, Object };
    Type type = Type::Null;
    bool boolean = false;
    double number = 0;
    std::string str;
    std::vector<Json> array;
    std::vector<std::pair<std::string, Json>> object;

    const Json* find(const char* key) const {
        if (type != Type::Object) return nullptr;
        for (const auto& kv : object) {
            if (kv.first == key) return &kv.second;
        }
        return nullptr;
    }
};

class Parser {
public:
    explicit Parser(const std::string& text) : s_(text) {}

    bool parse(Json& out, std::string& error) {
        skip();
        if (!value(out, error, 0)) return false;
        skip();
        if (pos_ != s_.size()) {
            error = "trailing characters after JSON root";
            return false;
        }
        return true;
    }

private:
    static constexpr int kMaxDepth = 32;
    const std::string& s_;
    size_t pos_ = 0;

    void skip() {
        while (pos_ < s_.size()) {
            char c = s_[pos_];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') ++pos_;
            else break;
        }
    }

    bool value(Json& out, std::string& error, int depth) {
        if (depth > kMaxDepth) {
            error = "JSON nesting too deep";
            return false;
        }
        skip();
        if (pos_ >= s_.size()) {
            error = "unexpected end of JSON";
            return false;
        }
        char c = s_[pos_];
        if (c == '{') return object(out, error, depth);
        if (c == '[') return array(out, error, depth);
        if (c == '"') {
            out.type = Json::Type::String;
            return string(out.str, error);
        }
        if (c == 't') return literal("true", out, Json::Type::Bool, true, error);
        if (c == 'f') return literal("false", out, Json::Type::Bool, false, error);
        if (c == 'n') return literal("null", out, Json::Type::Null, false, error);
        if (c == '-' || (c >= '0' && c <= '9')) return number(out, error);
        error = "invalid JSON value";
        return false;
    }

    bool literal(const char* lit, Json& out, Json::Type type, bool b, std::string& error) {
        size_t n = std::strlen(lit);
        if (s_.compare(pos_, n, lit) != 0) {
            error = "invalid JSON literal";
            return false;
        }
        pos_ += n;
        out.type = type;
        out.boolean = b;
        return true;
    }

    bool number(Json& out, std::string& error) {
        size_t start = pos_;
        if (s_[pos_] == '-') ++pos_;
        if (pos_ >= s_.size()) {
            error = "invalid number";
            return false;
        }
        if (s_[pos_] == '0') {
            ++pos_;
        } else if (s_[pos_] >= '1' && s_[pos_] <= '9') {
            while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') ++pos_;
        } else {
            error = "invalid number";
            return false;
        }
        if (pos_ < s_.size() && s_[pos_] == '.') {
            ++pos_;
            if (pos_ >= s_.size() || s_[pos_] < '0' || s_[pos_] > '9') {
                error = "invalid number";
                return false;
            }
            while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') ++pos_;
        }
        if (pos_ < s_.size() && (s_[pos_] == 'e' || s_[pos_] == 'E')) {
            ++pos_;
            if (pos_ < s_.size() && (s_[pos_] == '+' || s_[pos_] == '-')) ++pos_;
            if (pos_ >= s_.size() || s_[pos_] < '0' || s_[pos_] > '9') {
                error = "invalid number";
                return false;
            }
            while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') ++pos_;
        }
        std::string token = s_.substr(start, pos_ - start);
        char* end = nullptr;
        double v = std::strtod(token.c_str(), &end);
        if (!end || *end != '\0' || !std::isfinite(v)) {
            error = "invalid number";
            return false;
        }
        out.type = Json::Type::Number;
        out.number = v;
        return true;
    }

    static void appendUtf8(std::string& out, unsigned cp) {
        if (cp <= 0x7F) {
            out.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FF) {
            out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp <= 0xFFFF) {
            out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }

    bool hex4(unsigned& out) {
        if (pos_ + 4 > s_.size()) return false;
        unsigned v = 0;
        for (int i = 0; i < 4; ++i) {
            char c = s_[pos_ + i];
            v <<= 4;
            if (c >= '0' && c <= '9') v |= static_cast<unsigned>(c - '0');
            else if (c >= 'a' && c <= 'f') v |= static_cast<unsigned>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= static_cast<unsigned>(c - 'A' + 10);
            else return false;
        }
        pos_ += 4;
        out = v;
        return true;
    }

    bool string(std::string& out, std::string& error) {
        if (pos_ >= s_.size() || s_[pos_] != '"') {
            error = "expected string";
            return false;
        }
        ++pos_;
        out.clear();
        while (pos_ < s_.size()) {
            unsigned char c = static_cast<unsigned char>(s_[pos_++]);
            if (c == '"') return true;
            if (c == '\\') {
                if (pos_ >= s_.size()) {
                    error = "unterminated string";
                    return false;
                }
                char e = s_[pos_++];
                switch (e) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'u': {
                    unsigned cp = 0;
                    if (!hex4(cp)) {
                        error = "invalid unicode escape";
                        return false;
                    }
                    if (cp >= 0xD800 && cp <= 0xDBFF) {
                        if (pos_ + 2 > s_.size() || s_[pos_] != '\\' || s_[pos_ + 1] != 'u') {
                            error = "invalid unicode surrogate";
                            return false;
                        }
                        pos_ += 2;
                        unsigned low = 0;
                        if (!hex4(low) || low < 0xDC00 || low > 0xDFFF) {
                            error = "invalid unicode surrogate";
                            return false;
                        }
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                    } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
                        error = "invalid unicode surrogate";
                        return false;
                    }
                    appendUtf8(out, cp);
                    break;
                }
                default:
                    error = "invalid escape";
                    return false;
                }
            } else if (c < 0x20) {
                error = "control character in string";
                return false;
            } else {
                out.push_back(static_cast<char>(c));
            }
        }
        error = "unterminated string";
        return false;
    }

    bool array(Json& out, std::string& error, int depth) {
        out.type = Json::Type::Array;
        ++pos_;
        skip();
        if (pos_ < s_.size() && s_[pos_] == ']') {
            ++pos_;
            return true;
        }
        while (true) {
            Json item;
            if (!value(item, error, depth + 1)) return false;
            out.array.push_back(std::move(item));
            skip();
            if (pos_ >= s_.size()) {
                error = "unterminated array";
                return false;
            }
            if (s_[pos_] == ',') {
                ++pos_;
                skip();
                continue;
            }
            if (s_[pos_] == ']') {
                ++pos_;
                return true;
            }
            error = "expected ',' or ']'";
            return false;
        }
    }

    bool object(Json& out, std::string& error, int depth) {
        out.type = Json::Type::Object;
        ++pos_;
        skip();
        if (pos_ < s_.size() && s_[pos_] == '}') {
            ++pos_;
            return true;
        }
        while (true) {
            skip();
            std::string key;
            if (!string(key, error)) return false;
            skip();
            if (pos_ >= s_.size() || s_[pos_] != ':') {
                error = "expected ':'";
                return false;
            }
            ++pos_;
            Json val;
            if (!value(val, error, depth + 1)) return false;
            out.object.emplace_back(std::move(key), std::move(val));
            skip();
            if (pos_ >= s_.size()) {
                error = "unterminated object";
                return false;
            }
            if (s_[pos_] == ',') {
                ++pos_;
                skip();
                continue;
            }
            if (s_[pos_] == '}') {
                ++pos_;
                return true;
            }
            error = "expected ',' or '}'";
            return false;
        }
    }
};

const std::string* stringField(const Json& object, const char* key) {
    const Json* v = object.find(key);
    if (!v || v->type != Json::Type::String) return nullptr;
    return &v->str;
}

const Json* objectField(const Json& object, const char* key) {
    const Json* v = object.find(key);
    if (!v || v->type != Json::Type::Object) return nullptr;
    return v;
}

std::string stringOr(const Json& object, const char* key) {
    const std::string* v = stringField(object, key);
    return v ? *v : std::string();
}

bool parseDetail(const Json& root, UiDetail& out, std::string& error) {
    const Json* d = objectField(root, "detail");
    if (!d) {
        out = UiDetail{};
        return true;
    }
    UiDetail detail;
    detail.present = true;
    detail.accountId = stringOr(*d, "accountId");
    detail.platform = stringOr(*d, "platform");
    detail.alias = stringOr(*d, "alias");
    detail.consoleUrl = stringOr(*d, "consoleUrl");
    detail.sourceNote = stringOr(*d, "sourceNote");
    detail.lastRefreshText = stringOr(*d, "lastRefreshText");
    detail.errorText = stringOr(*d, "errorText");
    if (const Json* v = d->find("status"); v && v->type == Json::Type::Number) {
        detail.status = std::clamp(static_cast<int>(v->number), 0, 3);
    }
    if (const Json* balances = d->find("balances")) {
        if (balances->type != Json::Type::Array) {
            error = "detail.balances must be an array";
            return false;
        }
        if (balances->array.size() > 16) {
            error = "too many balances";
            return false;
        }
        for (const Json& item : balances->array) {
            if (item.type != Json::Type::Object) {
                error = "balance item must be an object";
                return false;
            }
            detail.balances.push_back(UiBalance{
                stringOr(item, "currency"),
                stringOr(item, "total"),
                stringOr(item, "granted"),
                stringOr(item, "toppedUp"),
            });
        }
    }
    if (const Json* windows = d->find("windows")) {
        if (windows->type != Json::Type::Array) {
            error = "detail.windows must be an array";
            return false;
        }
        if (windows->array.size() > 16) {
            error = "too many windows";
            return false;
        }
        for (const Json& item : windows->array) {
            if (item.type != Json::Type::Object) {
                error = "window item must be an object";
                return false;
            }
            UiWindow window;
            window.label = stringOr(item, "label");
            window.resetText = stringOr(item, "resetText");
            if (const Json* v = item.find("remainingPercent"); v && v->type == Json::Type::Number) {
                window.remainingPercent = v->number;
            }
            detail.windows.push_back(std::move(window));
        }
    }
    out = std::move(detail);
    return true;
}

bool parseHistory(const Json& root, UiHistory& out, std::string& error) {
    const Json* h = objectField(root, "history");
    if (!h) {
        out = UiHistory{};
        return true;
    }
    UiHistory history;
    history.present = true;
    history.accountId = stringOr(*h, "accountId");
    history.currency = stringOr(*h, "currency");
    if (const Json* v = h->find("rangeDays"); v && v->type == Json::Type::Number) {
        history.rangeDays = std::clamp(static_cast<int>(v->number), 1, 365);
    }
    if (const Json* points = h->find("points")) {
        if (points->type != Json::Type::Array) {
            error = "history.points must be an array";
            return false;
        }
        if (points->array.size() > 5000) {
            error = "too many history points";
            return false;
        }
        for (const Json& item : points->array) {
            if (item.type != Json::Type::Object) {
                error = "history point must be an object";
                return false;
            }
            UiHistoryPoint point;
            if (const Json* t = item.find("t"); t && t->type == Json::Type::Number) {
                point.t = static_cast<long long>(t->number);
            }
            if (const Json* v = item.find("v"); v && v->type == Json::Type::Number) {
                point.value = v->number;
            }
            history.points.push_back(point);
        }
    }
    if (const Json* v = h->find("averagePerDay"); v && v->type == Json::Type::Number) {
        history.hasAverage = true;
        history.averagePerDay = v->number;
    }
    if (const Json* v = h->find("estimatedDaysRemaining"); v && v->type == Json::Type::Number) {
        history.hasEstimate = true;
        history.estimatedDaysRemaining = v->number;
    }
    out = std::move(history);
    return true;
}

bool parseSettings(const Json& root, UiSettings& out, std::string& error) {
    const Json* s = objectField(root, "settings");
    if (!s) {
        out = UiSettings{};
        return true;
    }
    UiSettings settings;
    settings.present = true;
    if (const Json* v = s->find("refreshIntervalMinutes"); v && v->type == Json::Type::Number) {
        settings.refreshIntervalMinutes = std::clamp(static_cast<int>(v->number), 0, 1440);
    }
    if (const Json* v = s->find("alertThresholdPercent"); v && v->type == Json::Type::Number) {
        settings.alertThresholdPercent = std::clamp(v->number, 0.0, 100.0);
    }
    if (const Json* v = s->find("alertEnabled"); v && v->type == Json::Type::Bool) {
        settings.alertEnabled = v->boolean;
    }
    if (const Json* v = s->find("overlayOpacity"); v && v->type == Json::Type::Number) {
        settings.overlayOpacity = std::clamp(v->number, 0.3, 1.0);
    }
    if (const Json* v = s->find("bootAutoStart"); v && v->type == Json::Type::Bool) {
        settings.bootAutoStart = v->boolean;
    }
    if (const Json* v = s->find("preventScreenshot"); v && v->type == Json::Type::Bool) {
        settings.preventScreenshot = v->boolean;
    }
    if (const Json* v = s->find("introAnimation"); v && v->type == Json::Type::Bool) {
        settings.introAnimation = v->boolean;
    }
    out = settings;
    return true;
}

std::string escapeJson(const std::string& value) {
    std::string out;
    out.reserve(value.size() + 2);
    out.push_back('"');
    for (unsigned char c : value) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20) {
                char buf[8];
                std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                out += buf;
            } else {
                out.push_back(static_cast<char>(c));
            }
        }
    }
    out.push_back('"');
    return out;
}

std::string numberToString(double value) {
    char buf[40];
    if (std::isfinite(value) && value == static_cast<double>(static_cast<long long>(value))) {
        std::snprintf(buf, sizeof(buf), "%lld", static_cast<long long>(value));
    } else if (std::isfinite(value)) {
        std::snprintf(buf, sizeof(buf), "%.6g", value);
    } else {
        std::snprintf(buf, sizeof(buf), "0");
    }
    return buf;
}

} // namespace

bool parseUiStateJson(const std::string& json, UiState& out, std::string* error) {
    std::string localError;
    std::string& err = error ? *error : localError;

    Json root;
    Parser parser(json);
    if (!parser.parse(root, err)) return false;
    if (root.type != Json::Type::Object) {
        err = "UiState root must be an object";
        return false;
    }

    UiState state;
    if (const Json* v = root.find("revision"); v && v->type == Json::Type::Number) {
        state.revision = v->number <= 0 ? 0 : static_cast<uint64_t>(v->number);
    }
    if (const Json* v = root.find("refreshing"); v && v->type == Json::Type::Bool) {
        state.refreshing = v->boolean;
    }
    if (const std::string* v = stringField(root, "lastRefreshText")) {
        state.lastRefreshText = *v;
    }

    if (const Json* accounts = root.find("accounts")) {
        if (accounts->type != Json::Type::Array) {
            err = "accounts must be an array";
            return false;
        }
        if (accounts->array.size() > 64) {
            err = "too many accounts";
            return false;
        }
        for (const Json& item : accounts->array) {
            if (item.type != Json::Type::Object) {
                err = "account item must be an object";
                return false;
            }
            UiAccount account;
            if (const std::string* v = stringField(item, "id")) account.id = *v;
            if (account.id.empty()) {
                err = "account id is required";
                return false;
            }
            if (const std::string* v = stringField(item, "platform")) account.platform = *v;
            if (const std::string* v = stringField(item, "alias")) account.alias = *v;
            if (const std::string* v = stringField(item, "primaryValue")) account.primaryValue = *v;
            if (const std::string* v = stringField(item, "secondaryValue")) account.secondaryValue = *v;
            if (const Json* v = item.find("status"); v && v->type == Json::Type::Number) {
                account.status = std::clamp(static_cast<int>(v->number), 0, 3);
            }
            state.accounts.push_back(std::move(account));
        }
    }
    if (const std::string* v = stringField(root, "selectedAccountId")) {
        state.selectedAccountId = *v;
    }
    if (!parseDetail(root, state.detail, err)) return false;
    if (!parseHistory(root, state.history, err)) return false;
    if (!parseSettings(root, state.settings, err)) return false;

    out = std::move(state);
    return true;
}

bool applyUiStateJson(const std::string& json, UiStateStore& store, std::string* error) {
    UiState state;
    if (!parseUiStateJson(json, state, error)) return false;
    store.set(std::move(state));
    return true;
}

std::string uiStateToJson(const UiState& state) {
    std::string out = "{";
    out += "\"revision\":" + std::to_string(state.revision);
    out += ",\"refreshing\":";
    out += state.refreshing ? "true" : "false";
    out += ",\"lastRefreshText\":" + escapeJson(state.lastRefreshText);
    out += ",\"selectedAccountId\":" + escapeJson(state.selectedAccountId);
    out += ",\"accounts\":[";
    for (size_t i = 0; i < state.accounts.size(); ++i) {
        const UiAccount& a = state.accounts[i];
        if (i) out += ",";
        out += "{\"id\":" + escapeJson(a.id);
        out += ",\"platform\":" + escapeJson(a.platform);
        out += ",\"alias\":" + escapeJson(a.alias);
        out += ",\"primaryValue\":" + escapeJson(a.primaryValue);
        out += ",\"secondaryValue\":" + escapeJson(a.secondaryValue);
        out += ",\"status\":" + std::to_string(a.status) + "}";
    }
    out += "]";
    out += ",\"detail\":";
    if (state.detail.present) {
        const UiDetail& d = state.detail;
        out += "{\"accountId\":" + escapeJson(d.accountId);
        out += ",\"platform\":" + escapeJson(d.platform);
        out += ",\"alias\":" + escapeJson(d.alias);
        out += ",\"status\":" + std::to_string(d.status);
        out += ",\"consoleUrl\":" + escapeJson(d.consoleUrl);
        out += ",\"sourceNote\":" + escapeJson(d.sourceNote);
        out += ",\"lastRefreshText\":" + escapeJson(d.lastRefreshText);
        out += ",\"errorText\":" + escapeJson(d.errorText);
        out += ",\"balances\":[";
        for (size_t i = 0; i < d.balances.size(); ++i) {
            const UiBalance& b = d.balances[i];
            if (i) out += ",";
            out += "{\"currency\":" + escapeJson(b.currency);
            out += ",\"total\":" + escapeJson(b.total);
            out += ",\"granted\":" + escapeJson(b.granted);
            out += ",\"toppedUp\":" + escapeJson(b.toppedUp) + "}";
        }
        out += "],\"windows\":[";
        for (size_t i = 0; i < d.windows.size(); ++i) {
            const UiWindow& w = d.windows[i];
            if (i) out += ",";
            out += "{\"label\":" + escapeJson(w.label);
            out += ",\"remainingPercent\":" + numberToString(w.remainingPercent);
            out += ",\"resetText\":" + escapeJson(w.resetText) + "}";
        }
        out += "]}";
    } else {
        out += "null";
    }
    out += ",\"history\":";
    if (state.history.present) {
        const UiHistory& h = state.history;
        out += "{\"accountId\":" + escapeJson(h.accountId);
        out += ",\"rangeDays\":" + std::to_string(h.rangeDays);
        out += ",\"currency\":" + escapeJson(h.currency);
        out += ",\"points\":[";
        for (size_t i = 0; i < h.points.size(); ++i) {
            if (i) out += ",";
            out += "{\"t\":" + std::to_string(h.points[i].t);
            out += ",\"v\":" + numberToString(h.points[i].value) + "}";
        }
        out += "],\"averagePerDay\":";
        out += h.hasAverage ? numberToString(h.averagePerDay) : "null";
        out += ",\"estimatedDaysRemaining\":";
        out += h.hasEstimate ? numberToString(h.estimatedDaysRemaining) : "null";
        out += "}";
    } else {
        out += "null";
    }
    out += ",\"settings\":";
    if (state.settings.present) {
        const UiSettings& s = state.settings;
        out += "{\"refreshIntervalMinutes\":" + std::to_string(s.refreshIntervalMinutes);
        out += ",\"alertThresholdPercent\":" + numberToString(s.alertThresholdPercent);
        out += ",\"alertEnabled\":";
        out += s.alertEnabled ? "true" : "false";
        out += ",\"overlayOpacity\":" + numberToString(s.overlayOpacity);
        out += ",\"bootAutoStart\":";
        out += s.bootAutoStart ? "true" : "false";
        out += ",\"preventScreenshot\":";
        out += s.preventScreenshot ? "true" : "false";
        out += ",\"introAnimation\":";
        out += s.introAnimation ? "true" : "false";
        out += "}";
    } else {
        out += "null";
    }
    out += "}";
    return out;
}

const char* eventTypeName(UiEventType type) {
    switch (type) {
    case UiEventType::PageChanged: return "page_changed";
    case UiEventType::AccountSelected: return "account_selected";
    case UiEventType::RefreshRequested: return "refresh_requested";
    case UiEventType::ToggleChanged: return "toggle_changed";
    case UiEventType::SliderChanged: return "slider_changed";
    case UiEventType::SearchRequested: return "search_requested";
    case UiEventType::CloseRequested: return "close_requested";
    case UiEventType::PaletteChanged: return "palette_changed";
    case UiEventType::LanguageChanged: return "language_changed";
    case UiEventType::ResetRequested: return "reset_requested";
    case UiEventType::SettingsChanged: return "settings_changed";
    case UiEventType::PanelCentered: return "panel_centered";
    case UiEventType::OverlayHideRequested: return "overlay_hide_requested";
    case UiEventType::AccountManageRequested: return "account_manage_requested";
    case UiEventType::OpenConsoleRequested: return "open_console_requested";
    case UiEventType::HistoryRangeChanged: return "history_range_changed";
    case UiEventType::AccountAddRequested: return "account_add_requested";
    }
    return "unknown";
}

std::string eventsToJson(const std::vector<UiEvent>& events) {
    std::string out = "[";
    for (size_t i = 0; i < events.size(); ++i) {
        const UiEvent& e = events[i];
        if (i) out += ",";
        out += "{\"type\":" + escapeJson(eventTypeName(e.type));
        out += ",\"target\":" + escapeJson(e.target);
        out += ",\"value\":" + numberToString(e.value);
        out += ",\"text\":" + escapeJson(e.text);
        out += "}";
    }
    out += "]";
    return out;
}

} // namespace quota
