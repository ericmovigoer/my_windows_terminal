// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#pragma once

#include "FolderSidebarItem.g.h"
#include "FolderSidebarControl.g.h"

namespace winrt::TerminalApp::implementation
{
    struct FolderSidebarItem : FolderSidebarItemT<FolderSidebarItem>
    {
        FolderSidebarItem(const winrt::hstring& displayName, const winrt::hstring& fullPath);

        winrt::hstring DisplayName() const noexcept { return _displayName; }
        winrt::hstring FullPath() const noexcept { return _fullPath; }

        til::property_changed_event PropertyChanged;
        WINRT_OBSERVABLE_PROPERTY(bool, IsActive, PropertyChanged.raise, false);

    private:
        winrt::hstring _displayName;
        winrt::hstring _fullPath;
    };

    struct FolderSidebarControl : FolderSidebarControlT<FolderSidebarControl>
    {
        static constexpr double MinSidebarWidth = 140.0;
        static constexpr double MaxSidebarWidth = 500.0;
        static constexpr double DefaultSidebarWidth = 220.0;

        FolderSidebarControl();
        ~FolderSidebarControl();

        bool IsSidebarOpen() const noexcept { return _isSidebarOpen; }
        void IsSidebarOpen(bool value);

        double SidebarWidth() const noexcept { return _sidebarWidth; }
        void SidebarWidth(double value);

        winrt::hstring ActiveFolderPath() const noexcept { return _activeFolderPath; }
        void ActiveFolderPath(const winrt::hstring& value);

        Windows::Foundation::Collections::IObservableVector<winrt::TerminalApp::FolderSidebarItem> Folders() const noexcept { return _folders; }

        til::property_changed_event PropertyChanged;
        til::typed_event<winrt::TerminalApp::FolderSidebarControl, Windows::Foundation::IInspectable> ToggleRequested;
        til::typed_event<winrt::TerminalApp::FolderSidebarControl, winrt::hstring> FolderActivated;
        til::typed_event<winrt::TerminalApp::FolderSidebarControl, winrt::hstring> FolderDeleteRequested;
        til::typed_event<winrt::TerminalApp::FolderSidebarControl, double> WidthChangeCompleted;

        void _OnToggleButtonClick(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& e);
        void _OnFolderItemDoubleTapped(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Input::DoubleTappedRoutedEventArgs& e);
        void _OnFolderItemRightTapped(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Input::RightTappedRoutedEventArgs& e);

        void _OnResizePointerEntered(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Input::PointerRoutedEventArgs& e);
        void _OnResizePointerExited(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Input::PointerRoutedEventArgs& e);
        void _OnResizePointerPressed(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Input::PointerRoutedEventArgs& e);
        void _OnResizePointerMoved(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Input::PointerRoutedEventArgs& e);
        void _OnResizePointerReleased(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Input::PointerRoutedEventArgs& e);
        void _OnResizePointerCaptureLost(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Input::PointerRoutedEventArgs& e);

    private:
        friend struct FolderSidebarControlT<FolderSidebarControl>;

        static bool _pathsEqual(std::wstring_view a, std::wstring_view b) noexcept;
        double _clampWidthForCurrentWindow(double desiredWidth) const;
        void _applyContentColumnWidth();
        void _updateActiveItems();
        void _setResizeCursor(bool resize) const noexcept;
        void _finishResize(bool releaseCapture);
        void _onLoaded(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& e);
        void _onUnloaded(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& e);
        void _onXamlRootChanged(const Windows::UI::Xaml::XamlRoot& sender, const Windows::UI::Xaml::XamlRootChangedEventArgs& e);
        void _onDeleteMenuItemClick(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& e);

        bool _isSidebarOpen{ false };
        double _sidebarWidth{ DefaultSidebarWidth };
        winrt::hstring _activeFolderPath;
        Windows::Foundation::Collections::IObservableVector<winrt::TerminalApp::FolderSidebarItem> _folders{ nullptr };
        Windows::Foundation::Collections::IObservableVector<winrt::TerminalApp::FolderSidebarItem>::VectorChanged_revoker _foldersChangedRevoker;

        Windows::UI::Xaml::Controls::MenuFlyout _folderContextFlyout{ nullptr };
        Windows::UI::Xaml::Controls::MenuFlyoutItem _deleteMenuItem{ nullptr };
        winrt::hstring _contextMenuFolderPath;

        bool _isResizing{ false };
        bool _isPointerOverResizeHandle{ false };
        double _dragStartPointerX{ 0.0 };
        double _dragStartWidth{ DefaultSidebarWidth };

        Windows::UI::Xaml::FrameworkElement::Loaded_revoker _loadedRevoker;
        Windows::UI::Xaml::FrameworkElement::Unloaded_revoker _unloadedRevoker;
        Windows::UI::Xaml::XamlRoot::Changed_revoker _xamlRootChangedRevoker;
    };
}

namespace winrt::TerminalApp::factory_implementation
{
    BASIC_FACTORY(FolderSidebarItem);
    BASIC_FACTORY(FolderSidebarControl);
}
