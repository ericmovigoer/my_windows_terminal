// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#pragma once

#include "FolderSidebarItem.g.h"
#include "FileTreeItem.g.h"
#include "SidebarFontOption.g.h"
#include "FolderSidebarControl.g.h"

#include "DirectoryWatcher.h"
#include "FileTreeOperations.h"

#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

namespace winrt::TerminalApp::implementation
{
    struct FolderSidebarItem : FolderSidebarItemT<FolderSidebarItem>
    {
        FolderSidebarItem(const winrt::hstring& displayName, const winrt::hstring& fullPath);

        winrt::hstring DisplayName() const noexcept { return _displayName; }
        winrt::hstring FullPath() const noexcept { return _fullPath; }

        til::property_changed_event PropertyChanged;
        WINRT_OBSERVABLE_PROPERTY(bool, IsActive, PropertyChanged.raise, false);
        WINRT_OBSERVABLE_PROPERTY(double, ItemFontSize, PropertyChanged.raise, 13.0);
        WINRT_OBSERVABLE_PROPERTY(Windows::UI::Xaml::Media::FontFamily, ItemFontFamily, PropertyChanged.raise, Windows::UI::Xaml::Media::FontFamily{ L"Segoe UI" });

    private:
        winrt::hstring _displayName;
        winrt::hstring _fullPath;
    };

    struct FileTreeItem : FileTreeItemT<FileTreeItem>
    {
        FileTreeItem(const winrt::hstring& displayName,
                     const winrt::hstring& fullPath,
                     bool isDirectory,
                     bool isHidden,
                     int32_t depth);

        winrt::hstring DisplayName() const noexcept { return _displayName; }
        winrt::hstring FullPath() const noexcept { return _fullPath; }
        bool IsDirectory() const noexcept { return _isDirectory; }
        bool IsHidden() const noexcept { return _isHidden; }
        int32_t Depth() const noexcept { return _depth; }

        bool IsExpanded() const noexcept { return _isExpanded; }
        void IsExpanded(bool value);

        bool IsCut() const noexcept { return _isCut; }
        void IsCut(bool value);

        double ItemFontSize() const noexcept { return _itemFontSize; }
        void ItemFontSize(double value);

        Windows::UI::Xaml::Media::FontFamily ItemFontFamily() const noexcept { return _itemFontFamily; }
        void ItemFontFamily(const Windows::UI::Xaml::Media::FontFamily& value);

        Windows::UI::Xaml::Thickness IndentMargin() const noexcept;
        double ItemOpacity() const noexcept;
        winrt::hstring ChevronGlyph() const noexcept;
        Windows::UI::Xaml::Visibility ChevronVisibility() const noexcept;
        winrt::hstring IconGlyph() const noexcept;
        double ChevronFontSize() const noexcept;

        til::property_changed_event PropertyChanged;

    private:
        winrt::hstring _displayName;
        winrt::hstring _fullPath;
        bool _isDirectory{ false };
        bool _isHidden{ false };
        int32_t _depth{ 0 };
        bool _isExpanded{ false };
        bool _isCut{ false };
        double _itemFontSize{ 13.0 };
        Windows::UI::Xaml::Media::FontFamily _itemFontFamily{ L"Segoe UI" };
    };

    struct SidebarFontOption : SidebarFontOptionT<SidebarFontOption>
    {
        SidebarFontOption(const winrt::hstring& displayName,
                          const winrt::hstring& familyName,
                          const Windows::UI::Xaml::Media::FontFamily& previewFontFamily);

        winrt::hstring DisplayName() const noexcept { return _displayName; }
        winrt::hstring FamilyName() const noexcept { return _familyName; }
        Windows::UI::Xaml::Media::FontFamily PreviewFontFamily() const noexcept { return _previewFontFamily; }

    private:
        winrt::hstring _displayName;
        winrt::hstring _familyName;
        Windows::UI::Xaml::Media::FontFamily _previewFontFamily{ L"Segoe UI" };
    };

    struct FolderSidebarControl : FolderSidebarControlT<FolderSidebarControl>
    {
        static constexpr double MinSidebarWidth = 140.0;
        static constexpr double MaxSidebarWidth = 500.0;
        static constexpr double DefaultSidebarWidth = 220.0;

