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
    if (argc != 8) {
        std::fprintf(
            stderr,
            "Usage: %s <BLOCKSIZE> <L1_SIZE> <L1_ASSOC> <Victim_Cache_SIZE> "
            "<L2_SIZE> <L2_ASSOC> <trace_file>\n",
            argv[0]);
        return 1;
    }

    uint32_t block_size, l1_size, l1_assoc, vc_size, l2_size, l2_assoc;
    if (!(input::decimal(argv[1], block_size) &&
          input::decimal(argv[2], l1_size) &&
          input::decimal(argv[3], l1_assoc) &&
          input::decimal(argv[4], vc_size) &&
          input::decimal(argv[5], l2_size) &&
          input::decimal(argv[6], l2_assoc) &&
          input::geometry(block_size, l1_size, l1_assoc) && vc_size % block_size == 0 &&
          (!l2_size || input::geometry(block_size, l2_size, l2_assoc)))) {
        std::fprintf(stderr, "Invalid cache configuration\n");
        return 1;
    }
    std::string trace_path = argv[7];

    std::ifstream fp(trace_path.c_str());
    if (!fp) {
        std::fprintf(stderr, "Error: cannot open trace file '%s'\n", trace_path.c_str());
        return 1;
    }

    CacheHierarchy hierarchy(block_size, l1_size, l1_assoc, vc_size, l2_size, l2_assoc);

    if (!input::replay(fp, hierarchy)) return 1;
    hierarchy.print_results(get_basename(trace_path));
    return 0;
}
