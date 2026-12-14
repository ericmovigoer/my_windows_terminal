// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "FolderSidebarControl.h"

#include "FolderSidebarItem.g.cpp"
#include "FileTreeItem.g.cpp"
#include "SidebarFontOption.g.cpp"
#include "FolderSidebarControl.g.cpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <thread>

using namespace winrt;
using namespace winrt::Windows::Foundation;
using namespace winrt::Windows::UI::Core;
using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::UI::Xaml::Controls;
using namespace winrt::Windows::UI::Xaml::Controls::Primitives;
using namespace winrt::Windows::UI::Xaml::Input;
using namespace winrt::Windows::UI::Xaml::Media;

namespace winrt::TerminalApp::implementation
{
    namespace
    {
        FontIcon MakeSymbolIcon(const wchar_t* glyph)
        {
            FontIcon icon{};
            icon.FontFamily(FontFamily{ L"Segoe MDL2 Assets" });
            icon.Glyph(glyph);
            return icon;
        }
    }

    // ===================== FolderSidebarItem =====================

    FolderSidebarItem::FolderSidebarItem(const winrt::hstring& displayName, const winrt::hstring& fullPath) :
        _displayName{ displayName },
        _fullPath{ fullPath }
    {
    }

    // ===================== FileTreeItem =====================

    FileTreeItem::FileTreeItem(const winrt::hstring& displayName,
                               const winrt::hstring& fullPath,
                               const bool isDirectory,
                               const bool isHidden,
                               const int32_t depth) :
        _displayName{ displayName },
        _fullPath{ fullPath },
        _isDirectory{ isDirectory },
        _isHidden{ isHidden },
        _depth{ depth }
    {
    }

    void FileTreeItem::IsExpanded(const bool value)
    {
        if (_isExpanded != value)
        {
            _isExpanded = value;
            PropertyChanged.raise(*this, Data::PropertyChangedEventArgs{ L"IsExpanded" });
            PropertyChanged.raise(*this, Data::PropertyChangedEventArgs{ L"ChevronGlyph" });
            PropertyChanged.raise(*this, Data::PropertyChangedEventArgs{ L"IconGlyph" });
        }
    }

    void FileTreeItem::IsCut(const bool value)
    {
        if (_isCut != value)
        {
            _isCut = value;
            PropertyChanged.raise(*this, Data::PropertyChangedEventArgs{ L"IsCut" });
            PropertyChanged.raise(*this, Data::PropertyChangedEventArgs{ L"ItemOpacity" });
        }
    }

    void FileTreeItem::ItemFontSize(const double value)
    {
        if (_itemFontSize != value)
        {
            _itemFontSize = value;
            PropertyChanged.raise(*this, Data::PropertyChangedEventArgs{ L"ItemFontSize" });
            PropertyChanged.raise(*this, Data::PropertyChangedEventArgs{ L"ChevronFontSize" });
        }
    }

    void FileTreeItem::ItemFontFamily(const FontFamily& value)
    {
        _itemFontFamily = value;
        PropertyChanged.raise(*this, Data::PropertyChangedEventArgs{ L"ItemFontFamily" });
    }

    Thickness FileTreeItem::IndentMargin() const noexcept
    {
        return Thickness{ static_cast<double>(_depth) * 16.0, 0.0, 0.0, 0.0 };
    }

    double FileTreeItem::ItemOpacity() const noexcept
    {
        if (_isCut)
        {
            return 0.45;
        }
        return _isHidden ? 0.72 : 1.0;
    }

    winrt::hstring FileTreeItem::ChevronGlyph() const noexcept
    {
        return _isExpanded ? winrt::hstring{ L"\xE70D" } : winrt::hstring{ L"\xE76C" };
    }

    Visibility FileTreeItem::ChevronVisibility() const noexcept
    {
        return _isDirectory ? Visibility::Visible : Visibility::Collapsed;
    }

    winrt::hstring FileTreeItem::IconGlyph() const noexcept
    {
        if (_isDirectory)
        {
            return _isExpanded ? winrt::hstring{ L"\xE838" } : winrt::hstring{ L"\xE8B7" };
        }
        return winrt::hstring{ L"\xE8A5" };
    }

    double FileTreeItem::ChevronFontSize() const noexcept
    {
        return std::max(9.0, _itemFontSize - 3.0);
    }

    // ===================== SidebarFontOption =====================

    SidebarFontOption::SidebarFontOption(const winrt::hstring& displayName,
                                         const winrt::hstring& familyName,
                                         const FontFamily& previewFontFamily) :
        _displayName{ displayName },
        _familyName{ familyName },
        _previewFontFamily{ previewFontFamily }
    {
    }

    // ===================== FolderSidebarControl =====================

    FolderSidebarControl::FolderSidebarControl() :
        _resolvedFontFamily{ _resolveDefaultFontFamily() },
        _folders{ winrt::single_threaded_observable_vector<winrt::TerminalApp::FolderSidebarItem>() },
        _fileTreeItems{ winrt::single_threaded_observable_vector<winrt::TerminalApp::FileTreeItem>() },
        _fontOptions{ winrt::single_threaded_observable_vector<winrt::TerminalApp::SidebarFontOption>() }
    {
        InitializeComponent();

        // 上方文件夹列表右键菜单
        _deleteMenuItem = MenuFlyoutItem{};
        _deleteMenuItem.Text(L"删除");
        _deleteMenuItem.Icon(MakeSymbolIcon(L"\xE74D"));
        _deleteMenuItem.Click({ this, &FolderSidebarControl::_onDeleteMenuItemClick });

        _folderContextFlyout = MenuFlyout{};
        _folderContextFlyout.Items().Append(_deleteMenuItem);
        RootGrid().Resources().Insert(winrt::box_value(L"FolderContextFlyout"), _folderContextFlyout);

        // 下方文件树右键菜单（复制、剪切、粘贴、删除）
        _treeCopyMenuItem = MenuFlyoutItem{};
        _treeCopyMenuItem.Text(L"复制");
        _treeCopyMenuItem.Icon(MakeSymbolIcon(L"\xE8C8"));
        _treeCopyMenuItem.Click({ this, &FolderSidebarControl::_onTreeCopyClick });

        _treeCutMenuItem = MenuFlyoutItem{};
        _treeCutMenuItem.Text(L"剪切");
        _treeCutMenuItem.Icon(MakeSymbolIcon(L"\xE8C6"));
        _treeCutMenuItem.Click({ this, &FolderSidebarControl::_onTreeCutClick });

        _treePasteMenuItem = MenuFlyoutItem{};
        _treePasteMenuItem.Text(L"粘贴");
        _treePasteMenuItem.Icon(MakeSymbolIcon(L"\xE77F"));
        _treePasteMenuItem.Click({ this, &FolderSidebarControl::_onTreePasteClick });

        _treeDeleteMenuItem = MenuFlyoutItem{};
        _treeDeleteMenuItem.Text(L"删除");
        _treeDeleteMenuItem.Icon(MakeSymbolIcon(L"\xE74D"));
        _treeDeleteMenuItem.Click({ this, &FolderSidebarControl::_onTreeDeleteClick });

        _fileTreeContextFlyout = MenuFlyout{};
        _fileTreeContextFlyout.Items().Append(_treeCopyMenuItem);
        _fileTreeContextFlyout.Items().Append(_treeCutMenuItem);
        _fileTreeContextFlyout.Items().Append(_treePasteMenuItem);
        _fileTreeContextFlyout.Items().Append(MenuFlyoutSeparator{});
        _fileTreeContextFlyout.Items().Append(_treeDeleteMenuItem);
        RootGrid().Resources().Insert(winrt::box_value(L"FileTreeContextFlyout"), _fileTreeContextFlyout);

        _foldersChangedRevoker = _folders.VectorChanged(winrt::auto_revoke, [this](auto&&, auto&&) {
            _updateActiveItems();
            _applyFontToItems();
        });

        _loadedRevoker = Loaded(winrt::auto_revoke, { this, &FolderSidebarControl::_onLoaded });
        _unloadedRevoker = Unloaded(winrt::auto_revoke, { this, &FolderSidebarControl::_onUnloaded });

        _directoryWatcher = std::make_unique<DirectoryWatcher>([weakThis{ get_weak() }](std::vector<std::wstring> changedDirs) {
            if (const auto strong = weakThis.get())
            {
                if (const auto dispatcher = strong->Dispatcher())
                {
                    dispatcher.RunAsync(CoreDispatcherPriority::Normal, [weakInner{ weakThis }, dirs = std::move(changedDirs)]() mutable {
                        if (const auto control = weakInner.get())
                        {
                            control->_onWatchedDirectoriesChanged(std::move(dirs));
                        }
                    });
                }
            }
        });

        _applyContentColumnWidth();
        _applyTreeRowHeight();
    }