        static constexpr double MinTreeHeight = 100.0;
        static constexpr double DefaultTreeHeight = 300.0;
        static constexpr double MinFolderListHeight = 80.0;

        static constexpr double MinSidebarFontSize = 10.0;
        static constexpr double MaxSidebarFontSize = 24.0;
        static constexpr double DefaultSidebarFontSize = 13.0;

        FolderSidebarControl();
        ~FolderSidebarControl();

        bool IsSidebarOpen() const noexcept { return _isSidebarOpen; }
        void IsSidebarOpen(bool value);

        double SidebarWidth() const noexcept { return _sidebarWidth; }
        void SidebarWidth(double value);

        double TreeHeight() const noexcept { return _treeHeight; }
        void TreeHeight(double value);

        double SidebarFontSize() const noexcept { return _sidebarFontSize; }
        void SidebarFontSize(double value);

        winrt::hstring SidebarFontFamily() const noexcept { return _sidebarFontFamily; }
        void SidebarFontFamily(const winrt::hstring& value);

        uint64_t OwningHwnd() const noexcept { return _owningHwnd; }
        void OwningHwnd(uint64_t value) noexcept { _owningHwnd = value; }

        winrt::hstring ActiveFolderPath() const noexcept { return _activeFolderPath; }
        void ActiveFolderPath(const winrt::hstring& value);

        winrt::hstring ActiveFolderDisplayName() const noexcept { return _activeFolderDisplayName; }
        bool HasActiveFolder() const noexcept { return !_activeFolderPath.empty(); }
        bool IsFileTreeEmpty() const noexcept;
        winrt::hstring EmptyTreeMessage() const noexcept;
        winrt::hstring FontSizeLabel() const;
        Windows::UI::Xaml::Media::FontFamily ResolvedFontFamily() const noexcept { return _resolvedFontFamily; }

        Windows::Foundation::Collections::IObservableVector<winrt::TerminalApp::FolderSidebarItem> Folders() const noexcept { return _folders; }
        Windows::Foundation::Collections::IObservableVector<winrt::TerminalApp::FileTreeItem> FileTreeItems() const noexcept { return _fileTreeItems; }
        Windows::Foundation::Collections::IObservableVector<winrt::TerminalApp::SidebarFontOption> FontOptions() const noexcept { return _fontOptions; }

        til::property_changed_event PropertyChanged;
        til::typed_event<winrt::TerminalApp::FolderSidebarControl, Windows::Foundation::IInspectable> ToggleRequested;
        til::typed_event<winrt::TerminalApp::FolderSidebarControl, winrt::hstring> FolderActivated;
        til::typed_event<winrt::TerminalApp::FolderSidebarControl, winrt::hstring> FolderDeleteRequested;
        til::typed_event<winrt::TerminalApp::FolderSidebarControl, double> WidthChangeCompleted;
        til::typed_event<winrt::TerminalApp::FolderSidebarControl, double> TreeHeightChangeCompleted;
        til::typed_event<winrt::TerminalApp::FolderSidebarControl, double> FontSizeChanged;
        til::typed_event<winrt::TerminalApp::FolderSidebarControl, winrt::hstring> FontFamilyChanged;

        // 上方文件夹列表与侧边栏开关
        void _OnToggleButtonClick(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& e);
        void _OnFolderItemDoubleTapped(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Input::DoubleTappedRoutedEventArgs& e);
        void _OnFolderItemRightTapped(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Input::RightTappedRoutedEventArgs& e);
        void _OnRootGridSizeChanged(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::SizeChangedEventArgs& e);

        // 侧边栏宽度拖动
        void _OnResizePointerEntered(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Input::PointerRoutedEventArgs& e);
        void _OnResizePointerExited(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Input::PointerRoutedEventArgs& e);
        void _OnResizePointerPressed(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Input::PointerRoutedEventArgs& e);
        void _OnResizePointerMoved(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Input::PointerRoutedEventArgs& e);
        void _OnResizePointerReleased(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Input::PointerRoutedEventArgs& e);
        void _OnResizePointerCaptureLost(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Input::PointerRoutedEventArgs& e);

