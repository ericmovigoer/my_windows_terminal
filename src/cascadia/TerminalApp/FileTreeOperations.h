// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace winrt::TerminalApp::implementation
{
    struct FileTreeEntry
    {
        std::wstring displayName;
        std::wstring fullPath;
        bool isDirectory{ false };
        bool isHidden{ false };
    };

    struct ClipboardFilePayload
    {
        std::vector<std::wstring> paths;
        bool isMove{ false };
        DWORD sequenceNumber{ 0 };
    };

    struct PasteOperationResult
    {
        bool succeeded{ false };
        bool performedAnyOperation{ false };
        std::vector<std::wstring> affectedDirectories;
    };

    class FileTreeOperations final
    {
    public:
        static std::wstring NormalizePath(std::wstring_view rawPath);
        static bool PathsEqual(std::wstring_view a, std::wstring_view b) noexcept;
        static bool IsSameOrChildPath(std::wstring_view ancestorPath, std::wstring_view candidatePath);
        static std::wstring GetParentDirectory(std::wstring_view path);

        // 枚举目录的直接子项：仅过滤 FILE_ATTRIBUTE_SYSTEM 系统文件，保留普通隐藏文件/文件夹；
        // 目录排在文件之前，同类内按自然不区分大小写顺序排序。
        static std::vector<FileTreeEntry> EnumerateDirectory(std::wstring_view directoryPath);

        // 使用 Windows 默认程序打开文件。
        static bool OpenFileWithDefaultApp(std::wstring_view filePath, HWND ownerHwnd) noexcept;

        // 将单个文件或文件夹写入系统剪贴板（CF_HDROP + Preferred DropEffect）。
        static bool WritePathToClipboard(std::wstring_view path, bool isCut, HWND ownerHwnd, DWORD& outSequenceNumber) noexcept;

        // 检查系统剪贴板是否包含可粘贴的文件列表（CF_HDROP）。
        static bool HasClipboardFiles() noexcept;

        // 从系统剪贴板读取文件列表与首选拖放效果（复制/剪切）。
        static ClipboardFilePayload ReadFilesFromClipboard(HWND ownerHwnd) noexcept;

        // 仅当剪贴板序列号未变化时清空剪贴板（用于剪切粘贴完成后的清理）。
        static void ClearClipboardIfSequenceMatches(HWND ownerHwnd, DWORD expectedSequenceNumber) noexcept;

        // 在调用线程执行文件复制/移动（建议在后台 STA 线程调用）。
        static PasteOperationResult PasteFilesBlocking(const std::vector<std::wstring>& sourcePaths,
                                                       std::wstring_view targetDirectory,
                                                       bool isMove,
                                                       HWND ownerHwnd,
                                                       DWORD expectedClipboardSequence) noexcept;

        // 在调用线程将文件/文件夹移入回收站（建议在后台 STA 线程调用，不弹二次确认框）。
        static bool RecyclePathBlocking(std::wstring_view path, HWND ownerHwnd) noexcept;

        // 使用 DirectWrite 枚举系统已安装字族名称（本地化优先，去重并自然排序）。
        static std::vector<std::wstring> EnumerateSystemFontFamilies() noexcept;
    };
}