    FolderSidebarControl::~FolderSidebarControl()
    {
        if (_directoryWatcher)
        {
            _directoryWatcher->Stop();
            _directoryWatcher.reset();
        }
        _xamlRootChangedRevoker.revoke();
        _loadedRevoker.revoke();
        _unloadedRevoker.revoke();
        _foldersChangedRevoker.revoke();
    }

    Media::FontFamily FolderSidebarControl::_resolveDefaultFontFamily()
    {
        try
        {
            if (const auto app = Application::Current())
            {
                if (const auto res = app.Resources())
                {
                    if (const auto lookup = res.TryLookup(winrt::box_value(L"ContentControlThemeFontFamily")))
                    {
                        if (const auto ff = lookup.try_as<Media::FontFamily>())
                        {
                            return ff;
                        }
                    }
                }
            }
        }
        CATCH_LOG();
        return Media::FontFamily{ L"Segoe UI" };
    }

    void FolderSidebarControl::IsSidebarOpen(const bool value)
    {
        if (_isSidebarOpen != value)
        {
            _isSidebarOpen = value;
            if (_isSidebarOpen)
            {
                _applyContentColumnWidth();
                _applyTreeRowHeight();
            }
            PropertyChanged.raise(*this, Data::PropertyChangedEventArgs{ L"IsSidebarOpen" });
        }
    }

    void FolderSidebarControl::SidebarWidth(const double value)
    {
        const auto clamped = std::clamp(value, MinSidebarWidth, MaxSidebarWidth);
        if (_sidebarWidth != clamped)
        {
            _sidebarWidth = clamped;
            PropertyChanged.raise(*this, Data::PropertyChangedEventArgs{ L"SidebarWidth" });
        }
        _applyContentColumnWidth();
    }

    void FolderSidebarControl::TreeHeight(const double value)
    {
        const auto clamped = std::max(value, MinTreeHeight);
        if (_treeHeight != clamped)
        {
            _treeHeight = clamped;
            PropertyChanged.raise(*this, Data::PropertyChangedEventArgs{ L"TreeHeight" });
        }
        _applyTreeRowHeight();
    }

    void FolderSidebarControl::SidebarFontSize(const double value)
    {
        _updateFontSizeInternal(value, false);
    }

    void FolderSidebarControl::SidebarFontFamily(const winrt::hstring& value)
    {
        _updateFontFamilyInternal(value, false);
    }

    void FolderSidebarControl::ActiveFolderPath(const winrt::hstring& value)
    {
        const auto normalized = FileTreeOperations::NormalizePath(value);
        const winrt::hstring normalizedHstr{ normalized };
        const bool changed = !_pathsEqual(_activeFolderPath, normalizedHstr) || _activeFolderPath != normalizedHstr;

        if (changed)
        {
            _activeFolderPath = normalizedHstr;
            _activeFolderDisplayName = _activeFolderPath.empty() ?
                                           winrt::hstring{ L"当前文件夹" } :
                                           _extractFolderDisplayName(_activeFolderPath);

            PropertyChanged.raise(*this, Data::PropertyChangedEventArgs{ L"ActiveFolderPath" });
            PropertyChanged.raise(*this, Data::PropertyChangedEventArgs{ L"ActiveFolderDisplayName" });
            PropertyChanged.raise(*this, Data::PropertyChangedEventArgs{ L"HasActiveFolder" });

            _reloadFileTreeRoot();
        }
        _updateActiveItems();
    }

    bool FolderSidebarControl::IsFileTreeEmpty() const noexcept
    {
        return _fileTreeItems.Size() == 0;
    }

    winrt::hstring FolderSidebarControl::EmptyTreeMessage() const noexcept
    {
        if (_activeFolderPath.empty())
        {
            return winrt::hstring{ L"无当前文件夹" };
        }
        return winrt::hstring{ L"文件夹为空" };
    }

    winrt::hstring FolderSidebarControl::FontSizeLabel() const
    {
        const auto rounded = static_cast<int>(std::lround(_sidebarFontSize));
        return winrt::hstring{ std::to_wstring(rounded) + L" px" };
    }

    bool FolderSidebarControl::_pathsEqual(std::wstring_view a, std::wstring_view b) noexcept
    {
        return FileTreeOperations::PathsEqual(a, b);
    }

    std::wstring FolderSidebarControl::_makePathKey(std::wstring_view path)
    {
        const auto normalized = FileTreeOperations::NormalizePath(path);
        std::wstring key{ normalized };
        if (!key.empty())
        {
            LCMapStringEx(
                LOCALE_NAME_INVARIANT,
                LCMAP_LOWERCASE,
                normalized.data(),
                gsl::narrow_cast<int>(normalized.size()),
                key.data(),
                gsl::narrow_cast<int>(key.size()),
                nullptr,
                nullptr,
                0);
        }
        return key;
    }

    winrt::hstring FolderSidebarControl::_extractFolderDisplayName(std::wstring_view path)
    {
        const auto fsPath = std::filesystem::path{ path }.lexically_normal();
        const auto folder = fsPath.has_filename() ? fsPath.filename() : fsPath.parent_path().filename();
        return winrt::hstring{ folder.empty() ? fsPath.native() : folder.native() };
    }

