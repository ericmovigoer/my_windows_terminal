// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "FileTreeOperations.h"

#include <algorithm>
#include <filesystem>
#include <dwrite_3.h>
#include <objbase.h>
#include <shlobj.h>
#include <shobjidl.h>

namespace winrt::TerminalApp::implementation
{
    namespace
    {
        struct ScopedClipboard
        {
            explicit ScopedClipboard(HWND ownerHwnd) noexcept
            {
                for (int attempt = 0; attempt < 10; ++attempt)
                {
                    if (OpenClipboard(ownerHwnd))
                    {
                        _isOpen = true;
                        break;
                    }
                    Sleep(10);
                }
            }

            ~ScopedClipboard() noexcept
            {
                if (_isOpen)
                {
                    CloseClipboard();
                }
            }

            ScopedClipboard(const ScopedClipboard&) = delete;
            ScopedClipboard& operator=(const ScopedClipboard&) = delete;

            explicit operator bool() const noexcept
            {
                return _isOpen;
            }

        private:
            bool _isOpen{ false };
        };

        struct ScopedStaCom
        {
            ScopedStaCom() noexcept
            {
                const auto hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
                _shouldUninit = SUCCEEDED(hr);
            }

            ~ScopedStaCom() noexcept
            {
                if (_shouldUninit)
                {
                    CoUninitialize();
                }
            }

            ScopedStaCom(const ScopedStaCom&) = delete;
            ScopedStaCom& operator=(const ScopedStaCom&) = delete;

        private:
            bool _shouldUninit{ false };
        };

        int CompareNaturalIgnoreCase(std::wstring_view a, std::wstring_view b) noexcept
        {
            const auto result = CompareStringEx(
                LOCALE_NAME_USER_DEFAULT,
                NORM_IGNORECASE | SORT_DIGITSASNUMBERS,
                a.data(),
                gsl::narrow_cast<int>(a.size()),
                b.data(),
                gsl::narrow_cast<int>(b.size()),
                nullptr,
                nullptr,
                0);
            if (result != 0)
            {
                return result - CSTR_EQUAL;
            }
            return CompareStringOrdinal(
                       a.data(),
                       gsl::narrow_cast<int>(a.size()),
                       b.data(),
                       gsl::narrow_cast<int>(b.size()),
                       TRUE) -
                   CSTR_EQUAL;
        }

        void AppendUniqueDirectory(std::vector<std::wstring>& dirs, std::wstring_view dir)
        {
            const auto normalized = FileTreeOperations::NormalizePath(dir);
            if (normalized.empty())
            {
                return;
            }
            for (const auto& existing : dirs)
            {
                if (FileTreeOperations::PathsEqual(existing, normalized))
                {
                    return;
                }
            }
            dirs.push_back(normalized);
        }

