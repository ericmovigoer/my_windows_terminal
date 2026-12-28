// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "GlobalAppearanceViewModel.h"
#include "GlobalAppearanceViewModel.g.cpp"
#include "EnumEntry.h"

using namespace winrt;
using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::UI::Xaml::Navigation;
using namespace winrt::Windows::UI::Xaml::Controls;
using namespace winrt::Microsoft::Terminal::Settings::Model;
using namespace winrt::Windows::Foundation::Collections;

namespace winrt::Microsoft::Terminal::Settings::Editor::implementation
{
    constexpr std::wstring_view systemThemeName{ L"system" };
    constexpr std::wstring_view darkThemeName{ L"dark" };
    constexpr std::wstring_view lightThemeName{ L"light" };
    constexpr std::wstring_view legacySystemThemeName{ L"legacySystem" };
    constexpr std::wstring_view legacyDarkThemeName{ L"legacyDark" };
    constexpr std::wstring_view legacyLightThemeName{ L"legacyLight" };

    GlobalAppearanceViewModel::GlobalAppearanceViewModel(Model::GlobalAppSettings globalSettings, Model::WindowSettings windowSettings) :
        _GlobalSettings{ globalSettings },
        _WindowSettings{ windowSettings },
        _ThemeList{ single_threaded_observable_vector<Model::Theme>() }
    {
        INITIALIZE_BINDABLE_ENUM_SETTING(NewTabPosition, NewTabPosition, NewTabPosition, L"Globals_NewTabPosition", L"Content");
        INITIALIZE_BINDABLE_ENUM_SETTING(TabWidthMode, TabViewWidthMode, winrt::Microsoft::UI::Xaml::Controls::TabViewWidthMode, L"Globals_TabWidthMode", L"Content");
        _UpdateThemeList();
    }

    // Function Description:
    // - Updates the list of all themes available to choose from.
    void GlobalAppearanceViewModel::_UpdateThemeList()
    {
        // Surprisingly, though this is called every time we navigate to the page,
        // the list does not keep growing on each navigation.
        const auto& ThemeMap{ _GlobalSettings.Themes() };
        for (const auto& pair : ThemeMap)
        {
            _ThemeList.Append(pair.Value());
        }
    }

    winrt::Windows::Foundation::IInspectable GlobalAppearanceViewModel::CurrentTheme()
    {
        return _GlobalSettings.CurrentTheme(_WindowSettings);
    }

    // Get the name out of the newly selected item, stash that as the Theme name
    // set for the globals. That controls which theme is actually the current
    // theme.
    void GlobalAppearanceViewModel::CurrentTheme(const winrt::Windows::Foundation::IInspectable& tag)
    {
        if (const auto& theme{ tag.try_as<Model::Theme>() })
        {
            _WindowSettings.Theme(Model::ThemePair{ theme.Name() });
        }
    }

    // Method Description:
    // - Convert the names of the inbox themes to some more descriptive,
    //   well-known values. If the passed in theme isn't an inbox one, then just
    //   return its set Name.
    //    - "light" becomes "Light"
    //    - "dark" becomes "Dark"
    //    - "system" becomes "Use Windows theme"
    // - These values are all localized based on the app language.
    // Arguments:
    // - theme: the theme to get the display name for.
    // Return Value:
    // - the potentially localized name to use for this Theme.
    winrt::hstring GlobalAppearanceViewModel::ThemeNameConverter(const Model::Theme& theme)
    {
        if (theme.Name() == darkThemeName)
        {
            return RS_(L"Globals_ThemeDark/Content");
        }
        else if (theme.Name() == lightThemeName)
        {
            return RS_(L"Globals_ThemeLight/Content");
        }
        else if (theme.Name() == systemThemeName)
        {
            return RS_(L"Globals_ThemeSystem/Content");
        }
        else if (theme.Name() == legacyDarkThemeName)
        {
            return RS_(L"Globals_ThemeDarkLegacy/Content");
        }
        else if (theme.Name() == legacyLightThemeName)
        {
            return RS_(L"Globals_ThemeLightLegacy/Content");
        }
        else if (theme.Name() == legacySystemThemeName)
        {
            return RS_(L"Globals_ThemeSystemLegacy/Content");
        }
        return theme.Name();
    }

    bool GlobalAppearanceViewModel::InvertedDisableAnimations()
    {
        return !_WindowSettings.DisableAnimations();
    }

    void GlobalAppearanceViewModel::InvertedDisableAnimations(bool value)
    {
        _WindowSettings.DisableAnimations(!value);
    }

