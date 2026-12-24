#include "app/CommandLine.h"
#include "app/Game.h"
#include "platform/windows/Window.h"

#include <shellapi.h> // needs <windows.h>, which Window.h provides

#include <cstdio>
#include <exception>
#include <memory>
#include <print>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// A GUI process starts without usable standard streams. Send those of a scripted run to the console of the
// parent process if there is one, keep redirections to files or pipes, and discard the output otherwise.
// A shell doesn't wait for the game: lines from it would cover the prompt, which then seems to be missing.
namespace {
void connectStandardStreams(bool scripted) {
    const bool console = scripted && AttachConsole(ATTACH_PARENT_PROCESS) != FALSE;
    for (const auto &[id, stream] : {std::pair{STD_OUTPUT_HANDLE, stdout}, std::pair{STD_ERROR_HANDLE, stderr}}) {
        const HANDLE handle = GetStdHandle(id);
        const bool valid = handle && handle != INVALID_HANDLE_VALUE && GetFileType(handle) != FILE_TYPE_UNKNOWN;
        FILE *reopened = nullptr;
        if (!valid)
            freopen_s(&reopened, console ? "CONOUT$" : "NUL", "w", stream);
        else if (GetFileType(handle) == FILE_TYPE_CHAR && console)
            freopen_s(&reopened, "CONOUT$", "w", stream);
    }
}

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    // Captures and checks are scripted: report errors to the caller instead of waiting at a message box.
    const bool scripted = std::wstring_view{GetCommandLineW()}.contains(L"--capture") ||
                          std::wstring_view{GetCommandLineW()}.contains(L"--check-");
    connectStandardStreams(scripted);

    try {
        int count = 0;
        using ArgumentList = std::unique_ptr<LPWSTR[], decltype([](LPWSTR *list) { LocalFree(list); })>;
        const ArgumentList owner{CommandLineToArgvW(GetCommandLineW(), &count)};
        if (!owner)
            throw std::runtime_error("Could not read the command line");
        const std::span args{owner.get(), static_cast<std::size_t>(count)};
        run(parseOptions(args));
    } catch (const std::exception &e) {
        if (scripted) {
            OutputDebugStringA(e.what());
            std::println(stderr, "{}", e.what());
        } else {
            MessageBoxW(nullptr, widen(e.what()).c_str(), L"Stahlhölle", MB_OK | MB_ICONERROR);
        }

        return 1;
    }

    return 0;
}
