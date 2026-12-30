#pragma once

namespace quota {

// 阶段②临时假数据：真实数据接入前用于驱动总览面板。
const char* fakeUiStateJson();

// 仅当还没有任何状态被推送过时注入假数据；返回是否注入。
bool seedFakeUiStateIfEmpty();

} // namespace quota