        bool RunFileOperationCopyOrMove(const std::vector<std::wstring>& sources,
                                        const std::wstring& targetDir,
                                        const bool isMove,
                                        const bool renameOnCollision,
                                        HWND ownerHwnd,
                                        bool& outAnyAborted) noexcept
        {
            outAnyAborted = false;
            if (sources.empty())
            {
                return true;
            }

            try
            {
                wil::com_ptr<IFileOperation> fileOp;
                if (FAILED(CoCreateInstance(CLSID_FileOperation, nullptr, CLSCTX_ALL, IID_PPV_ARGS(fileOp.put()))))
                {
                    return false;
                }

                if (ownerHwnd)
                {
                    LOG_IF_FAILED(fileOp->SetOwnerWindow(ownerHwnd));
                }

                DWORD flags = FOF_ALLOWUNDO | FOFX_ADDUNDORECORD;
                if (renameOnCollision)
                {
                    flags |= FOF_RENAMEONCOLLISION;
                }
                if (FAILED(fileOp->SetOperationFlags(flags)))
                {
                    return false;
                }

                wil::com_ptr<IShellItem> destFolder;
                if (FAILED(SHCreateItemFromParsingName(targetDir.c_str(), nullptr, IID_PPV_ARGS(destFolder.put()))))
                {
                    return false;
                }

                bool queuedAny = false;
                for (const auto& src : sources)
                {
                    wil::com_ptr<IShellItem> srcItem;
                    if (FAILED(SHCreateItemFromParsingName(src.c_str(), nullptr, IID_PPV_ARGS(srcItem.put()))))
                    {
                        continue;
                    }

                    const HRESULT queueHr = isMove ?
                                                fileOp->MoveItem(srcItem.get(), destFolder.get(), nullptr, nullptr) :
                                                fileOp->CopyItem(srcItem.get(), destFolder.get(), nullptr, nullptr);
                    if (SUCCEEDED(queueHr))
                    {
                        queuedAny = true;
                    }
                }

                if (!queuedAny)
                {
                    return false;
                }

                const HRESULT perfHr = fileOp->PerformOperations();
                BOOL aborted = FALSE;
                if (SUCCEEDED(fileOp->GetAnyOperationsAborted(&aborted)))
                {
                    outAnyAborted = (aborted != FALSE);
                }
                return SUCCEEDED(perfHr) && !outAnyAborted;
            }
            CATCH_LOG();
            return false;
        }
    }

    std::wstring FileTreeOperations::NormalizePath(std::wstring_view rawPath)
    {
        if (rawPath.empty())
        {
            return {};
        }

        try
        {
            const auto fsPath = std::filesystem::path{ rawPath }.lexically_normal();
            auto normalized = fsPath.native();
            if (normalized.empty())
            {
                return {};
            }

            const auto rootLen = fsPath.root_path().native().size();
            while (normalized.size() > rootLen && (normalized.back() == L'\\' || normalized.back() == L'/'))
            {
                normalized.pop_back();
            }

            if (normalized.size() == 2 && normalized[1] == L':')
            {
                normalized.push_back(L'\\');
            }

            return normalized;
        }
        CATCH_LOG();
        return {};
    }

    bool FileTreeOperations::PathsEqual(std::wstring_view a, std::wstring_view b) noexcept
    {
        if (a.empty() && b.empty())
        {
            return true;
        }
        if (a.empty() || b.empty())
        {
            return false;
        }
        return CompareStringOrdinal(
                   a.data(),
                   gsl::narrow_cast<int>(a.size()),
                   b.data(),
                   gsl::narrow_cast<int>(b.size()),
                   TRUE) == CSTR_EQUAL;
    }

    bool FileTreeOperations::IsSameOrChildPath(std::wstring_view ancestorPath, std::wstring_view candidatePath)
    {
        const auto ancestor = NormalizePath(ancestorPath);
        const auto candidate = NormalizePath(candidatePath);
        if (ancestor.empty() || candidate.empty())
        {
            return false;
        }

        if (PathsEqual(ancestor, candidate))
        {
            return true;
        }

        if (candidate.size() <= ancestor.size())
        {
            return false;
        }

        if (!PathsEqual(std::wstring_view{ candidate }.substr(0, ancestor.size()), ancestor))
        {
            return false;
        }

        if (ancestor.back() == L'\\')
        {
            return true;
        }

        return candidate[ancestor.size()] == L'\\' || candidate[ancestor.size()] == L'/';
    }

    std::wstring FileTreeOperations::GetParentDirectory(std::wstring_view path)
    {
        const auto normalized = NormalizePath(path);
        if (normalized.empty())
        {
            return {};
        }

        try
        {
            const auto parent = std::filesystem::path{ normalized }.parent_path();
            if (parent.empty())
            {
                return {};
            }
            return NormalizePath(parent.native());
        }
        CATCH_LOG();
        return {};
    }

