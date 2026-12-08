#pragma once
#include "App.g.h"

namespace winrt::Grove::implementation
{
    struct App : AppT<App>
    {
        App() = default;
        int32_t Unused();
        void Unused(int32_t value);
        void OnLaunched(winrt::Windows::ApplicationModel::Activation::LaunchActivatedEventArgs const& args);
    };
}

namespace winrt::Grove::factory_implementation
{
    struct App : AppT<App, implementation::App>
    {
    };
}