    double FolderSidebarControl::_clampWidthForCurrentWindow(const double desiredWidth) const
    {
        auto maxAllowed = MaxSidebarWidth;
        if (const auto root = XamlRoot())
        {
            const auto windowLogicalWidth = static_cast<double>(root.Size().Width);
            if (windowLogicalWidth > 0.0)
            {
                maxAllowed = std::clamp(windowLogicalWidth * 0.5, MinSidebarWidth, MaxSidebarWidth);
            }
        }
        return std::clamp(desiredWidth, MinSidebarWidth, maxAllowed);
    }

    double FolderSidebarControl::_clampTreeHeightForCurrentSidebar(const double desiredHeight)
    {
        double availableSidebarHeight = 0.0;
        if (const auto grid = RootGrid())
        {
            availableSidebarHeight = grid.ActualHeight();
        }
        if (availableSidebarHeight <= 0.0)
        {
            if (const auto root = XamlRoot())
            {
                availableSidebarHeight = static_cast<double>(root.Size().Height);
            }
        }

        if (availableSidebarHeight > 0.0)
        {
            // 顶部栏 40px + 水平分隔条 6px + 上方文件夹列表最小保留高度
            constexpr double fixedChromeHeight = 40.0 + 6.0;
            const double maxAllowed = std::max(MinTreeHeight, availableSidebarHeight - fixedChromeHeight - MinFolderListHeight);
            return std::clamp(desiredHeight, MinTreeHeight, maxAllowed);
        }

        return std::max(desiredHeight, MinTreeHeight);
    }

    void FolderSidebarControl::_applyContentColumnWidth()
    {
        if (const auto col = ContentColumn())
        {
            const auto effectiveWidth = _clampWidthForCurrentWindow(_sidebarWidth);
            col.Width(GridLengthHelper::FromPixels(effectiveWidth));
        }
    }

    void FolderSidebarControl::_applyTreeRowHeight()
    {
        if (const auto row = FileTreeRow())
        {
            const auto effectiveHeight = _clampTreeHeightForCurrentSidebar(_treeHeight);
            row.Height(GridLengthHelper::FromPixels(effectiveHeight));
        }
    }

    void FolderSidebarControl::_updateActiveItems()
    {
        if (!_folders)
        {
            return;
        }
        for (const auto& item : _folders)
        {
            const bool active = !_activeFolderPath.empty() && _pathsEqual(item.FullPath(), _activeFolderPath);
            item.IsActive(active);
        }
    }

    void FolderSidebarControl::_applyFontToItems()
    {
        if (_folders)
        {
            for (const auto& item : _folders)
            {
                item.ItemFontSize(_sidebarFontSize);
                item.ItemFontFamily(_resolvedFontFamily);
            }
        }
        if (_fileTreeItems)
        {
            for (const auto& item : _fileTreeItems)
            {
                item.ItemFontSize(_sidebarFontSize);
                item.ItemFontFamily(_resolvedFontFamily);
            }
        }
    }

    void FolderSidebarControl::_ensureFontOptionsLoaded()
    {
        if (_fontOptionsLoaded)
        {
            return;
        }
        _fontOptionsLoaded = true;

        _fontOptions.Clear();
        const auto defaultFont = _resolveDefaultFontFamily();
        _fontOptions.Append(winrt::TerminalApp::SidebarFontOption{ L"系统默认", L"", defaultFont });

        const auto families = FileTreeOperations::EnumerateSystemFontFamilies();
        for (const auto& family : families)
        {
            const winrt::hstring name{ family };
            _fontOptions.Append(winrt::TerminalApp::SidebarFontOption{ name, name, Media::FontFamily{ name } });
        }
    }

    void FolderSidebarControl::_syncFontComboBoxSelection()
    {
        const auto combo = FontFamilyComboBox();
        if (!combo)
        {
            return;
        }

        _suppressFontControlEvents = true;
        auto resetGuard = wil::scope_exit([this]() { _suppressFontControlEvents = false; });

        if (_sidebarFontFamily.empty())
        {
            if (_fontOptions.Size() > 0)
            {
                combo.SelectedIndex(0);
            }
            return;
        }

        for (uint32_t i = 0; i < _fontOptions.Size(); ++i)
        {
            if (_pathsEqual(_fontOptions.GetAt(i).FamilyName(), _sidebarFontFamily))
            {
                combo.SelectedIndex(static_cast<int32_t>(i));
                return;
            }
        }

        // 若配置文件中保存了当前列表外的字体名，动态补入选项避免下拉框为空
        const auto customOption = winrt::TerminalApp::SidebarFontOption{
            _sidebarFontFamily,
            _sidebarFontFamily,
            Media::FontFamily{ _sidebarFontFamily }
        };
        _fontOptions.Append(customOption);
        combo.SelectedIndex(static_cast<int32_t>(_fontOptions.Size() - 1));
    }

    void FolderSidebarControl::_updateFontSizeInternal(const double value, const bool raiseEvent)
    {
        const auto clamped = std::round(std::clamp(value, MinSidebarFontSize, MaxSidebarFontSize));
        if (_sidebarFontSize != clamped)
        {
            _sidebarFontSize = clamped;
            PropertyChanged.raise(*this, Data::PropertyChangedEventArgs{ L"SidebarFontSize" });
            PropertyChanged.raise(*this, Data::PropertyChangedEventArgs{ L"FontSizeLabel" });
            _applyFontToItems();

            if (const auto slider = FontSizeSlider())
            {
                if (slider.Value() != _sidebarFontSize)
                {
                    _suppressFontControlEvents = true;
                    slider.Value(_sidebarFontSize);
                    _suppressFontControlEvents = false;
                }
            }

            if (raiseEvent)
            {
                FontSizeChanged.raise(*this, _sidebarFontSize);
            }
        }
    }

    void FolderSidebarControl::_updateFontFamilyInternal(const winrt::hstring& value, const bool raiseEvent)
    {
        if (_sidebarFontFamily != value)
        {
            _sidebarFontFamily = value;
            _resolvedFontFamily = _sidebarFontFamily.empty() ? _resolveDefaultFontFamily() : Media::FontFamily{ _sidebarFontFamily };

            PropertyChanged.raise(*this, Data::PropertyChangedEventArgs{ L"SidebarFontFamily" });
            PropertyChanged.raise(*this, Data::PropertyChangedEventArgs{ L"ResolvedFontFamily" });
            _applyFontToItems();

            if (_fontOptionsLoaded)
            {
                _syncFontComboBoxSelection();
            }

            if (raiseEvent)
            {
                FontFamilyChanged.raise(*this, _sidebarFontFamily);
            }
        }
    }