    std::vector<FileTreeEntry> FileTreeOperations::EnumerateDirectory(std::wstring_view directoryPath)
    {
        std::vector<FileTreeEntry> entries;
        const auto normalizedDir = NormalizePath(directoryPath);
        if (normalizedDir.empty())
        {
            return entries;
        }

        std::wstring searchPattern = normalizedDir;
        if (searchPattern.back() != L'\\')
        {
            searchPattern.push_back(L'\\');
        }
        searchPattern.push_back(L'*');

        WIN32_FIND_DATAW findData{};
        wil::unique_hfind findHandle{
            FindFirstFileExW(
                searchPattern.c_str(),
                FindExInfoBasic,
                &findData,
                FindExSearchNameMatch,
                nullptr,
                FIND_FIRST_EX_LARGE_FETCH)
        };
        if (!findHandle)
        {
            return entries;
        }

        do
        {
            const std::wstring_view name{ findData.cFileName };
            if (name == L"." || name == L"..")
            {
                continue;
            }

            // 仅过滤系统文件（同时排除受保护系统联接点），保留 .git 等普通隐藏文件/文件夹
            if ((findData.dwFileAttributes & FILE_ATTRIBUTE_SYSTEM) != 0)
            {
                continue;
            }

            std::wstring fullPath = normalizedDir;
            if (fullPath.back() != L'\\')
            {
                fullPath.push_back(L'\\');
            }
            fullPath.append(name);

            FileTreeEntry entry;
            entry.displayName.assign(name);
            entry.fullPath = std::move(fullPath);
            entry.isDirectory = (findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
            entry.isHidden = (findData.dwFileAttributes & FILE_ATTRIBUTE_HIDDEN) != 0;
            entries.push_back(std::move(entry));
        } while (FindNextFileW(findHandle.get(), &findData));

        std::sort(entries.begin(), entries.end(), [](const FileTreeEntry& lhs, const FileTreeEntry& rhs) {
            if (lhs.isDirectory != rhs.isDirectory)
            {
                return lhs.isDirectory;
            }
            return CompareNaturalIgnoreCase(lhs.displayName, rhs.displayName) < 0;
        });

        return entries;
    }

    bool FileTreeOperations::OpenFileWithDefaultApp(std::wstring_view filePath, HWND ownerHwnd) noexcept
    {
        try
        {
            const auto normalized = NormalizePath(filePath);
            if (normalized.empty())
            {
                return false;
            }

            const auto parentDir = GetParentDirectory(normalized);
            SHELLEXECUTEINFOW info{};
            info.cbSize = sizeof(info);
            info.hwnd = ownerHwnd;
            info.lpVerb = L"open";
            info.lpFile = normalized.c_str();
            info.lpDirectory = parentDir.empty() ? nullptr : parentDir.c_str();
            info.nShow = SW_SHOWNORMAL;

            return ShellExecuteExW(&info) != FALSE;
        }
        CATCH_LOG();
        return false;
    }

    bool FileTreeOperations::WritePathToClipboard(std::wstring_view path, const bool isCut, HWND ownerHwnd, DWORD& outSequenceNumber) noexcept
    {
        outSequenceNumber = 0;
        try
        {
            const auto normalized = NormalizePath(path);
            if (normalized.empty())
            {
                return false;
            }

            ScopedClipboard clipboard{ ownerHwnd };
            if (!clipboard)
            {
                return false;
            }

            if (!EmptyClipboard())
            {
                return false;
            }

            // 1. 写入 CF_HDROP
            const size_t pathCharsWithDoubleNull = normalized.size() + 2;
            const size_t totalBytes = sizeof(DROPFILES) + pathCharsWithDoubleNull * sizeof(wchar_t);
            wil::unique_hglobal hDrop{ GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, totalBytes) };
            if (!hDrop)
            {
                return false;
            }

            {
                auto* dropFiles = static_cast<DROPFILES*>(GlobalLock(hDrop.get()));
                if (!dropFiles)
                {
                    return false;
                }
                dropFiles->pFiles = sizeof(DROPFILES);
                dropFiles->fWide = TRUE;

                auto* dest = reinterpret_cast<wchar_t*>(reinterpret_cast<BYTE*>(dropFiles) + sizeof(DROPFILES));
                wmemcpy(dest, normalized.data(), normalized.size());
                dest[normalized.size()] = L'\0';
                dest[normalized.size() + 1] = L'\0';

                GlobalUnlock(hDrop.get());
            }

            if (!SetClipboardData(CF_HDROP, hDrop.get()))
            {
                return false;
            }
            // 系统已接管 hDrop 所有权
            std::ignore = hDrop.release();

            // 2. 写入 Preferred DropEffect（区分复制 / 剪切，并与资源管理器互通）
            const UINT dropEffectFormat = RegisterClipboardFormatW(CFSTR_PREFERREDDROPEFFECT);
            if (dropEffectFormat != 0)
            {
                wil::unique_hglobal hEffect{ GlobalAlloc(GMEM_MOVEABLE, sizeof(DWORD)) };
                if (hEffect)
                {
                    if (auto* effectPtr = static_cast<DWORD*>(GlobalLock(hEffect.get())))
                    {
                        *effectPtr = isCut ? DROPEFFECT_MOVE : DROPEFFECT_COPY;
                        GlobalUnlock(hEffect.get());

                        if (SetClipboardData(dropEffectFormat, hEffect.get()))
                        {
                            std::ignore = hEffect.release();
                        }
                    }
                }
            }

            outSequenceNumber = GetClipboardSequenceNumber();
            return true;
        }
        CATCH_LOG();
        return false;
    }

