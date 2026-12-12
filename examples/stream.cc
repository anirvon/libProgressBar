#include "ProgressBar.h"

#include <chrono>
#include <cstdint>
#include <iostream>
#include <string>
#include <thread>

int main()
{
    // Use the file size to pace the example. The number of lines is unknown.
    const auto first = std::cin.tellg();
    std::streamoff bytes = 0;
    if (first != std::streampos(-1))
    {
        std::cin.seekg(0, std::ios::end);
        bytes = std::cin.tellg() - first;
        std::cin.clear();
        std::cin.seekg(first);
    }

    const auto start = std::chrono::steady_clock::now();
    progress::ProgressBar bar;
    std::uint64_t nonemptyLines = 0;
    std::string line;

    while (std::getline(std::cin, line))
    {
        if (!line.empty()) ++nonemptyLines;
        if (bytes > 0)
        {
            const auto consumed = std::cin.eof() ? bytes : std::cin.tellg() - first;
            std::this_thread::sleep_until(start + std::chrono::duration<double>(30.0 * consumed / bytes));
        }
        bar.advance();
    }

    bar.finish();
    std::cout << nonemptyLines << " nonempty lines\n";
}