    double GlobalAppearanceViewModel::TabTitleFontSize() const
    {
        return _WindowSettings.TabTitleFontSize();
    }

    void GlobalAppearanceViewModel::TabTitleFontSize(double value)
    {
        if (!std::isfinite(value))
        {
            _NotifyChanges(L"TabTitleFontSize");
            return;
        }

        const auto clamped = std::clamp(value, 8.0, 32.0);
        if (_WindowSettings.TabTitleFontSize() != clamped)
        {
            _WindowSettings.TabTitleFontSize(clamped);
            _NotifyChanges(L"TabTitleFontSize");
        }
        else if (clamped != value)
        {
            _NotifyChanges(L"TabTitleFontSize");
        }
    }

    winrt::Windows::Foundation::IReference<winrt::Microsoft::Terminal::Core::Color> GlobalAppearanceViewModel::ActiveTabBackgroundColor() const
    {
        return _WindowSettings.ActiveTabBackgroundColor();
    }

    void GlobalAppearanceViewModel::ActiveTabBackgroundColor(const winrt::Windows::Foundation::IReference<winrt::Microsoft::Terminal::Core::Color>& value)
    {
        if (value)
        {
            auto nextColor = value.Value();
            nextColor.A = 0xFF;

            if (const auto current = _WindowSettings.ActiveTabBackgroundColor())
            {
                const auto curColor = current.Value();
                if (curColor.R == nextColor.R && curColor.G == nextColor.G && curColor.B == nextColor.B && curColor.A == nextColor.A)
                {
                    return;
                }
            }

            _WindowSettings.ActiveTabBackgroundColor(nextColor);
        }
        else
        {
            if (!_WindowSettings.ActiveTabBackgroundColor())
            {
                return;
            }
            _WindowSettings.ActiveTabBackgroundColor(nullptr);
        }

        _NotifyChanges(L"ActiveTabBackgroundColor",
                       L"HasActiveTabBackgroundColor",
                       L"ActiveTabBackgroundColorPreviewBrush",
                       L"ActiveTabBackgroundColorDisplayText");
    }

    bool GlobalAppearanceViewModel::HasActiveTabBackgroundColor() const
    {
        return _WindowSettings.ActiveTabBackgroundColor() != nullptr;
    }

    winrt::Windows::UI::Xaml::Media::Brush GlobalAppearanceViewModel::ActiveTabBackgroundColorPreviewBrush() const
    {
        if (const auto colorRef = _WindowSettings.ActiveTabBackgroundColor())
        {
            const auto color = colorRef.Value();
            Windows::UI::Color uiColor{};
            uiColor.A = 0xFF;
            uiColor.R = color.R;
            uiColor.G = color.G;
            uiColor.B = color.B;
            return Media::SolidColorBrush{ uiColor };
        }
        return Media::SolidColorBrush{ Windows::UI::Colors::Transparent() };
    }

    winrt::hstring GlobalAppearanceViewModel::ActiveTabBackgroundColorDisplayText() const
    {
        if (const auto colorRef = _WindowSettings.ActiveTabBackgroundColor())
        {
            const auto color = colorRef.Value();
            return winrt::hstring{ fmt::format(FMT_COMPILE(L"#{:02X}{:02X}{:02X}"), color.R, color.G, color.B) };
        }
        return RS_(L"Globals_ActiveTabBackgroundColorDefault");
    }

    void GlobalAppearanceViewModel::ResetActiveTabBackgroundColor()
    {
        const auto hadValue = _WindowSettings.HasActiveTabBackgroundColor() || _WindowSettings.ActiveTabBackgroundColor() != nullptr;
        _WindowSettings.ClearActiveTabBackgroundColor();
        if (_WindowSettings.ActiveTabBackgroundColor() != nullptr)
        {
            _WindowSettings.ActiveTabBackgroundColor(nullptr);
        }
        if (hadValue)
        {
            _NotifyChanges(L"ActiveTabBackgroundColor",
                           L"HasActiveTabBackgroundColor",
                           L"ActiveTabBackgroundColorPreviewBrush",
                           L"ActiveTabBackgroundColorDisplayText");
        }
    }

    void GlobalAppearanceViewModel::ShowTitlebarToggled(const winrt::Windows::Foundation::IInspectable& /* sender */, const RoutedEventArgs& /* args */)
    {
        // Set AlwaysShowTabs to true if ShowTabsInTitlebar was toggled OFF -> ON
        if (!ShowTabsInTitlebar())
        {
            AlwaysShowTabs(true);
        }
    }
}