    void FolderSidebarControl::_updatePointerCursor() const noexcept
    {
        try
        {
            if (const auto coreWindow = CoreWindow::GetForCurrentThread())
            {
                CoreCursorType cursorType = CoreCursorType::Arrow;
                if (_isResizing || _isPointerOverResizeHandle)
                {
                    cursorType = CoreCursorType::SizeWestEast;
                }
                else if (_isResizingTree || _isPointerOverTreeResizeHandle)
                {
                    cursorType = CoreCursorType::SizeNorthSouth;
                }
                coreWindow.PointerCursor(CoreCursor{ cursorType, 0 });
            }
        }
        CATCH_LOG();
    }

    void FolderSidebarControl::_finishResize(const bool releaseCapture)
    {
        if (!_isResizing)
        {
            return;
        }

        _isResizing = false;
        if (releaseCapture)
        {
            if (const auto handle = ResizeHandle())
            {
                handle.ReleasePointerCaptures();
            }
        }
        _updatePointerCursor();
        WidthChangeCompleted.raise(*this, _sidebarWidth);
    }

    void FolderSidebarControl::_finishTreeResize(const bool releaseCapture)
    {
        if (!_isResizingTree)
        {
            return;
        }

        _isResizingTree = false;
        if (releaseCapture)
        {
            if (const auto handle = TreeResizeHandle())
            {
                handle.ReleasePointerCaptures();
            }
        }
        _updatePointerCursor();
        TreeHeightChangeCompleted.raise(*this, _treeHeight);
    }

    void FolderSidebarControl::_onLoaded(const IInspectable& /*sender*/, const RoutedEventArgs& /*e*/)
    {
        _xamlRootChangedRevoker.revoke();
        if (const auto root = XamlRoot())
        {
            _xamlRootChangedRevoker = root.Changed(winrt::auto_revoke, { this, &FolderSidebarControl::_onXamlRootChanged });
        }
        if (_directoryWatcher && !_activeFolderPath.empty())
        {
            _directoryWatcher->WatchDirectory(_activeFolderPath);
            for (const auto& item : _fileTreeItems)
            {
                if (item.IsDirectory() && item.IsExpanded())
                {
                    _directoryWatcher->WatchDirectory(item.FullPath());
                }
            }
        }
        _applyContentColumnWidth();
        _applyTreeRowHeight();
        _applyFontToItems();
    }

    void FolderSidebarControl::_onUnloaded(const IInspectable& /*sender*/, const RoutedEventArgs& /*e*/)
    {
        _xamlRootChangedRevoker.revoke();
        _finishResize(true);
        _finishTreeResize(true);
        if (_directoryWatcher)
        {
            _directoryWatcher->Clear();
        }
    }

    void FolderSidebarControl::_onXamlRootChanged(const Windows::UI::Xaml::XamlRoot& /*sender*/, const Windows::UI::Xaml::XamlRootChangedEventArgs& /*e*/)
    {
        _applyContentColumnWidth();
        _applyTreeRowHeight();
    }

    void FolderSidebarControl::_OnRootGridSizeChanged(const IInspectable& /*sender*/, const SizeChangedEventArgs& /*e*/)
    {
        _applyTreeRowHeight();
    }

    // ===================== 上方文件夹列表交互 =====================

    void FolderSidebarControl::_OnToggleButtonClick(const IInspectable& /*sender*/, const RoutedEventArgs& /*e*/)
    {
        ToggleRequested.raise(*this, nullptr);
    }

    void FolderSidebarControl::_OnFolderItemDoubleTapped(const IInspectable& sender, const DoubleTappedRoutedEventArgs& e)
    {
        if (const auto element = sender.try_as<FrameworkElement>())
        {
            if (const auto path = element.Tag().try_as<winrt::hstring>())
            {
                if (!path->empty())
                {
                    FolderActivated.raise(*this, *path);
                    e.Handled(true);
                }
            }
        }
    }

    void FolderSidebarControl::_OnFolderItemRightTapped(const IInspectable& sender, const RightTappedRoutedEventArgs& e)
    {
        const auto element = sender.try_as<FrameworkElement>();
        if (!element)
        {
            return;
        }
        const auto path = element.Tag().try_as<winrt::hstring>();
        if (!path || path->empty())
        {
            return;
        }

        _contextMenuFolderPath = *path;
        const bool isActiveFolder = !_activeFolderPath.empty() && _pathsEqual(*path, _activeFolderPath);
        _deleteMenuItem.IsEnabled(!isActiveFolder);
        _deleteMenuItem.RequestedTheme(ActualTheme());
        _folderContextFlyout.ShowAt(element, e.GetPosition(element));
        e.Handled(true);
    }

    void FolderSidebarControl::_onDeleteMenuItemClick(const IInspectable& /*sender*/, const RoutedEventArgs& /*e*/)
    {
        if (_deleteMenuItem.IsEnabled() && !_contextMenuFolderPath.empty())
        {
            FolderDeleteRequested.raise(*this, _contextMenuFolderPath);
        }
    }

    // ===================== 宽度拖动 =====================

    void FolderSidebarControl::_OnResizePointerEntered(const IInspectable& /*sender*/, const PointerRoutedEventArgs& /*e*/)
    {
        _isPointerOverResizeHandle = true;
        _updatePointerCursor();
    }

    void FolderSidebarControl::_OnResizePointerExited(const IInspectable& /*sender*/, const PointerRoutedEventArgs& /*e*/)
    {
        _isPointerOverResizeHandle = false;
        _updatePointerCursor();
    }

    void FolderSidebarControl::_OnResizePointerPressed(const IInspectable& /*sender*/, const PointerRoutedEventArgs& e)
    {
        const auto point = e.GetCurrentPoint(nullptr);
        if (!point.Properties().IsLeftButtonPressed())
        {
            return;
        }

        if (const auto handle = ResizeHandle())
        {
            if (handle.CapturePointer(e.Pointer()))
            {
                _isResizing = true;
                _dragStartPointerX = static_cast<double>(point.Position().X);
                _dragStartWidth = _clampWidthForCurrentWindow(_sidebarWidth);
                _updatePointerCursor();
                e.Handled(true);
            }
        }
    }

    void FolderSidebarControl::_OnResizePointerMoved(const IInspectable& /*sender*/, const PointerRoutedEventArgs& e)
    {
        if (!_isResizing)
        {
            return;
        }

        const auto currentX = static_cast<double>(e.GetCurrentPoint(nullptr).Position().X);
        const auto delta = currentX - _dragStartPointerX;
        const auto clampedWidth = _clampWidthForCurrentWindow(_dragStartWidth + delta);
        SidebarWidth(clampedWidth);
        e.Handled(true);
    }

    void FolderSidebarControl::_OnResizePointerReleased(const IInspectable& /*sender*/, const PointerRoutedEventArgs& e)
    {
        if (_isResizing)
        {
            _finishResize(true);
            e.Handled(true);
        }
    }

    void FolderSidebarControl::_OnResizePointerCaptureLost(const IInspectable& /*sender*/, const PointerRoutedEventArgs& /*e*/)
    {
        if (_isResizing)
        {
            _finishResize(false);
        }
    }

