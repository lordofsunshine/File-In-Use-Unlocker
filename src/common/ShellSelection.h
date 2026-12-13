#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace fur {

struct ExplorerState {
    std::vector<std::wstring> selected;
    bool truncated = false;
};

bool CollectExplorerState(ExplorerState& state);
std::vector<std::wstring> ResolveTargets(const ExplorerState& state, const std::vector<std::wstring>& texts);

}
