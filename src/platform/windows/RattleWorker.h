#pragma once
#include "platform/RattleLink.h"

#include <filesystem>

namespace rattle {
    // Starts stahl_plan from `directory` in WSL. The worker ends with the last copy of the result.
    Exchange startWorker(const std::filesystem::path &directory);
}
