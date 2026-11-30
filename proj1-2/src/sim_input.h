#ifndef SIM_INPUT_H
#define SIM_INPUT_H

#include <cerrno>
#include <cctype>
#include <stdint.h>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <limits>
#include <string>

namespace input {
inline bool decimal(const char* text, uint32_t& value) {
    if (!text[0]) return false;
    for (const char* p = text; *p; ++p) if (*p < '0' || *p > '9') return false;
    char* end;
    errno = 0;
    unsigned long long n = ::strtoull(text, &end, 10);
    if (errno || *end || n > std::numeric_limits<uint32_t>::max()) return false;
    value = static_cast<uint32_t>(n);
    return true;
}
inline bool power_of_two(uint32_t n) { return n && !(n & (n - 1)); }
inline bool geometry(uint32_t block, uint32_t size, uint32_t ways) {
    uint64_t group = uint64_t(block) * ways;
    return power_of_two(block) && group && size % group == 0 && power_of_two(size / group);
}
inline bool space(char c) { return std::isspace(static_cast<unsigned char>(c)); }
template<class CacheModel>
bool replay(std::istream& trace, CacheModel& cache) {
    std::string line;
    unsigned long long line_number = 0;
    while (std::getline(trace, line)) {
        ++line_number;
        const char* p = line.c_str();
        while (space(*p)) ++p;
        if (!*p) continue;
        char op = *p++;
        bool valid_op = op == 'r' || op == 'R' || op == 'w' || op == 'W';
        if (valid_op && space(*p)) {
            while (space(*p)) ++p;
            if (std::isxdigit(static_cast<unsigned char>(*p))) {
                char* end;
                errno = 0;
                unsigned long long address = ::strtoull(p, &end, 16);
                while (space(*end)) ++end;
                if (!errno && !*end && address <= std::numeric_limits<uint32_t>::max()) {
                    cache.access(op, static_cast<uint32_t>(address));
                    continue;
                }
            }
        }
        std::cerr << "Invalid trace record at line " << line_number << '\n';
        return false;
    }
    if (trace.bad()) std::cerr << "Error reading trace\n";
    return !trace.bad();
}
}  // namespace input
#endif