        // 文件树高度拖动
        void _OnTreeResizePointerEntered(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Input::PointerRoutedEventArgs& e);
        void _OnTreeResizePointerExited(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Input::PointerRoutedEventArgs& e);
        void _OnTreeResizePointerPressed(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Input::PointerRoutedEventArgs& e);
        void _OnTreeResizePointerMoved(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Input::PointerRoutedEventArgs& e);
        void _OnTreeResizePointerReleased(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Input::PointerRoutedEventArgs& e);
        void _OnTreeResizePointerCaptureLost(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Input::PointerRoutedEventArgs& e);

        // 文件树鼠标交互与刷新
        void _OnRefreshTreeButtonClick(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& e);
        void _OnFileTreeChevronClick(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& e);
        void _OnFileTreeChevronDoubleTapped(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Input::DoubleTappedRoutedEventArgs& e);
        void _OnFileTreeItemDoubleTapped(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Input::DoubleTappedRoutedEventArgs& e);
        void _OnFileTreeItemRightTapped(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Input::RightTappedRoutedEventArgs& e);
        void _OnFileTreeBackgroundRightTapped(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Input::RightTappedRoutedEventArgs& e);

        // 字体设置面板
        void _OnFontSettingsFlyoutOpening(const Windows::Foundation::IInspectable& sender, const Windows::Foundation::IInspectable& e);
        void _OnFontFamilySelectionChanged(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Controls::SelectionChangedEventArgs& e);
        void _OnFontSizeSliderValueChanged(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Controls::Primitives::RangeBaseValueChangedEventArgs& e);
        void _OnDecreaseFontSizeClick(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& e);
        void _OnIncreaseFontSizeClick(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& e);
        void _OnResetFontSettingsClick(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& e);

    private:
        friend struct FolderSidebarControlT<FolderSidebarControl>;

        static bool _pathsEqual(std::wstring_view a, std::wstring_view b) noexcept;
        static std::wstring _makePathKey(std::wstring_view path);
        static winrt::hstring _extractFolderDisplayName(std::wstring_view path);
        static Windows::UI::Xaml::Media::FontFamily _resolveDefaultFontFamily();

        HWND _getHwnd() const noexcept { return reinterpret_cast<HWND>(_owningHwnd); }

        double _clampWidthForCurrentWindow(double desiredWidth) const;
        double _clampTreeHeightForCurrentSidebar(double desiredHeight);
        void _applyContentColumnWidth();
        void _applyTreeRowHeight();
        void _updateActiveItems();
        void _applyFontToItems();
        void _ensureFontOptionsLoaded();
        void _syncFontComboBoxSelection();
        void _updateFontSizeInternal(double value, bool raiseEvent);
        void _updateFontFamilyInternal(const winrt::hstring& value, bool raiseEvent);

        void _updatePointerCursor() const noexcept;
        void _finishResize(bool releaseCapture);
        void _finishTreeResize(bool releaseCapture);

        void _onLoaded(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& e);
        void _onUnloaded(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& e);
        void _onXamlRootChanged(const Windows::UI::Xaml::XamlRoot& sender, const Windows::UI::Xaml::XamlRootChangedEventArgs& e);
        void _onDeleteMenuItemClick(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& e);

        // 文件树内部逻辑
        void _reloadFileTreeRoot();
        void _buildSubtreeItems(std::wstring_view dirPath, int32_t depth, std::vector<winrt::TerminalApp::FileTreeItem>& outItems);
        winrt::TerminalApp::FileTreeItem _createTreeItem(const FileTreeEntry& entry, int32_t depth);
        bool _findTreeItemIndex(std::wstring_view fullPath, uint32_t& outIndex) const;
        void _toggleDirectoryExpanded(std::wstring_view fullPath);
        void _expandDirectoryAt(uint32_t index);
        void _collapseDirectoryAt(uint32_t index);
        void _refreshDirectory(std::wstring_view directoryPath);
        void _onWatchedDirectoriesChanged(std::vector<std::wstring> changedDirs);
        void _pruneStaleExpandedDirectories();
        void _syncCutStateFromClipboard();
        void _updateCutVisuals();
        void _raiseTreeEmptyStateChanged();