    // ===================== 文件树高度拖动 =====================

    void FolderSidebarControl::_OnTreeResizePointerEntered(const IInspectable& /*sender*/, const PointerRoutedEventArgs& /*e*/)
    {
        _isPointerOverTreeResizeHandle = true;
        _updatePointerCursor();
    }

    void FolderSidebarControl::_OnTreeResizePointerExited(const IInspectable& /*sender*/, const PointerRoutedEventArgs& /*e*/)
    {
        _isPointerOverTreeResizeHandle = false;
        _updatePointerCursor();
    }

    void FolderSidebarControl::_OnTreeResizePointerPressed(const IInspectable& /*sender*/, const PointerRoutedEventArgs& e)
    {
        const auto point = e.GetCurrentPoint(nullptr);
        if (!point.Properties().IsLeftButtonPressed())
        {
            return;
        }

        if (const auto handle = TreeResizeHandle())
        {
            if (handle.CapturePointer(e.Pointer()))
            {
                _isResizingTree = true;
                _dragStartPointerY = static_cast<double>(point.Position().Y);
                _dragStartTreeHeight = _clampTreeHeightForCurrentSidebar(_treeHeight);
                _updatePointerCursor();
                e.Handled(true);
            }
        }
    }

    void FolderSidebarControl::_OnTreeResizePointerMoved(const IInspectable& /*sender*/, const PointerRoutedEventArgs& e)
    {
        if (!_isResizingTree)
        {
            return;
        }

        // 向上拖动（Y 减小）增加下方文件树高度；向下拖动（Y 增大）减小高度
        const auto currentY = static_cast<double>(e.GetCurrentPoint(nullptr).Position().Y);
        const auto deltaY = _dragStartPointerY - currentY;
        const auto clampedHeight = _clampTreeHeightForCurrentSidebar(_dragStartTreeHeight + deltaY);
        TreeHeight(clampedHeight);
        e.Handled(true);
    }

    void FolderSidebarControl::_OnTreeResizePointerReleased(const IInspectable& /*sender*/, const PointerRoutedEventArgs& e)
    {
        if (_isResizingTree)
        {
            _finishTreeResize(true);
            e.Handled(true);
        }
    }

    void FolderSidebarControl::_OnTreeResizePointerCaptureLost(const IInspectable& /*sender*/, const PointerRoutedEventArgs& /*e*/)
    {
        if (_isResizingTree)
        {
            _finishTreeResize(false);
        }
    }

    // ===================== 字体设置面板 =====================

    void FolderSidebarControl::_OnFontSettingsFlyoutOpening(const IInspectable& /*sender*/, const IInspectable& /*e*/)
    {
        _ensureFontOptionsLoaded();
        _syncFontComboBoxSelection();
    }

    void FolderSidebarControl::_OnFontFamilySelectionChanged(const IInspectable& /*sender*/, const SelectionChangedEventArgs& /*e*/)
    {
        if (_suppressFontControlEvents)
        {
            return;
        }
        if (const auto combo = FontFamilyComboBox())
        {
            if (const auto option = combo.SelectedItem().try_as<winrt::TerminalApp::SidebarFontOption>())
            {
                _updateFontFamilyInternal(option.FamilyName(), true);
            }
        }
    }

    void FolderSidebarControl::_OnFontSizeSliderValueChanged(const IInspectable& /*sender*/, const RangeBaseValueChangedEventArgs& e)
    {
        if (_suppressFontControlEvents)
        {
            return;
        }
        _updateFontSizeInternal(e.NewValue(), true);
    }

    void FolderSidebarControl::_OnDecreaseFontSizeClick(const IInspectable& /*sender*/, const RoutedEventArgs& /*e*/)
    {
        _updateFontSizeInternal(_sidebarFontSize - 1.0, true);
    }

    void FolderSidebarControl::_OnIncreaseFontSizeClick(const IInspectable& /*sender*/, const RoutedEventArgs& /*e*/)
    {
        _updateFontSizeInternal(_sidebarFontSize + 1.0, true);
    }

    void FolderSidebarControl::_OnResetFontSettingsClick(const IInspectable& /*sender*/, const RoutedEventArgs& /*e*/)
    {
        _updateFontFamilyInternal(L"", true);
        _updateFontSizeInternal(DefaultSidebarFontSize, true);
    }

    // ===================== 文件树数据与状态管理 =====================

    winrt::TerminalApp::FileTreeItem FolderSidebarControl::_createTreeItem(const FileTreeEntry& entry, const int32_t depth)
    {
        winrt::TerminalApp::FileTreeItem item{
            winrt::hstring{ entry.displayName },
            winrt::hstring{ entry.fullPath },
            entry.isDirectory,
            entry.isHidden,
            depth
        };
        item.ItemFontSize(_sidebarFontSize);
        item.ItemFontFamily(_resolvedFontFamily);
        if (!_cutItemPath.empty() && _pathsEqual(entry.fullPath, _cutItemPath))
        {
            item.IsCut(true);
        }
        return item;
    }

    void FolderSidebarControl::_buildSubtreeItems(std::wstring_view dirPath,
                                                  const int32_t depth,
                                                  std::vector<winrt::TerminalApp::FileTreeItem>& outItems)
    {
        const auto entries = FileTreeOperations::EnumerateDirectory(dirPath);
        for (const auto& entry : entries)
        {
            auto item = _createTreeItem(entry, depth);
            bool expanded = false;
            if (entry.isDirectory)
            {
                const auto key = _makePathKey(entry.fullPath);
                if (_expandedDirKeys.find(key) != _expandedDirKeys.end())
                {
                    expanded = true;
                    item.IsExpanded(true);
                    if (_directoryWatcher)
                    {
                        _directoryWatcher->WatchDirectory(entry.fullPath);
                    }
                }
            }

            outItems.push_back(item);

            if (expanded)
            {
                _buildSubtreeItems(entry.fullPath, depth + 1, outItems);
            }
        }
    }

    void FolderSidebarControl::_reloadFileTreeRoot()
    {
        _expandedDirKeys.clear();
        if (_directoryWatcher)
        {
            _directoryWatcher->Clear();
        }

        _fileTreeItems.Clear();
        _syncCutStateFromClipboard();

        if (!_activeFolderPath.empty())
        {
            if (_directoryWatcher)
            {
                _directoryWatcher->WatchDirectory(_activeFolderPath);
            }

            std::vector<winrt::TerminalApp::FileTreeItem> rootItems;
            _buildSubtreeItems(_activeFolderPath, 0, rootItems);
            for (const auto& item : rootItems)
            {
                _fileTreeItems.Append(item);
            }
        }

        _raiseTreeEmptyStateChanged();
    }

    bool FolderSidebarControl::_findTreeItemIndex(std::wstring_view fullPath, uint32_t& outIndex) const
    {
        for (uint32_t i = 0; i < _fileTreeItems.Size(); ++i)
        {
            if (_pathsEqual(_fileTreeItems.GetAt(i).FullPath(), fullPath))
            {
                outIndex = i;
                return true;
            }
        }
        return false;
    }

