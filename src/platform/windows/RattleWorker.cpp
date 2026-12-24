#include "platform/windows/RattleWorker.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#define NOGDI
#include <windows.h>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace rattle {
    namespace {
        struct Handle {
            HANDLE value{};
            Handle() = default;
            Handle(const Handle &) = delete;
            Handle &operator=(const Handle &) = delete;
            ~Handle() {
                if (value && value != INVALID_HANDLE_VALUE)
                    CloseHandle(value);
            }
        };

        [[noreturn]] void fail(const char *what) {
            throw std::system_error(static_cast<int>(GetLastError()), std::system_category(), what);
        }

        // One request at a time. Closing the input sends EOF to the worker.
        class Worker {
            static constexpr DWORD kPipeSize = 1 << 18; // larger messages take turns with the worker
            static constexpr std::uint32_t kLargestReply = 1 << 28;
            Handle process, output, input;
            std::mutex pipe;
            bool usable = true;
            ULONGLONG patience = 60000; // milliseconds; WSL may have to boot before the first reply

        public:
            explicit Worker(const std::filesystem::path &directory) {
                if (!std::filesystem::is_regular_file(directory / "stahl_plan"))
                    throw std::runtime_error("Missing stahl_plan next to the game. Run bash rattle/build.sh in WSL.");

                SECURITY_ATTRIBUTES attr{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
                Handle reader, writer, errors;
                if (!CreatePipe(&reader.value, &input.value, &attr, kPipeSize) ||
                    !CreatePipe(&output.value, &writer.value, &attr, kPipeSize) ||
                    !SetHandleInformation(input.value, HANDLE_FLAG_INHERIT, 0) ||
                    !SetHandleInformation(output.value, HANDLE_FLAG_INHERIT, 0))
                    fail("Create Rattle pipes");

                errors.value = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_WRITE | FILE_SHARE_READ, &attr,
                                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
                if (errors.value == INVALID_HANDLE_VALUE)
                    fail("Open Rattle error stream");

                wchar_t system[MAX_PATH];
                const UINT length = GetSystemDirectoryW(system, MAX_PATH);
                if (!length || length >= MAX_PATH)
                    fail("Locate WSL");
                const auto wsl = std::filesystem::path(system) / "wsl.exe";
                wchar_t command[] = L"wsl.exe -d Ubuntu-24.04 --exec ./stahl_plan";
                STARTUPINFOW startup{};
                startup.cb = sizeof(startup);
                startup.dwFlags = STARTF_USESTDHANDLES;
                startup.hStdInput = reader.value;
                startup.hStdOutput = writer.value;
                startup.hStdError = errors.value;
                PROCESS_INFORMATION child{};
                if (!CreateProcessW(wsl.c_str(), command, nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr,
                                    directory.c_str(), &startup, &child))
                    fail("Start the Rattle worker in WSL");
                process.value = child.hProcess;
                CloseHandle(child.hThread);
            }

            Bytes exchange(std::span<const std::uint8_t> request) {
                std::scoped_lock lock(pipe);
                // After a failure, the next bytes in the pipe could belong to the previous request.
                if (!std::exchange(usable, false))
                    throw std::runtime_error("The Rattle worker failed earlier. Restart the game");

                const auto size = static_cast<std::uint32_t>(request.size());
                Bytes message(sizeof(size) + request.size());
                std::memcpy(message.data(), &size, sizeof(size));
                std::ranges::copy(request, message.begin() + sizeof(size));
                DWORD written{};
                if (!WriteFile(input.value, message.data(), static_cast<DWORD>(message.size()), &written, nullptr) ||
                    written != message.size())
                    throw std::runtime_error("The Rattle worker stopped before reading the request");

                const auto started = GetTickCount64();
                std::uint32_t length{};
                read(&length, sizeof(length), started);
                if (length > kLargestReply)
                    throw std::runtime_error("Oversized reply from the Rattle worker");
                Bytes reply(length);
                read(reply.data(), length, started);
                patience = 15000;
                usable = true;
                return reply;
            }

        private:
            void read(void *to, DWORD size, ULONGLONG started) {
                auto *next = static_cast<std::uint8_t *>(to);
                while (size) {
                    DWORD available{}, received{};
                    if (!PeekNamedPipe(output.value, nullptr, 0, nullptr, &available, nullptr))
                        throw std::runtime_error(
                            "The Rattle worker stopped. Check Ubuntu-24.04 and run rattle/test_campaign.py.");
                    if (!available) {
                        // Sleep can take a whole timer period, which is too long for a route during the game.
                        const auto elapsed = GetTickCount64() - started;
                        if (elapsed >= patience)
                            throw std::runtime_error("The Rattle worker timed out");
                        if (elapsed < 50)
                            SwitchToThread();
                        else
                            Sleep(1);
                        continue;
                    }
                    if (!ReadFile(output.value, next, std::min(size, available), &received, nullptr))
                        fail("Read from the Rattle worker");
                    next += received;
                    size -= received;
                }
            }
        };
    } // namespace

    Exchange startWorker(const std::filesystem::path &directory) {
        return [worker = std::make_shared<Worker>(directory)](std::span<const std::uint8_t> request) {
            return worker->exchange(request);
        };
    }
} // namespace rattle
