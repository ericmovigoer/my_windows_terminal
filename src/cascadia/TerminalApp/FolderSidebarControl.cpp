// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "FolderSidebarControl.h"

#include "FolderSidebarItem.g.cpp"
#include "FolderSidebarControl.g.cpp"

#include <algorithm>

using namespace winrt;
using namespace winrt::Windows::Foundation;
using namespace winrt::Windows::UI::Core;
using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::UI::Xaml::Controls;
using namespace winrt::Windows::UI::Xaml::Input;

namespace winrt::TerminalApp::implementation
{
    FolderSidebarItem::FolderSidebarItem(const winrt::hstring& displayName, const winrt::hstring& fullPath) :
        _displayName{ displayName },
        _fullPath{ fullPath }
    {
    }

    FolderSidebarControl::FolderSidebarControl() :
        _folders{ winrt::single_threaded_observable_vector<winrt::TerminalApp::FolderSidebarItem>() }
    {
        InitializeComponent();

        _deleteMenuItem = MenuFlyoutItem{};
        _deleteMenuItem.Text(L"删除");
        FontIcon deleteIcon{};
        deleteIcon.FontFamily(Media::FontFamily{ L"Segoe MDL2 Assets" });
        deleteIcon.Glyph(L"\xE74D");
        _deleteMenuItem.Icon(deleteIcon);
        _deleteMenuItem.Click({ this, &FolderSidebarControl::_onDeleteMenuItemClick });

        _folderContextFlyout = MenuFlyout{};
        _folderContextFlyout.Items().Append(_deleteMenuItem);
        RootGrid().Resources().Insert(winrt::box_value(L"FolderContextFlyout"), _folderContextFlyout);

        _foldersChangedRevoker = _folders.VectorChanged(winrt::auto_revoke, [this](auto&&, auto&&) {
            _updateActiveItems();
        });

        _loadedRevoker = Loaded(winrt::auto_revoke, { this, &FolderSidebarControl::_onLoaded });
        _unloadedRevoker = Unloaded(winrt::auto_revoke, { this, &FolderSidebarControl::_onUnloaded });

        _applyContentColumnWidth();
    }

    FolderSidebarControl::~FolderSidebarControl()
    {
        _xamlRootChangedRevoker.revoke();
        _loadedRevoker.revoke();
        _unloadedRevoker.revoke();
        _foldersChangedRevoker.revoke();
    }

    void FolderSidebarControl::IsSidebarOpen(bool value)
    {
        if (_isSidebarOpen != value)
        {
            _isSidebarOpen = value;
            if (_isSidebarOpen)
            {
                _applyContentColumnWidth();
            }
            PropertyChanged.raise(*this, Data::PropertyChangedEventArgs{ L"IsSidebarOpen" });
        }
    }

    void FolderSidebarControl::SidebarWidth(double value)
    {
        const auto clamped = std::clamp(value, MinSidebarWidth, MaxSidebarWidth);
        if (_sidebarWidth != clamped)
        {
            _sidebarWidth = clamped;
            PropertyChanged.raise(*this, Data::PropertyChangedEventArgs{ L"SidebarWidth" });
        }
        _applyContentColumnWidth();
    }

    void FolderSidebarControl::ActiveFolderPath(const winrt::hstring& value)
    {
        if (!_pathsEqual(_activeFolderPath, value) || _activeFolderPath != value)
        {
            _activeFolderPath = value;
            PropertyChanged.raise(*this, Data::PropertyChangedEventArgs{ L"ActiveFolderPath" });
        }
        _updateActiveItems();
    }

    bool FolderSidebarControl::_pathsEqual(std::wstring_view a, std::wstring_view b) noexcept
    {
        if (a.empty() && b.empty())
        {
            return true;
        }
        if (a.empty() || b.empty())
        {
            return false;
        }
        return CompareStringOrdinal(a.data(), gsl::narrow_cast<int>(a.size()), b.data(), gsl::narrow_cast<int>(b.size()), TRUE) == CSTR_EQUAL;
    }

    double FolderSidebarControl::_clampWidthForCurrentWindow(double desiredWidth) const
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

    void FolderSidebarControl::_applyContentColumnWidth()
    {
        if (const auto col = ContentColumn())
        {
            const auto effectiveWidth = _clampWidthForCurrentWindow(_sidebarWidth);
            col.Width(GridLengthHelper::FromPixels(effectiveWidth));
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

    void FolderSidebarControl::_setResizeCursor(bool resize) const noexcept
    {
        try
        {
            if (const auto coreWindow = CoreWindow::GetForCurrentThread())
            {
                coreWindow.PointerCursor(CoreCursor{
                    resize ? CoreCursorType::SizeWestEast : CoreCursorType::Arrow,
                    0
                });
            }
        }
        CATCH_LOG();
    }

    void FolderSidebarControl::_finishResize(bool releaseCapture)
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
        if (!_isPointerOverResizeHandle)
        {
            _setResizeCursor(false);
        }
        WidthChangeCompleted.raise(*this, _sidebarWidth);
    }

    void FolderSidebarControl::_onLoaded(const IInspectable& /*sender*/, const RoutedEventArgs& /*e*/)
    {
        _xamlRootChangedRevoker.revoke();
        if (const auto root = XamlRoot())
        {
            _xamlRootChangedRevoker = root.Changed(winrt::auto_revoke, { this, &FolderSidebarControl::_onXamlRootChanged });
        }
        _applyContentColumnWidth();
    }

    void FolderSidebarControl::_onUnloaded(const IInspectable& /*sender*/, const RoutedEventArgs& /*e*/)
    {
        _xamlRootChangedRevoker.revoke();
        _finishResize(true);
    }

    void FolderSidebarControl::_onXamlRootChanged(const Windows::UI::Xaml::XamlRoot& /*sender*/, const Windows::UI::Xaml::XamlRootChangedEventArgs& /*e*/)
    {
        _applyContentColumnWidth();
    }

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

    void FolderSidebarControl::_OnResizePointerEntered(const IInspectable& /*sender*/, const PointerRoutedEventArgs& /*e*/)
    {
        _isPointerOverResizeHandle = true;
        _setResizeCursor(true);
    }

    void FolderSidebarControl::_OnResizePointerExited(const IInspectable& /*sender*/, const PointerRoutedEventArgs& /*e*/)
    {
        _isPointerOverResizeHandle = false;
        if (!_isResizing)
        {
            _setResizeCursor(false);
        }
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
                _setResizeCursor(true);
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
}
