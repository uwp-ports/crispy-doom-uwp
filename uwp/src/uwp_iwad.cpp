#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.Storage.Pickers.h>
#include <winrt/Windows.UI.Core.h>
#include <winrt/Windows.UI.Popups.h>
#include <windows.h>
#include <filesystem>
#include <fstream>
#include <string>

#include "uwp_iwad.h"

using namespace winrt;
using namespace winrt::Windows::Foundation;

using namespace winrt::Windows::Storage;
using namespace winrt::Windows::Storage::Pickers;
using namespace winrt::Windows::UI::Core;
using namespace winrt::Windows::UI::Popups;

template <typename Async> static auto WaitAsync(Async const &op)
{
    auto dispatcher = CoreWindow::GetForCurrentThread().Dispatcher();

    while (op.Status() == AsyncStatus::Started)
    {
        dispatcher.ProcessEvents(CoreProcessEventsOption::ProcessAllIfPresent);
        Sleep(10);
    }

    return op.GetResults();
}

static std::string PickFolder()
{
    MessageDialog dialog(L"Select the folder that contains your IWAD files:"
                         L"(doom.wad, doom2.wad, etc).",
                         L"Choose IWAD folder");
    dialog.Commands().Append(UICommand(L"OK"));
    WaitAsync(dialog.ShowAsync());

    FolderPicker picker;
    picker.SuggestedStartLocation(PickerLocationId::ComputerFolder);
    picker.FileTypeFilter().Append(L"*");

    StorageFolder folder = WaitAsync(picker.PickSingleFolderAsync());
    if (!folder)
        return {};

    return to_string(folder.Path());
}

extern "C" const char *uwp_GetIWADDir(void)
{
    static std::string dir;

    try
    {
        std::filesystem::path cfg =
            std::filesystem::path(ApplicationData::Current().LocalFolder().Path().c_str())
            / L"iwaddir.txt";

        {
            std::ifstream in(cfg, std::ios::binary);
            if (in && std::getline(in, dir))
            {
                while (!dir.empty() && (dir.back() == '\r' || dir.back() == '\n'))
                    dir.pop_back();
                if (!dir.empty())
                    return dir.c_str();
            }
        }

        dir = PickFolder();
        if (dir.empty())
            return nullptr;

        std::ofstream out(cfg, std::ios::binary | std::ios::trunc);
        out << dir;
        return dir.c_str();
    }
    catch (hresult_error const &e)
    {
        OutputDebugStringW(e.message().c_str());
        return nullptr;
    }
}
