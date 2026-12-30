#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace quota {

// 账号状态：总览卡片状态点（正常青绿 / 偏低琥珀 / 告警玫红 / 失效灰）
enum class AccountStatus : int {
    Normal = 0,
    Low = 1,
    Alert = 2,
    Invalid = 3,
};

// 总览页单张账号卡片。字段都是已格式化的展示文本，原生层不做业务计算。
struct UiAccount {
    std::string id;
    std::string platform;
    std::string alias;
    std::string primaryValue;
    std::string secondaryValue;
    int status = 0; // AccountStatus
};

struct UiBalance {
    std::string currency;
    std::string total;
    std::string granted;
    std::string toppedUp;
};

struct UiWindow {
    std::string label;
    double remainingPercent = -1.0;
    std::string resetText;
};

// 平台详情页数据（已由 Kotlin 格式化/计算，原生只渲染）。
struct UiDetail {
    bool present = false;
    std::string accountId;
    std::string platform;
    std::string alias;
    int status = 3;
    std::string consoleUrl;
    std::string sourceNote;
    std::string lastRefreshText;
    std::string errorText;
    std::vector<UiBalance> balances;
    std::vector<UiWindow> windows;
};

struct UiHistoryPoint {
    long long t = 0;
    double value = 0;
};

// 历史页数据：原始点 + 日均消耗/预计可用天数（数据不足时为空）。
struct UiHistory {
    bool present = false;
    std::string accountId;
    int rangeDays = 7;
    std::string currency;
    std::vector<UiHistoryPoint> points;
    bool hasAverage = false;
    double averagePerDay = 0;
    bool hasEstimate = false;
    double estimatedDaysRemaining = 0;
};

// 悬浮面板设置页数据（Kotlin DataStore 推送，原生只渲染并上报修改事件）。
struct UiSettings {
    bool present = false;
    int refreshIntervalMinutes = 5;
    double alertThresholdPercent = 15;
    bool alertEnabled = true;
    double overlayOpacity = 1.0;
    bool bootAutoStart = false;
    bool preventScreenshot = false;
    bool introAnimation = true;
};

// Kotlin 业务层推给原生层的不可变视图快照。
struct UiState {
    uint64_t revision = 0;
    bool refreshing = false;
    std::string lastRefreshText;
    std::string selectedAccountId;
    std::vector<UiAccount> accounts;
    UiDetail detail;
    UiHistory history;
    UiSettings settings;
};

// 原生层 → Kotlin 的事件类型（JSON 中映射为稳定字符串名）。
enum class UiEventType : int {
    PageChanged = 0,
    AccountSelected = 1,
    RefreshRequested = 2,
    ToggleChanged = 3,
    SliderChanged = 4,
    SearchRequested = 5,
    CloseRequested = 6,
    PaletteChanged = 7,
    LanguageChanged = 8,
    ResetRequested = 9,
    SettingsChanged = 10,
    PanelCentered = 11,
    OverlayHideRequested = 12,
    AccountManageRequested = 13,
    OpenConsoleRequested = 14,
    HistoryRangeChanged = 15,
    AccountAddRequested = 16,
};

// 事件负载：type + 可选的控件/账号标识 + 数值 + 文本（后续输入回填预留）。
struct UiEvent {
    UiEventType type = UiEventType::PageChanged;
    std::string target;
    double value = 0;
    std::string text;
};

} // namespace quota
