#include "cache.h"

#include <stdint.h>
#include <cstdio>
#include "sim_input.h"
#include <string>

static std::string get_basename(const std::string& path) {
    size_t pos = path.find_last_of("/\\");
    if (pos == std::string::npos) {
        return path;
    }
    return path.substr(pos + 1);
}

int main(int argc, char* argv[]) {
    if (argc != 7) {
        std::fprintf(
            stderr,
            "Usage: %s <L1_BLOCKSIZE> <L1_SIZE> <L1_ASSOC> "
            "<L1_REPLACEMENT_POLICY> <L1_WRITE_POLICY> <trace_file>\n",
            argv[0]);
        return 1;
    }

    uint32_t block_size, cache_size, assoc, repl_policy, write_policy;
    if (!(input::decimal(argv[1], block_size) &&
          input::decimal(argv[2], cache_size) &&
          input::decimal(argv[3], assoc) &&
          input::decimal(argv[4], repl_policy) &&
          input::decimal(argv[5], write_policy) &&
          input::geometry(block_size, cache_size, assoc) && repl_policy <= 1 && write_policy <= 1)) {
        std::fprintf(stderr, "Invalid cache configuration\n");
        return 1;
    }
    std::string trace_path = argv[6];

    std::ifstream fp(trace_path.c_str());
    if (!fp) {
        std::fprintf(stderr, "Error: cannot open trace file '%s'\n", trace_path.c_str());
        return 1;
    }

    Cache l1(block_size, cache_size, assoc, repl_policy, write_policy);

    if (!input::replay(fp, l1)) return 1;
    l1.print_results(get_basename(trace_path));
    return 0;
}
