// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "AgentProcessDetector.h"

#include <tlhelp32.h>
#include <optional>
#include <queue>
#include <unordered_set>

namespace TerminalApp::AgentDetection
{
    namespace
    {
        uint64_t GetProcessCreationTime(const DWORD pid) noexcept
        {
            const wil::unique_handle process{ OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid) };
            if (!process)
            {
                return 0;
            }

            FILETIME creationTime{};
            FILETIME exitTime{};
            FILETIME kernelTime{};
            FILETIME userTime{};
            if (!GetProcessTimes(process.get(), &creationTime, &exitTime, &kernelTime, &userTime))
            {
                return 0;
            }

            return (static_cast<uint64_t>(creationTime.dwHighDateTime) << 32) | creationTime.dwLowDateTime;
        }
    }

    std::wstring_view MatchAgentName(const std::wstring_view exeName) noexcept
    {
        if (til::equals_insensitive_ascii(exeName, L"codex.exe"))
        {
            return L"codex";
        }
        if (til::equals_insensitive_ascii(exeName, L"agy.exe"))
        {
            return L"agy";
        }
        if (til::equals_insensitive_ascii(exeName, L"grok.exe"))
        {
            return L"grok";
        }
        return {};
    }

    std::unordered_map<DWORD, std::vector<ProcessNode>> BuildChildrenMap(
        const std::vector<ProcessNode>& processes)
    {
        std::unordered_map<DWORD, std::vector<ProcessNode>> childrenByParent;
        childrenByParent.reserve(processes.size());

        for (const auto& node : processes)
        {
            if (node.pid != 0)
            {
                childrenByParent[node.parentPid].push_back(node);
            }
        }

        return childrenByParent;
    }

    std::wstring FindActiveAgentForRoot(
        const std::unordered_map<DWORD, std::vector<ProcessNode>>& childrenByParent,
        const DWORD rootPid,
        const std::function<uint64_t(DWORD)>& getCreationTime)
    {
        if (rootPid == 0)
        {
            return {};
        }

        struct QueueEntry
        {
            const ProcessNode* node{ nullptr };
            size_t depth{ 0 };
        };

        std::unordered_set<DWORD> visited;
        visited.insert(rootPid);

        std::queue<QueueEntry> pending;
        const auto enqueueChildren = [&](const DWORD parentPid, const size_t nextDepth) {
            const auto it = childrenByParent.find(parentPid);
            if (it == childrenByParent.end())
            {
                return;
            }
            for (const auto& child : it->second)
            {
                if (visited.insert(child.pid).second)
                {
                    pending.push({ &child, nextDepth });
                }
            }
        };

        enqueueChildren(rootPid, 1);

        std::wstring_view bestName;
        size_t bestDepth{ 0 };
        DWORD bestPid{ 0 };
        std::optional<uint64_t> bestCreationTime;

        while (!pending.empty())
        {
            const auto current = pending.front();
            pending.pop();

            if (!current.node)
            {
                continue;
            }

            if (const auto agentName = MatchAgentName(current.node->exeName); !agentName.empty())
            {
                bool isBetter = false;
                std::optional<uint64_t> candidateCreationTime;

                if (bestName.empty() || current.depth > bestDepth)
                {
                    isBetter = true;
                }
                else if (current.depth == bestDepth)
                {
                    if (getCreationTime)
                    {
                        if (!bestCreationTime.has_value())
                        {
                            bestCreationTime = getCreationTime(bestPid);
                        }
                        candidateCreationTime = getCreationTime(current.node->pid);
                        if (*candidateCreationTime != 0 && *bestCreationTime != 0 && *candidateCreationTime != *bestCreationTime)
                        {
                            isBetter = *candidateCreationTime > *bestCreationTime;
                        }
                        else
                        {
                            isBetter = current.node->pid > bestPid;
                        }
                    }
                    else
                    {
                        isBetter = current.node->pid > bestPid;
                    }
                }

                if (isBetter)
                {
                    bestName = agentName;
                    bestDepth = current.depth;
                    bestPid = current.node->pid;
                    bestCreationTime = candidateCreationTime;
                }
            }

            enqueueChildren(current.node->pid, current.depth + 1);
        }

        return std::wstring{ bestName };
    }

    std::vector<std::wstring> DetectAgentsForRoots(const std::vector<DWORD>& rootPids)
    {
        std::vector<std::wstring> results(rootPids.size());

        bool hasAnyRoot = false;
        for (const auto pid : rootPids)
        {
            if (pid != 0)
            {
                hasAnyRoot = true;
                break;
            }
        }
        if (!hasAnyRoot)
        {
            return results;
        }

        const HANDLE rawSnapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (rawSnapshot == INVALID_HANDLE_VALUE)
        {
            return results;
        }
        const wil::unique_handle snapshot{ rawSnapshot };

        std::vector<ProcessNode> processes;
        PROCESSENTRY32W entry{};
        entry.dwSize = sizeof(entry);

        if (Process32FirstW(snapshot.get(), &entry))
        {
            do
            {
                processes.push_back({ entry.th32ProcessID, entry.th32ParentProcessID, entry.szExeFile });
            } while (Process32NextW(snapshot.get(), &entry));
        }

        const auto childrenByParent = BuildChildrenMap(processes);
        const auto getTime = [](const DWORD pid) { return GetProcessCreationTime(pid); };

        for (size_t i = 0; i < rootPids.size(); ++i)
        {
            if (rootPids[i] != 0)
            {
                results[i] = FindActiveAgentForRoot(childrenByParent, rootPids[i], getTime);
            }
        }

        return results;
    }
}