    bool FileTreeOperations::HasClipboardFiles() noexcept
    {
        return IsClipboardFormatAvailable(CF_HDROP) != FALSE;
    }

    ClipboardFilePayload FileTreeOperations::ReadFilesFromClipboard(HWND ownerHwnd) noexcept
    {
        ClipboardFilePayload payload{};
        try
        {
            if (!HasClipboardFiles())
            {
                return payload;
            }

            ScopedClipboard clipboard{ ownerHwnd };
            if (!clipboard)
            {
                return payload;
            }

            payload.sequenceNumber = GetClipboardSequenceNumber();

            if (const auto hDrop = static_cast<HDROP>(GetClipboardData(CF_HDROP)))
            {
                const UINT fileCount = DragQueryFileW(hDrop, 0xFFFFFFFF, nullptr, 0);
                payload.paths.reserve(fileCount);
                for (UINT i = 0; i < fileCount; ++i)
                {
                    const UINT charsNeeded = DragQueryFileW(hDrop, i, nullptr, 0);
                    if (charsNeeded == 0)
                    {
                        continue;
                    }
                    std::wstring buffer(charsNeeded, L'\0');
                    if (DragQueryFileW(hDrop, i, buffer.data(), charsNeeded + 1) > 0)
                    {
                        auto normalized = NormalizePath(buffer);
                        if (!normalized.empty())
                        {
                            payload.paths.push_back(std::move(normalized));
                        }
                    }
                }
            }

            const UINT dropEffectFormat = RegisterClipboardFormatW(CFSTR_PREFERREDDROPEFFECT);
            if (dropEffectFormat != 0)
            {
                if (const auto hEffect = GetClipboardData(dropEffectFormat))
                {
                    if (const auto* effectPtr = static_cast<const DWORD*>(GlobalLock(hEffect)))
                    {
                        payload.isMove = ((*effectPtr) & DROPEFFECT_MOVE) != 0;
                        GlobalUnlock(hEffect);
                    }
                }
            }
        }
        CATCH_LOG();
        return payload;
    }

