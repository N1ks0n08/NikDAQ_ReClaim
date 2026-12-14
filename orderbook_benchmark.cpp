// Standard headers FIRST, at global scope (explained below)
#include <map>
#include <deque>
#include <unordered_map>
#include <vector>
#include <string>
#include <functional>   // std::greater, used by the naive engine
#include <cstdint>
#include <cstddef>
#include <algorithm>
#include <iostream>
#include <random>
#include <chrono>
#include <cstdio>

namespace naive { 
#include "Orderbook.hpp" 
}
namespace v2 { 
#include "OrderbookV2.hpp" 
}

using Clock = std::chrono::steady_clock;

int main() {
    

    return 0;
}