    void FolderSidebarControl::_toggleDirectoryExpanded(std::wstring_view fullPath)
    {
        uint32_t index = 0;
        if (!_findTreeItemIndex(fullPath, index))
        {
            return;
        }

        const auto item = _fileTreeItems.GetAt(index);
        if (!item.IsDirectory())
        {
            return;
        }

        if (item.IsExpanded())
        {
            _collapseDirectoryAt(index);
        }
        else
        {
            _expandDirectoryAt(index);
        }
    }

    void FolderSidebarControl::_expandDirectoryAt(const uint32_t index)
    {
        if (index >= _fileTreeItems.Size())
        {
            return;
        }

        const auto item = _fileTreeItems.GetAt(index);
        if (!item.IsDirectory() || item.IsExpanded())
        {
            return;
        }

        const auto fullPath = item.FullPath();
        const auto key = _makePathKey(fullPath);
        _expandedDirKeys.insert(key);
        item.IsExpanded(true);

        if (_directoryWatcher)
        {
            _directoryWatcher->WatchDirectory(fullPath);
        }

        std::vector<winrt::TerminalApp::FileTreeItem> children;
        _buildSubtreeItems(fullPath, item.Depth() + 1, children);

        uint32_t insertIndex = index + 1;
        for (const auto& child : children)
        {
            _fileTreeItems.InsertAt(insertIndex++, child);
        }
    }

    void FolderSidebarControl::_collapseDirectoryAt(const uint32_t index)
    {
        if (index >= _fileTreeItems.Size())
        {
            return;
        }

        const auto item = _fileTreeItems.GetAt(index);
        if (!item.IsDirectory() || !item.IsExpanded())
        {
            return;
        }

        const int32_t targetDepth = item.Depth();
        item.IsExpanded(false);

        const auto rootKey = _makePathKey(item.FullPath());
        _expandedDirKeys.erase(rootKey);
        if (_directoryWatcher)
        {
            _directoryWatcher->UnwatchDirectory(item.FullPath());
        }

        // 移除所有连续后代项，并清理其展开状态与目录监听
        while (index + 1 < _fileTreeItems.Size())
        {
            const auto nextItem = _fileTreeItems.GetAt(index + 1);
            if (nextItem.Depth() <= targetDepth)
            {
                break;
            }
            if (nextItem.IsDirectory() && nextItem.IsExpanded())
            {
                _expandedDirKeys.erase(_makePathKey(nextItem.FullPath()));
                if (_directoryWatcher)
                {
                    _directoryWatcher->UnwatchDirectory(nextItem.FullPath());
                }
            }
            _fileTreeItems.RemoveAt(index + 1);
        }
    }

    void FolderSidebarControl::_refreshDirectory(std::wstring_view directoryPath)
    {
        if (_activeFolderPath.empty())
        {
            return;
        }

        const auto normalizedDir = FileTreeOperations::NormalizePath(directoryPath);
        if (normalizedDir.empty())
        {
            return;
        }

        _syncCutStateFromClipboard();

        uint32_t startIdx = 0;
        uint32_t endIdx = 0;
        int32_t childDepth = 0;

        if (_pathsEqual(normalizedDir, _activeFolderPath))
        {
            startIdx = 0;
            endIdx = _fileTreeItems.Size();
            childDepth = 0;
        }
        else
        {
            uint32_t parentIdx = 0;
            if (!_findTreeItemIndex(normalizedDir, parentIdx))
            {
                return;
            }

            const auto parentItem = _fileTreeItems.GetAt(parentIdx);
            if (!parentItem.IsDirectory() || !parentItem.IsExpanded())
            {
                return;
            }

            childDepth = parentItem.Depth() + 1;
            startIdx = parentIdx + 1;
            endIdx = startIdx;
            while (endIdx < _fileTreeItems.Size() && _fileTreeItems.GetAt(endIdx).Depth() > parentItem.Depth())
            {
                ++endIdx;
            }
        }

        std::vector<winrt::TerminalApp::FileTreeItem> newSlice;
        _buildSubtreeItems(normalizedDir, childDepth, newSlice);

        const uint32_t oldCount = endIdx - startIdx;
        bool identical = (oldCount == static_cast<uint32_t>(newSlice.size()));
        if (identical)
        {
            for (uint32_t i = 0; i < oldCount; ++i)
            {
                const auto oldItem = _fileTreeItems.GetAt(startIdx + i);
                const auto& newItem = newSlice[i];
                if (!_pathsEqual(oldItem.FullPath(), newItem.FullPath()) ||
                    oldItem.IsDirectory() != newItem.IsDirectory() ||
                    oldItem.IsHidden() != newItem.IsHidden() ||
                    oldItem.Depth() != newItem.Depth() ||
                    oldItem.IsExpanded() != newItem.IsExpanded() ||
                    oldItem.IsCut() != newItem.IsCut())
                {
                    identical = false;
                    break;
                }
            }
        }

        if (identical)
        {
            return;
        }

        winrt::hstring selectedPath;
        if (const auto list = FileTreeListView())
        {
            if (const auto selected = list.SelectedItem().try_as<winrt::TerminalApp::FileTreeItem>())
            {
                selectedPath = selected.FullPath();
            }
        }

        // 跳过公共前缀和公共后缀以减少列表容器抖动
        uint32_t prefix = 0;
        const uint32_t minCount = std::min(oldCount, static_cast<uint32_t>(newSlice.size()));
        while (prefix < minCount)
        {
            const auto oldItem = _fileTreeItems.GetAt(startIdx + prefix);
            const auto& newItem = newSlice[prefix];
            if (_pathsEqual(oldItem.FullPath(), newItem.FullPath()) &&
                oldItem.IsDirectory() == newItem.IsDirectory() &&
                oldItem.IsHidden() == newItem.IsHidden() &&
                oldItem.Depth() == newItem.Depth() &&
                oldItem.IsExpanded() == newItem.IsExpanded() &&
                oldItem.IsCut() == newItem.IsCut())
            {
                ++prefix;
            }
            else
            {
                break;
            }
        }

        uint32_t suffix = 0;
        while (suffix < (minCount - prefix))
        {
            const auto oldItem = _fileTreeItems.GetAt(endIdx - 1 - suffix);
            const auto& newItem = newSlice[newSlice.size() - 1 - suffix];
            if (_pathsEqual(oldItem.FullPath(), newItem.FullPath()) &&
                oldItem.IsDirectory() == newItem.IsDirectory() &&
                oldItem.IsHidden() == newItem.IsHidden() &&
                oldItem.Depth() == newItem.Depth() &&
                oldItem.IsExpanded() == newItem.IsExpanded() &&
                oldItem.IsCut() == newItem.IsCut())
            {
                ++suffix;
            }
            else
            {
                break;
            }
        }

        const uint32_t removeCount = oldCount - prefix - suffix;
        for (uint32_t i = 0; i < removeCount; ++i)
        {
            _fileTreeItems.RemoveAt(startIdx + prefix);
        }

        const uint32_t insertEnd = static_cast<uint32_t>(newSlice.size()) - suffix;
        uint32_t insertPos = startIdx + prefix;
        for (uint32_t i = prefix; i < insertEnd; ++i)
        {
            _fileTreeItems.InsertAt(insertPos++, newSlice[i]);
        }

        _pruneStaleExpandedDirectories();

        if (!selectedPath.empty())
        {
            uint32_t newSelectedIdx = 0;
            if (_findTreeItemIndex(selectedPath, newSelectedIdx))
            {
                if (const auto list = FileTreeListView())
                {
                    list.SelectedIndex(static_cast<int32_t>(newSelectedIdx));
                }
            }
        }

        _raiseTreeEmptyStateChanged();
    }

