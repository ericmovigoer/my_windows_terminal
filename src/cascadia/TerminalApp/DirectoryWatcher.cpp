// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "DirectoryWatcher.h"
#include "FileTreeOperations.h"

namespace winrt::TerminalApp::implementation
{
    DirectoryWatcher::DirectoryWatcher(ChangeCallback callback) :
        _callback{ std::move(callback) }
    {
    }

    DirectoryWatcher::~DirectoryWatcher()
    {
        Stop();
    }

    std::wstring DirectoryWatcher::_makeKey(std::wstring_view normalizedPath)
    {
        std::wstring key{ normalizedPath };
        if (!key.empty())
        {
            LCMapStringEx(
                LOCALE_NAME_INVARIANT,
                LCMAP_LOWERCASE,
                normalizedPath.data(),
                gsl::narrow_cast<int>(normalizedPath.size()),
                key.data(),
                gsl::narrow_cast<int>(key.size()),
                nullptr,
                nullptr,
                0);
        }
        return key;
    }

    void DirectoryWatcher::_ensureWorkerStarted()
    {
        if (_stopping || _iocp)
        {
            return;
        }

        _iocp.reset(CreateIoCompletionPort(INVALID_HANDLE_VALUE, nullptr, 0, 1));
        if (!_iocp)
        {
            return;
        }

        _worker = std::thread([this]() {
            _workerLoop();
        });
    }

    bool DirectoryWatcher::_issueReadLocked(WatchEntry& entry)
    {
        if (!entry.active || !entry.handle)
        {
            return false;
        }

        ZeroMemory(&entry.overlapped, sizeof(entry.overlapped));
        DWORD bytesReturned = 0;
        const BOOL ok = ReadDirectoryChangesW(
            entry.handle.get(),
            entry.buffer.data(),
            gsl::narrow_cast<DWORD>(entry.buffer.size()),
            FALSE, // 仅监听当前已展开目录的直接子项
            FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME | FILE_NOTIFY_CHANGE_ATTRIBUTES,
            &bytesReturned,
            &entry.overlapped,
            nullptr);

        if (ok)
        {
            entry.pendingIo = true;
            return true;
        }

        entry.pendingIo = false;
        return false;
    }

    void DirectoryWatcher::WatchDirectory(std::wstring_view directoryPath)
    {
        const auto normalized = FileTreeOperations::NormalizePath(directoryPath);
        if (normalized.empty())
        {
            return;
        }

        const auto key = _makeKey(normalized);

        std::scoped_lock lock{ _mutex };
        if (_stopping)
        {
            return;
        }

        if (_entries.find(key) != _entries.end())
        {
            return;
        }

        _ensureWorkerStarted();
        if (!_iocp)
        {
            return;
        }

        // 允许外部程序删除或重命名正在监听的目录，避免文件占用冲突
        wil::unique_hfile handle{
            CreateFileW(
                normalized.c_str(),
                FILE_LIST_DIRECTORY,
                FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                nullptr,
                OPEN_EXISTING,
                FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED,
                nullptr)
        };
        if (!handle)
        {
            return;
        }

        auto entry = std::make_unique<WatchEntry>();
        entry->key = key;
        entry->path = normalized;
        entry->handle = std::move(handle);

        const auto keyPtr = reinterpret_cast<ULONG_PTR>(entry.get());
        if (!CreateIoCompletionPort(entry->handle.get(), _iocp.get(), keyPtr, 0))
        {
            return;
        }

        if (!_issueReadLocked(*entry))
        {
            return;
        }

        _entries.emplace(key, std::move(entry));
    }

    void DirectoryWatcher::UnwatchDirectory(std::wstring_view directoryPath)
    {
        const auto normalized = FileTreeOperations::NormalizePath(directoryPath);
        if (normalized.empty())
        {
            return;
        }

        const auto key = _makeKey(normalized);

        std::scoped_lock lock{ _mutex };
        const auto it = _entries.find(key);
        if (it == _entries.end())
        {
            return;
        }

        auto entry = std::move(it->second);
        _entries.erase(it);

        entry->active = false;
        if (entry->pendingIo && entry->handle)
        {
            CancelIoEx(entry->handle.get(), &entry->overlapped);
            // 挂起的 OVERLAPPED 在 IOCP 收到中止完成包后安全回收
            _retiredEntries.push_back(std::move(entry));
        }
    }

    void DirectoryWatcher::Clear()
    {
        std::scoped_lock lock{ _mutex };
        for (auto& [key, entry] : _entries)
        {
            entry->active = false;
            if (entry->pendingIo && entry->handle)
            {
                CancelIoEx(entry->handle.get(), &entry->overlapped);
                _retiredEntries.push_back(std::move(entry));
            }
        }
        _entries.clear();
        _dirtyDirectories.clear();
    }

