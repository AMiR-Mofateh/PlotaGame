#include "Search.h"

namespace plota {

int searchThreads(int wanted)
{
    const int cores = int(std::thread::hardware_concurrency());
    return std::clamp(cores - 2, 1, std::max(1, wanted));
}

} // namespace plota