    void FileTreeOperations::ClearClipboardIfSequenceMatches(HWND ownerHwnd, const DWORD expectedSequenceNumber) noexcept
    {
        if (expectedSequenceNumber == 0 || GetClipboardSequenceNumber() != expectedSequenceNumber)
        {
            return;
        }

        ScopedClipboard clipboard{ ownerHwnd };
        if (clipboard && GetClipboardSequenceNumber() == expectedSequenceNumber)
        {
            EmptyClipboard();
        }
    }

    PasteOperationResult FileTreeOperations::PasteFilesBlocking(const std::vector<std::wstring>& sourcePaths,
                                                                std::wstring_view targetDirectory,
                                                                const bool isMove,
                                                                HWND ownerHwnd,
                                                                const DWORD expectedClipboardSequence) noexcept
    {
        PasteOperationResult result{};
        try
        {
            const auto targetDir = NormalizePath(targetDirectory);
            if (targetDir.empty() || sourcePaths.empty())
            {
                return result;
            }

            const DWORD targetAttr = GetFileAttributesW(targetDir.c_str());
            if (targetAttr == INVALID_FILE_ATTRIBUTES || (targetAttr & FILE_ATTRIBUTE_DIRECTORY) == 0)
            {
                return result;
            }

            std::vector<std::wstring> sameDirCopySources;
            std::vector<std::wstring> crossDirSources;

            for (const auto& rawSrc : sourcePaths)
            {
                const auto src = NormalizePath(rawSrc);
                if (src.empty())
                {
                    continue;
                }

                const DWORD srcAttr = GetFileAttributesW(src.c_str());
                if (srcAttr == INVALID_FILE_ATTRIBUTES)
                {
                    continue;
                }

                // 禁止将文件夹复制或移动到自身或其子目录中
                if ((srcAttr & FILE_ATTRIBUTE_DIRECTORY) != 0 && IsSameOrChildPath(src, targetDir))
                {
                    continue;
                }

                const auto srcParent = GetParentDirectory(src);
                const bool isSameParent = !srcParent.empty() && PathsEqual(srcParent, targetDir);

                if (isSameParent)
                {
                    if (isMove)
                    {
                        // 剪切到同一目录无需移动
                        continue;
                    }
                    sameDirCopySources.push_back(src);
                }
                else
                {
                    crossDirSources.push_back(src);
                    if (isMove && !srcParent.empty())
                    {
                        AppendUniqueDirectory(result.affectedDirectories, srcParent);
                    }
                }
            }

            if (sameDirCopySources.empty() && crossDirSources.empty())
            {
                result.succeeded = true;
                return result;
            }

            ScopedStaCom com{};

            bool ok = true;
            bool aborted = false;

            if (!sameDirCopySources.empty())
            {
                result.performedAnyOperation = true;
                bool batchAborted = false;
                if (!RunFileOperationCopyOrMove(sameDirCopySources, targetDir, false, true, ownerHwnd, batchAborted))
                {
                    ok = false;
                }
                aborted = aborted || batchAborted;
            }

            if (!crossDirSources.empty())
            {
                result.performedAnyOperation = true;
                bool batchAborted = false;
                if (!RunFileOperationCopyOrMove(crossDirSources, targetDir, isMove, false, ownerHwnd, batchAborted))
                {
                    ok = false;
                }
                aborted = aborted || batchAborted;
            }

            AppendUniqueDirectory(result.affectedDirectories, targetDir);
            result.succeeded = ok && !aborted;

            if (isMove && result.succeeded)
            {
                ClearClipboardIfSequenceMatches(ownerHwnd, expectedClipboardSequence);
            }
        }
        CATCH_LOG();
        return result;
    }