    void FolderSidebarControl::_onWatchedDirectoriesChanged(std::vector<std::wstring> changedDirs)
    {
        for (const auto& dir : changedDirs)
        {
            _refreshDirectory(dir);
        }
    }

    void FolderSidebarControl::_pruneStaleExpandedDirectories()
    {
        if (_expandedDirKeys.empty())
        {
            return;
        }

        std::unordered_set<std::wstring> activeExpandedKeys;
        for (const auto& item : _fileTreeItems)
        {
            if (item.IsDirectory() && item.IsExpanded())
            {
                activeExpandedKeys.insert(_makePathKey(item.FullPath()));
            }
        }

        for (auto it = _expandedDirKeys.begin(); it != _expandedDirKeys.end();)
        {
            if (activeExpandedKeys.find(*it) == activeExpandedKeys.end())
            {
                if (_directoryWatcher)
                {
                    _directoryWatcher->UnwatchDirectory(*it);
                }
                it = _expandedDirKeys.erase(it);
            }
            else
            {
                ++it;
            }
        }
    }

    void FolderSidebarControl::_syncCutStateFromClipboard()
    {
        if (!_cutItemPath.empty() && GetClipboardSequenceNumber() != _cutClipboardSequence)
        {
            _cutItemPath.clear();
            _cutClipboardSequence = 0;
            _updateCutVisuals();
        }
    }

    void FolderSidebarControl::_updateCutVisuals()
    {
        for (const auto& item : _fileTreeItems)
        {
            const bool isCut = !_cutItemPath.empty() && _pathsEqual(item.FullPath(), _cutItemPath);
            item.IsCut(isCut);
        }
    }

    void FolderSidebarControl::_raiseTreeEmptyStateChanged()
    {
        PropertyChanged.raise(*this, Data::PropertyChangedEventArgs{ L"IsFileTreeEmpty" });
        PropertyChanged.raise(*this, Data::PropertyChangedEventArgs{ L"EmptyTreeMessage" });
    }

    // ===================== 文件树鼠标事件与右键菜单 =====================

    void FolderSidebarControl::_OnRefreshTreeButtonClick(const IInspectable& /*sender*/, const RoutedEventArgs& /*e*/)
    {
        if (!_activeFolderPath.empty())
        {
            _refreshDirectory(_activeFolderPath);
        }
    }

    void FolderSidebarControl::_OnFileTreeChevronClick(const IInspectable& sender, const RoutedEventArgs& /*e*/)
    {
        if (const auto element = sender.try_as<FrameworkElement>())
        {
            if (const auto path = element.Tag().try_as<winrt::hstring>())
            {
                if (!path->empty())
                {
                    _toggleDirectoryExpanded(*path);
                }
            }
        }
    }

    void FolderSidebarControl::_OnFileTreeChevronDoubleTapped(const IInspectable& /*sender*/, const DoubleTappedRoutedEventArgs& e)
    {
        // 阻止双击小箭头时冒泡到外层行触发二次切换
        e.Handled(true);
    }

    void FolderSidebarControl::_OnFileTreeItemDoubleTapped(const IInspectable& sender, const DoubleTappedRoutedEventArgs& e)
    {
        const auto element = sender.try_as<FrameworkElement>();
        if (!element)
        {
            return;
        }
        const auto path = element.Tag().try_as<winrt::hstring>();
        if (!path || path->empty())
        {
            return;
        }

        uint32_t index = 0;
        if (!_findTreeItemIndex(*path, index))
        {
            return;
        }

        const auto item = _fileTreeItems.GetAt(index);
        if (item.IsDirectory())
        {
            // 文件夹左键双击：展开 / 合并（不触发文件夹跳转）
            _toggleDirectoryExpanded(item.FullPath());
        }
        else
        {
            // 文件左键双击：使用系统默认程序打开
            FileTreeOperations::OpenFileWithDefaultApp(item.FullPath(), _getHwnd());
        }
        e.Handled(true);
    }

    void FolderSidebarControl::_OnFileTreeItemRightTapped(const IInspectable& sender, const RightTappedRoutedEventArgs& e)
    {
        const auto element = sender.try_as<FrameworkElement>();
        if (!element)
        {
            return;
        }
        const auto path = element.Tag().try_as<winrt::hstring>();
        if (!path || path->empty())
        {
            return;
        }

        uint32_t index = 0;
        if (!_findTreeItemIndex(*path, index))
        {
            return;
        }

        const auto item = _fileTreeItems.GetAt(index);
        if (const auto list = FileTreeListView())
        {
            list.SelectedIndex(static_cast<int32_t>(index));
        }

        _showFileTreeContextMenu(element, e.GetPosition(element), item);
        e.Handled(true);
    }

    void FolderSidebarControl::_OnFileTreeBackgroundRightTapped(const IInspectable& sender, const RightTappedRoutedEventArgs& e)
    {
        if (e.Handled() || _activeFolderPath.empty())
        {
            return;
        }
        if (const auto element = sender.try_as<FrameworkElement>())
        {
            _showFileTreeContextMenu(element, e.GetPosition(element), nullptr);
            e.Handled(true);
        }
    }

    void FolderSidebarControl::_showFileTreeContextMenu(const FrameworkElement& anchor,
                                                        const Point& position,
                                                        const winrt::TerminalApp::FileTreeItem& targetItem)
    {
        _syncCutStateFromClipboard();

        const bool hasTarget = (targetItem != nullptr);
        _treeContextIsBackground = !hasTarget;
        if (hasTarget)
        {
            _treeContextTargetPath = targetItem.FullPath();
            _treeContextTargetName = targetItem.DisplayName();
            _treeContextTargetIsDirectory = targetItem.IsDirectory();
        }
        else
        {
            _treeContextTargetPath = _activeFolderPath;
            _treeContextTargetName = _activeFolderDisplayName;
            _treeContextTargetIsDirectory = true;
        }

        const bool canPaste = FileTreeOperations::HasClipboardFiles() && !_activeFolderPath.empty();
        const auto theme = ActualTheme();

        _treeCopyMenuItem.IsEnabled(hasTarget);
        _treeCutMenuItem.IsEnabled(hasTarget);
        _treePasteMenuItem.IsEnabled(canPaste);
        _treeDeleteMenuItem.IsEnabled(hasTarget);

        _treeCopyMenuItem.RequestedTheme(theme);
        _treeCutMenuItem.RequestedTheme(theme);
        _treePasteMenuItem.RequestedTheme(theme);
        _treeDeleteMenuItem.RequestedTheme(theme);

        _fileTreeContextFlyout.ShowAt(anchor, position);
    }

