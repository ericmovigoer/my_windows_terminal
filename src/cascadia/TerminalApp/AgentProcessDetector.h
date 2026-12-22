// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace TerminalApp::AgentDetection
{
    struct ProcessNode
    {
        DWORD pid{ 0 };
        DWORD parentPid{ 0 };
        std::wstring exeName;
    };

    std::wstring_view MatchAgentName(std::wstring_view exeName) noexcept;

    std::unordered_map<DWORD, std::vector<ProcessNode>> BuildChildrenMap(
        const std::vector<ProcessNode>& processes);

    std::wstring FindActiveAgentForRoot(
        const std::unordered_map<DWORD, std::vector<ProcessNode>>& childrenByParent,
        DWORD rootPid,
        const std::function<uint64_t(DWORD)>& getCreationTime = nullptr);

    std::vector<std::wstring> DetectAgentsForRoots(const std::vector<DWORD>& rootPids);
}