        // 文件树右键菜单命令
        void _showFileTreeContextMenu(const Windows::UI::Xaml::FrameworkElement& anchor,
                                      const Windows::Foundation::Point& position,
                                      const winrt::TerminalApp::FileTreeItem& targetItem);
        void _onTreeCopyClick(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& e);
        void _onTreeCutClick(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& e);
        void _onTreePasteClick(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& e);
        void _onTreeDeleteClick(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& e);
        winrt::fire_and_forget _confirmAndRecycleItemAsync(winrt::hstring fullPath, winrt::hstring displayName);

        bool _isSidebarOpen{ false };
        double _sidebarWidth{ DefaultSidebarWidth };
        double _treeHeight{ DefaultTreeHeight };
        double _sidebarFontSize{ DefaultSidebarFontSize };
        winrt::hstring _sidebarFontFamily;
        Windows::UI::Xaml::Media::FontFamily _resolvedFontFamily{ L"Segoe UI" };
        uint64_t _owningHwnd{ 0 };

        winrt::hstring _activeFolderPath;
        winrt::hstring _activeFolderDisplayName{ L"当前文件夹" };
        Windows::Foundation::Collections::IObservableVector<winrt::TerminalApp::FolderSidebarItem> _folders{ nullptr };
        Windows::Foundation::Collections::IObservableVector<winrt::TerminalApp::FileTreeItem> _fileTreeItems{ nullptr };
        Windows::Foundation::Collections::IObservableVector<winrt::TerminalApp::SidebarFontOption> _fontOptions{ nullptr };
        Windows::Foundation::Collections::IObservableVector<winrt::TerminalApp::FolderSidebarItem>::VectorChanged_revoker _foldersChangedRevoker;

        // 上方文件夹右键菜单
        Windows::UI::Xaml::Controls::MenuFlyout _folderContextFlyout{ nullptr };
        Windows::UI::Xaml::Controls::MenuFlyoutItem _deleteMenuItem{ nullptr };
        winrt::hstring _contextMenuFolderPath;

        // 下方文件树右键菜单
        Windows::UI::Xaml::Controls::MenuFlyout _fileTreeContextFlyout{ nullptr };
        Windows::UI::Xaml::Controls::MenuFlyoutItem _treeCopyMenuItem{ nullptr };
        Windows::UI::Xaml::Controls::MenuFlyoutItem _treeCutMenuItem{ nullptr };
        Windows::UI::Xaml::Controls::MenuFlyoutItem _treePasteMenuItem{ nullptr };
        Windows::UI::Xaml::Controls::MenuFlyoutItem _treeDeleteMenuItem{ nullptr };
        winrt::hstring _treeContextTargetPath;
        winrt::hstring _treeContextTargetName;
        bool _treeContextTargetIsDirectory{ false };
        bool _treeContextIsBackground{ false };

        // 剪切视觉状态与目录监听
        std::wstring _cutItemPath;
        DWORD _cutClipboardSequence{ 0 };
        std::unordered_set<std::wstring> _expandedDirKeys;
        std::unique_ptr<DirectoryWatcher> _directoryWatcher;
        bool _isDeleteDialogOpen{ false };

        // 字体下拉初始化防重入
        bool _fontOptionsLoaded{ false };
        bool _suppressFontControlEvents{ false };

        // 宽度拖动状态
        bool _isResizing{ false };
        bool _isPointerOverResizeHandle{ false };
        double _dragStartPointerX{ 0.0 };
        double _dragStartWidth{ DefaultSidebarWidth };

        // 高度拖动状态
        bool _isResizingTree{ false };
        bool _isPointerOverTreeResizeHandle{ false };
        double _dragStartPointerY{ 0.0 };
        double _dragStartTreeHeight{ DefaultTreeHeight };

        Windows::UI::Xaml::FrameworkElement::Loaded_revoker _loadedRevoker;
        Windows::UI::Xaml::FrameworkElement::Unloaded_revoker _unloadedRevoker;
        Windows::UI::Xaml::XamlRoot::Changed_revoker _xamlRootChangedRevoker;
    };
}

namespace winrt::TerminalApp::factory_implementation
{
    BASIC_FACTORY(FolderSidebarItem);
    BASIC_FACTORY(FileTreeItem);
    BASIC_FACTORY(SidebarFontOption);
    BASIC_FACTORY(FolderSidebarControl);
}