    bool FileTreeOperations::RecyclePathBlocking(std::wstring_view path, HWND ownerHwnd) noexcept
    {
        try
        {
            const auto normalized = NormalizePath(path);
            if (normalized.empty())
            {
                return false;
            }

            ScopedStaCom com{};

            wil::com_ptr<IFileOperation> fileOp;
            if (FAILED(CoCreateInstance(CLSID_FileOperation, nullptr, CLSCTX_ALL, IID_PPV_ARGS(fileOp.put()))))
            {
                return false;
            }

            if (ownerHwnd)
            {
                LOG_IF_FAILED(fileOp->SetOwnerWindow(ownerHwnd));
            }

            // UI 层已弹出确认框，此处直接安全移入回收站
            if (FAILED(fileOp->SetOperationFlags(
                    FOF_ALLOWUNDO | FOFX_RECYCLEONDELETE | FOF_NOCONFIRMATION | FOFX_EARLYFAILURE)))
            {
                return false;
            }

            wil::com_ptr<IShellItem> item;
            if (FAILED(SHCreateItemFromParsingName(normalized.c_str(), nullptr, IID_PPV_ARGS(item.put()))))
            {
                return false;
            }
            if (FAILED(fileOp->DeleteItem(item.get(), nullptr)))
            {
                return false;
            }

            const HRESULT perfHr = fileOp->PerformOperations();
            BOOL aborted = FALSE;
            if (SUCCEEDED(fileOp->GetAnyOperationsAborted(&aborted)) && aborted)
            {
                return false;
            }
            return SUCCEEDED(perfHr);
        }
        CATCH_LOG();
        return false;
    }

    std::vector<std::wstring> FileTreeOperations::EnumerateSystemFontFamilies() noexcept
    {
        std::vector<std::wstring> fonts;
        try
        {
            wil::com_ptr<IDWriteFactory> factory;
            if (FAILED(DWriteCreateFactory(
                    DWRITE_FACTORY_TYPE_SHARED,
                    __uuidof(IDWriteFactory),
                    reinterpret_cast<::IUnknown**>(factory.put()))))
            {
                return fonts;
            }

            wil::com_ptr<IDWriteFontCollection> collection;
            if (FAILED(factory->GetSystemFontCollection(collection.put(), FALSE)))
            {
                return fonts;
            }

            wchar_t localeNameBuffer[LOCALE_NAME_MAX_LENGTH]{};
            const wchar_t* userLocale = GetUserDefaultLocaleName(localeNameBuffer, LOCALE_NAME_MAX_LENGTH) ?
                                            localeNameBuffer :
                                            L"en-US";

            const UINT32 familyCount = collection->GetFontFamilyCount();
            fonts.reserve(familyCount);

            for (UINT32 i = 0; i < familyCount; ++i)
            {
                wil::com_ptr<IDWriteFontFamily> family;
                if (FAILED(collection->GetFontFamily(i, family.put())) || !family)
                {
                    continue;
                }

                wil::com_ptr<IDWriteLocalizedStrings> names;
                if (FAILED(family->GetFamilyNames(names.put())) || !names || names->GetCount() == 0)
                {
                    continue;
                }

                UINT32 index = 0;
                BOOL exists = FALSE;
                if (FAILED(names->FindLocaleName(userLocale, &index, &exists)) || !exists)
                {
                    if (FAILED(names->FindLocaleName(L"en-US", &index, &exists)) || !exists)
                    {
                        index = 0;
                    }
                }

                UINT32 length = 0;
                if (FAILED(names->GetStringLength(index, &length)) || length == 0)
                {
                    continue;
                }

                std::wstring fontName(length, L'\0');
                if (SUCCEEDED(names->GetString(index, fontName.data(), length + 1)))
                {
                    fonts.push_back(std::move(fontName));
                }
            }

            std::sort(fonts.begin(), fonts.end(), [](const std::wstring& lhs, const std::wstring& rhs) {
                return CompareNaturalIgnoreCase(lhs, rhs) < 0;
            });

            fonts.erase(
                std::unique(fonts.begin(), fonts.end(), [](const std::wstring& lhs, const std::wstring& rhs) {
                    return CompareNaturalIgnoreCase(lhs, rhs) == 0;
                }),
                fonts.end());
        }
        CATCH_LOG();
        return fonts;
    }
}
