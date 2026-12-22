// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "precomp.h"
#include "../TerminalApp/AgentProcessDetector.h"

using namespace WEX::Common;
using namespace WEX::Logging;
using namespace WEX::TestExecution;
using namespace TerminalApp::AgentDetection;

namespace TerminalAppUnitTests
{
    class AgentProcessDetectorTests
    {
        BEGIN_TEST_CLASS(AgentProcessDetectorTests)
        END_TEST_CLASS()

        TEST_METHOD(MatchAgentName_RecognizesConfiguredExecutablesCaseInsensitively);
        TEST_METHOD(FindActiveAgentForRoot_FindsDirectAndIndirectDescendants);
        TEST_METHOD(FindActiveAgentForRoot_PrefersDeepestNestedAgent);
        TEST_METHOD(FindActiveAgentForRoot_SameDepthUsesCreationTimeThenPid);
        TEST_METHOD(FindActiveAgentForRoot_HandlesCyclesSafely);
        TEST_METHOD(FindActiveAgentForRoot_IgnoresUnrelatedProcessTrees);
    };

    void AgentProcessDetectorTests::MatchAgentName_RecognizesConfiguredExecutablesCaseInsensitively()
    {
        VERIFY_ARE_EQUAL(std::wstring_view{ L"codex" }, MatchAgentName(L"codex.exe"));
        VERIFY_ARE_EQUAL(std::wstring_view{ L"codex" }, MatchAgentName(L"CODEX.EXE"));
        VERIFY_ARE_EQUAL(std::wstring_view{ L"agy" }, MatchAgentName(L"agy.exe"));
        VERIFY_ARE_EQUAL(std::wstring_view{ L"agy" }, MatchAgentName(L"Agy.Exe"));
        VERIFY_ARE_EQUAL(std::wstring_view{ L"grok" }, MatchAgentName(L"grok.exe"));
        VERIFY_ARE_EQUAL(std::wstring_view{ L"grok" }, MatchAgentName(L"GROK.exe"));

        VERIFY_IS_TRUE(MatchAgentName(L"").empty());
        VERIFY_IS_TRUE(MatchAgentName(L"powershell.exe").empty());
        VERIFY_IS_TRUE(MatchAgentName(L"node.exe").empty());
        VERIFY_IS_TRUE(MatchAgentName(L"codex-helper.exe").empty());
        VERIFY_IS_TRUE(MatchAgentName(L"agy").empty());
    }

    void AgentProcessDetectorTests::FindActiveAgentForRoot_FindsDirectAndIndirectDescendants()
    {
        const std::vector<ProcessNode> processes{
            { 100, 10, L"powershell.exe" },
            { 200, 100, L"agy.exe" },
            { 201, 200, L"cmd.exe" },
            { 202, 201, L"node.exe" },

            { 300, 10, L"pwsh.exe" },
            { 301, 300, L"cmd.exe" },
            { 302, 301, L"grok.exe" },
        };

        const auto map = BuildChildrenMap(processes);
        VERIFY_ARE_EQUAL(std::wstring{ L"agy" }, FindActiveAgentForRoot(map, 100));
        VERIFY_ARE_EQUAL(std::wstring{ L"grok" }, FindActiveAgentForRoot(map, 300));
        VERIFY_IS_TRUE(FindActiveAgentForRoot(map, 0).empty());
    }

    void AgentProcessDetectorTests::FindActiveAgentForRoot_PrefersDeepestNestedAgent()
    {
        const std::vector<ProcessNode> processes{
            { 100, 10, L"powershell.exe" },
            { 200, 100, L"agy.exe" },
            { 210, 200, L"cmd.exe" },
            { 220, 210, L"codex.exe" },
        };

        const auto map = BuildChildrenMap(processes);
        VERIFY_ARE_EQUAL(std::wstring{ L"codex" }, FindActiveAgentForRoot(map, 100));
    }

    void AgentProcessDetectorTests::FindActiveAgentForRoot_SameDepthUsesCreationTimeThenPid()
    {
        const std::vector<ProcessNode> processes{
            { 100, 10, L"powershell.exe" },
            { 200, 100, L"agy.exe" },
            { 150, 100, L"grok.exe" },
        };

        const auto map = BuildChildrenMap(processes);

        // With creation time callback, newer creation time wins even with smaller PID.
        const auto getTime = [](const DWORD pid) -> uint64_t {
            if (pid == 200)
            {
                return 1000;
            }
            if (pid == 150)
            {
                return 2000;
            }
            return 0;
        };
        VERIFY_ARE_EQUAL(std::wstring{ L"grok" }, FindActiveAgentForRoot(map, 100, getTime));

        // Without creation time callback, larger PID wins.
        VERIFY_ARE_EQUAL(std::wstring{ L"agy" }, FindActiveAgentForRoot(map, 100));
    }

    void AgentProcessDetectorTests::FindActiveAgentForRoot_HandlesCyclesSafely()
    {
        const std::vector<ProcessNode> processes{
            { 100, 300, L"powershell.exe" },
            { 200, 100, L"cmd.exe" },
            { 300, 200, L"codex.exe" },
            { 400, 200, L"node.exe" },
            { 200, 400, L"cmd.exe" },
        };

        const auto map = BuildChildrenMap(processes);
        VERIFY_ARE_EQUAL(std::wstring{ L"codex" }, FindActiveAgentForRoot(map, 100));
    }

    void AgentProcessDetectorTests::FindActiveAgentForRoot_IgnoresUnrelatedProcessTrees()
    {
        const std::vector<ProcessNode> processes{
            { 100, 10, L"powershell.exe" },
            { 101, 100, L"notepad.exe" },
            { 200, 10, L"pwsh.exe" },
            { 201, 200, L"codex.exe" },
        };

        const auto map = BuildChildrenMap(processes);
        VERIFY_IS_TRUE(FindActiveAgentForRoot(map, 100).empty());
        VERIFY_ARE_EQUAL(std::wstring{ L"codex" }, FindActiveAgentForRoot(map, 200));
    }
}
