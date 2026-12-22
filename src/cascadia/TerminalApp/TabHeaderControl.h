// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#pragma once

#include "winrt/Microsoft.UI.Xaml.Controls.h"

#include "TabHeaderControl.g.h"

namespace winrt::TerminalApp::implementation
{
    struct TabHeaderControl : TabHeaderControlT<TabHeaderControl>
    {
        TabHeaderControl();
        void BeginRename();

        void RenameBoxLostFocusHandler(const winrt::Windows::Foundation::IInspectable& sender,
                                       const winrt::Windows::UI::Xaml::RoutedEventArgs& e);

        bool InRename();

        til::event<TerminalApp::TitleChangeRequestedArgs> TitleChangeRequested;
        til::typed_event<> RenameEnded;

        til::property_changed_event PropertyChanged;
        WINRT_OBSERVABLE_PROPERTY(winrt::hstring, Title, PropertyChanged.raise);
        WINRT_OBSERVABLE_PROPERTY(double, TitleFontSize, PropertyChanged.raise, 12.0);
        WINRT_OBSERVABLE_PROPERTY(double, RenamerMaxWidth, PropertyChanged.raise);
        WINRT_OBSERVABLE_PROPERTY(winrt::TerminalApp::TerminalTabStatus, TabStatus, PropertyChanged.raise);

    private:
        bool _receivedKeyDown{ false };
        bool _renameCancelled{ false };
        bool _isLoaded{ false };
        bool _isAgentSpinnerRunning{ false };

        winrt::Windows::UI::Xaml::Data::INotifyPropertyChanged::PropertyChanged_revoker _tabStatusPropertyChangedRevoker;
        winrt::Windows::UI::Xaml::FrameworkElement::Loaded_revoker _loadedRevoker;
        winrt::Windows::UI::Xaml::FrameworkElement::Unloaded_revoker _unloadedRevoker;

        void _CloseRenameBox();
        void _AttachTabStatusHandlers();
        void _UpdateProgressIndicators();
        void _UpdateAgentNameVisibility();
    };
}

namespace winrt::TerminalApp::factory_implementation
{
    BASIC_FACTORY(TabHeaderControl);
}
