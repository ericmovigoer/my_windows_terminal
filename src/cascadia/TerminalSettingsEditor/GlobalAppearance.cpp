// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "GlobalAppearance.h"
#include "GlobalAppearance.g.cpp"

#include <WtExeUtils.h>

using namespace winrt;
using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::UI::Xaml::Navigation;
using namespace winrt::Windows::UI::Xaml::Controls;
using namespace winrt::Microsoft::Terminal::Settings::Model;
using namespace winrt::Windows::Foundation::Collections;

namespace winrt::Microsoft::Terminal::Settings::Editor::implementation
{
    GlobalAppearance::GlobalAppearance()
    {
        InitializeComponent();
    }

    void GlobalAppearance::OnNavigatedTo(const NavigationEventArgs& e)
    {
        const auto args = e.Parameter().as<Editor::NavigateToPageArgs>();
        _ViewModel = args.ViewModel().as<Editor::GlobalAppearanceViewModel>();
        BringIntoViewWhenLoaded(args.ElementToFocus());

        TraceLoggingWrite(
            g_hTerminalSettingsEditorProvider,
            "NavigatedToPage",
            TraceLoggingDescription("Event emitted when the user navigates to a page in the settings UI"),
            TraceLoggingValue("globalAppearance", "PageId", "The identifier of the page that was navigated to"),
            TraceLoggingKeyword(MICROSOFT_KEYWORD_MEASURES),
            TelemetryPrivacyDataTag(PDT_ProductAndServiceUsage));
    }

    void GlobalAppearance::_ActiveTabBackgroundColorFlyout_Opening(const winrt::Windows::Foundation::IInspectable& /*sender*/,
                                                                   const winrt::Windows::Foundation::IInspectable& /*e*/)
    {
        if (!ViewModel())
        {
            return;
        }

        _suppressColorPickerChanged = true;
        const auto resetSuppress = wil::scope_exit([this]() noexcept {
            _suppressColorPickerChanged = false;
        });

        Windows::UI::Color initialColor{};
        initialColor.A = 0xFF;
        if (const auto colorRef = ViewModel().ActiveTabBackgroundColor())
        {
            const auto color = colorRef.Value();
            initialColor.R = color.R;
            initialColor.G = color.G;
            initialColor.B = color.B;
        }
        else
        {
            initialColor.R = 0x00;
            initialColor.G = 0x78;
            initialColor.B = 0xD4;
        }

        _activeTabBackgroundColorPicker().Color(initialColor);
    }

    void GlobalAppearance::_ActiveTabBackgroundColorPicker_ColorChanged(const winrt::Microsoft::UI::Xaml::Controls::ColorPicker& /*sender*/,
                                                                        const winrt::Microsoft::UI::Xaml::Controls::ColorChangedEventArgs& args)
    {
        if (_suppressColorPickerChanged || !ViewModel())
        {
            return;
        }

        const auto color = args.NewColor();
        winrt::Microsoft::Terminal::Core::Color coreColor{};
        coreColor.R = color.R;
        coreColor.G = color.G;
        coreColor.B = color.B;
        coreColor.A = 0xFF;
        ViewModel().ActiveTabBackgroundColor(coreColor);
    }

    void GlobalAppearance::_ActiveTabBackgroundColorResetButton_Click(const winrt::Windows::Foundation::IInspectable& /*sender*/,
                                                                      const winrt::Windows::UI::Xaml::RoutedEventArgs& /*e*/)
    {
        if (ViewModel())
        {
            ViewModel().ResetActiveTabBackgroundColor();
        }
    }
}