    void FolderSidebarControl::_onTreeCopyClick(const IInspectable& /*sender*/, const RoutedEventArgs& /*e*/)
    {
        if (_treeContextIsBackground || _treeContextTargetPath.empty())
        {
            return;
        }

        DWORD seq = 0;
        if (FileTreeOperations::WritePathToClipboard(_treeContextTargetPath, false, _getHwnd(), seq))
        {
            _cutItemPath.clear();
            _cutClipboardSequence = 0;
            _updateCutVisuals();
        }
    }

    void FolderSidebarControl::_onTreeCutClick(const IInspectable& /*sender*/, const RoutedEventArgs& /*e*/)
    {
        if (_treeContextIsBackground || _treeContextTargetPath.empty())
        {
            return;
        }

        DWORD seq = 0;
        if (FileTreeOperations::WritePathToClipboard(_treeContextTargetPath, true, _getHwnd(), seq))
        {
            _cutItemPath = FileTreeOperations::NormalizePath(_treeContextTargetPath);
            _cutClipboardSequence = seq;
            _updateCutVisuals();
        }
    }

    void FolderSidebarControl::_onTreePasteClick(const IInspectable& /*sender*/, const RoutedEventArgs& /*e*/)
    {
        if (_activeFolderPath.empty())
        {
            return;
        }

        std::wstring targetDir;
        if (_treeContextIsBackground)
        {
            targetDir = FileTreeOperations::NormalizePath(_activeFolderPath);
        }
        else if (_treeContextTargetIsDirectory)
        {
            targetDir = FileTreeOperations::NormalizePath(_treeContextTargetPath);
        }
        else
        {
            targetDir = FileTreeOperations::GetParentDirectory(_treeContextTargetPath);
        }

        if (targetDir.empty())
        {
            return;
        }

        const auto hwnd = _getHwnd();
        auto payload = FileTreeOperations::ReadFilesFromClipboard(hwnd);
        if (payload.paths.empty())
        {
            return;
        }

        const auto dispatcher = Dispatcher();
        const auto weakThis = get_weak();

        // 在独立 STA 线程执行 IFileOperation，避免阻塞 UI 线程
        std::thread([weakThis,
                     dispatcher,
                     paths = std::move(payload.paths),
                     targetDir = std::move(targetDir),
                     isMove = payload.isMove,
                     seq = payload.sequenceNumber,
                     hwnd]() mutable {
            auto result = FileTreeOperations::PasteFilesBlocking(paths, targetDir, isMove, hwnd, seq);
            if (!dispatcher)
            {
                return;
            }
            dispatcher.RunAsync(CoreDispatcherPriority::Normal, [weakThis, isMove, result = std::move(result)]() mutable {
                if (const auto strong = weakThis.get())
                {
                    if (isMove && result.succeeded)
                    {
                        strong->_cutItemPath.clear();
                        strong->_cutClipboardSequence = 0;
                        strong->_updateCutVisuals();
                    }
                    else
                    {
                        strong->_syncCutStateFromClipboard();
                    }

                    for (const auto& dir : result.affectedDirectories)
                    {
                        strong->_refreshDirectory(dir);
                    }
                }
            });
        }).detach();
    }

    void FolderSidebarControl::_onTreeDeleteClick(const IInspectable& /*sender*/, const RoutedEventArgs& /*e*/)
    {
        if (_treeContextIsBackground || _treeContextTargetPath.empty() || _isDeleteDialogOpen)
        {
            return;
        }
        _confirmAndRecycleItemAsync(_treeContextTargetPath, _treeContextTargetName);
    }

    winrt::fire_and_forget FolderSidebarControl::_confirmAndRecycleItemAsync(winrt::hstring fullPath, winrt::hstring displayName)
    {
        const auto strong = get_strong();
        const auto root = XamlRoot();
        if (!root)
        {
            co_return;
        }

        _isDeleteDialogOpen = true;
        auto resetGuard = wil::scope_exit([strong]() {
            strong->_isDeleteDialogOpen = false;
        });

        ContentDialog dialog{};
        dialog.XamlRoot(root);
        dialog.RequestedTheme(ActualTheme());
        dialog.Title(winrt::box_value(L"移到回收站"));
        dialog.Content(winrt::box_value(winrt::hstring{ L"确定要将“" + std::wstring{ displayName } + L"”移到回收站吗？" }));
        dialog.PrimaryButtonText(L"移到回收站");
        dialog.CloseButtonText(L"取消");
        dialog.DefaultButton(ContentDialogButton::Close);

        ContentDialogResult dialogResult = ContentDialogResult::None;
        try
        {
            dialogResult = co_await dialog.ShowAsync();
        }
        CATCH_LOG();

        if (dialogResult != ContentDialogResult::Primary)
        {
            co_return;
        }

        const auto parentDir = FileTreeOperations::GetParentDirectory(fullPath);
        const auto normalizedPath = FileTreeOperations::NormalizePath(fullPath);
        const auto hwnd = _getHwnd();
        const auto dispatcher = Dispatcher();
        const auto weakThis = get_weak();

        // 若正要删除的目录被监听器持有，先释放该目录及子目录监听，确保顺利移入回收站
        if (_directoryWatcher)
        {
            _directoryWatcher->UnwatchDirectory(normalizedPath);
            for (const auto& expandedKey : _expandedDirKeys)
            {
                if (FileTreeOperations::IsSameOrChildPath(normalizedPath, expandedKey))
                {
                    _directoryWatcher->UnwatchDirectory(expandedKey);
                }
            }
        }

        std::thread([weakThis, dispatcher, normalizedPath, parentDir, hwnd]() {
            const bool recycled = FileTreeOperations::RecyclePathBlocking(normalizedPath, hwnd);
            if (!dispatcher)
            {
                return;
            }
            dispatcher.RunAsync(CoreDispatcherPriority::Normal, [weakThis, recycled, normalizedPath, parentDir]() {
                if (const auto control = weakThis.get())
                {
                    if (recycled && !control->_cutItemPath.empty() && FileTreeOperations::PathsEqual(control->_cutItemPath, normalizedPath))
                    {
                        control->_cutItemPath.clear();
                        control->_cutClipboardSequence = 0;
                        control->_updateCutVisuals();
                    }
                    if (!parentDir.empty())
                    {
                        control->_refreshDirectory(parentDir);
                    }
                    else if (!control->_activeFolderPath.empty())
                    {
                        control->_refreshDirectory(control->_activeFolderPath);
                    }
                }
            });
        }).detach();
    }
}