    void DirectoryWatcher::Stop()
    {
        {
            std::scoped_lock lock{ _mutex };
            if (_stopping)
            {
                return;
            }
            _stopping = true;

            for (auto& [key, entry] : _entries)
            {
                entry->active = false;
                if (entry->pendingIo && entry->handle)
                {
                    CancelIoEx(entry->handle.get(), &entry->overlapped);
                    _retiredEntries.push_back(std::move(entry));
                }
            }
            _entries.clear();
            _dirtyDirectories.clear();

            if (_iocp)
            {
                PostQueuedCompletionStatus(_iocp.get(), 0, StopCompletionKey, nullptr);
            }
        }

        if (_worker.joinable())
        {
            _worker.join();
        }

        std::scoped_lock lock{ _mutex };
        _retiredEntries.clear();
        _iocp.reset();
    }

    void DirectoryWatcher::_markDirtyLocked(const std::wstring& path)
    {
        const auto key = _makeKey(path);
        _dirtyDirectories[key] = path;
        _lastChangeTime = std::chrono::steady_clock::now();
    }

    void DirectoryWatcher::_flushDirty()
    {
        std::vector<std::wstring> changed;
        ChangeCallback callback;
        {
            std::scoped_lock lock{ _mutex };
            if (_stopping || _dirtyDirectories.empty())
            {
                return;
            }
            changed.reserve(_dirtyDirectories.size());
            for (auto& [key, path] : _dirtyDirectories)
            {
                changed.push_back(std::move(path));
            }
            _dirtyDirectories.clear();
            callback = _callback;
        }

        if (callback && !changed.empty())
        {
            try
            {
                callback(std::move(changed));
            }
            CATCH_LOG();
        }
    }

    void DirectoryWatcher::_workerLoop()
    {
        for (;;)
        {
            DWORD timeoutMs = INFINITE;
            {
                std::scoped_lock lock{ _mutex };
                if (_stopping)
                {
                    break;
                }
                if (!_dirtyDirectories.empty())
                {
                    const auto now = std::chrono::steady_clock::now();
                    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - _lastChangeTime);
                    if (elapsed >= DebounceInterval)
                    {
                        timeoutMs = 0;
                    }
                    else
                    {
                        timeoutMs = gsl::narrow_cast<DWORD>((DebounceInterval - elapsed).count());
                    }
                }
            }

            if (timeoutMs == 0)
            {
                _flushDirty();
                continue;
            }

            DWORD bytesTransferred = 0;
            ULONG_PTR completionKey = 0;
            LPOVERLAPPED overlapped = nullptr;
            const BOOL ok = GetQueuedCompletionStatus(
                _iocp.get(),
                &bytesTransferred,
                &completionKey,
                &overlapped,
                timeoutMs);

            if (!ok && overlapped == nullptr)
            {
                const DWORD err = GetLastError();
                if (err == WAIT_TIMEOUT)
                {
                    _flushDirty();
                    continue;
                }
                break;
            }

            if (completionKey == StopCompletionKey)
            {
                break;
            }

            if (completionKey == WakeCompletionKey)
            {
                continue;
            }

            auto* completedEntry = reinterpret_cast<WatchEntry*>(completionKey);
            if (!completedEntry)
            {
                continue;
            }

            std::scoped_lock lock{ _mutex };
            completedEntry->pendingIo = false;

            // 如果是已注销的监听项，完成包返回后立即回收内存与句柄
            auto retiredIt = std::find_if(_retiredEntries.begin(), _retiredEntries.end(), [completedEntry](const auto& ptr) {
                return ptr.get() == completedEntry;
            });
            if (retiredIt != _retiredEntries.end())
            {
                _retiredEntries.erase(retiredIt);
                continue;
            }

            auto activeIt = _entries.find(completedEntry->key);
            if (activeIt == _entries.end() || activeIt->second.get() != completedEntry)
            {
                continue;
            }

            if (!completedEntry->active || _stopping)
            {
                _entries.erase(activeIt);
                continue;
            }

            if (!ok)
            {
                // 目录可能已被外部删除或不可访问：通知其父目录并移除当前监听
                const auto parent = FileTreeOperations::GetParentDirectory(completedEntry->path);
                if (!parent.empty())
                {
                    _markDirtyLocked(parent);
                }
                _entries.erase(activeIt);
                continue;
            }

            _markDirtyLocked(completedEntry->path);

            // 继续下一次监听
            if (!_issueReadLocked(*completedEntry))
            {
                const auto parent = FileTreeOperations::GetParentDirectory(completedEntry->path);
                if (!parent.empty())
                {
                    _markDirtyLocked(parent);
                }
                _entries.erase(activeIt);
            }
        }
    }
}
