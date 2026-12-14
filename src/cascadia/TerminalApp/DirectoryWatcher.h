// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#pragma once

#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <vector>

namespace winrt::TerminalApp::implementation
{
    // 基于 IOCP 的轻量级目录监听器：
    // 仅监听显式注册的目录（bWatchSubtree = FALSE），200ms 防抖合并后通知变更目录列表。
    class DirectoryWatcher final
    {
    public:
        using ChangeCallback = std::function<void(std::vector<std::wstring>)>;

        explicit DirectoryWatcher(ChangeCallback callback);
        ~DirectoryWatcher();

        DirectoryWatcher(const DirectoryWatcher&) = delete;
        DirectoryWatcher& operator=(const DirectoryWatcher&) = delete;

        void WatchDirectory(std::wstring_view directoryPath);
        void UnwatchDirectory(std::wstring_view directoryPath);
        void Clear();
        void Stop();

    private:
        struct WatchEntry
        {
            static constexpr DWORD BufferSize = 16 * 1024;

            std::wstring key;
            std::wstring path;
            wil::unique_hfile handle;
            OVERLAPPED overlapped{};
            std::vector<BYTE> buffer = std::vector<BYTE>(BufferSize);
            bool active{ true };
            bool pendingIo{ false };
        };

        static std::wstring _makeKey(std::wstring_view normalizedPath);
        void _ensureWorkerStarted();
        bool _issueReadLocked(WatchEntry& entry);
        void _workerLoop();
        void _markDirtyLocked(const std::wstring& path);
        void _flushDirty();

        static constexpr ULONG_PTR StopCompletionKey = 1;
        static constexpr ULONG_PTR WakeCompletionKey = 2;
        static constexpr std::chrono::milliseconds DebounceInterval{ 200 };

        ChangeCallback _callback;
        std::mutex _mutex;
        wil::unique_handle _iocp;
        std::thread _worker;
        bool _stopping{ false };

        std::unordered_map<std::wstring, std::unique_ptr<WatchEntry>> _entries;
        std::vector<std::unique_ptr<WatchEntry>> _retiredEntries;
        std::unordered_map<std::wstring, std::wstring> _dirtyDirectories;
        std::chrono::steady_clock::time_point _lastChangeTime{};
    };
}
