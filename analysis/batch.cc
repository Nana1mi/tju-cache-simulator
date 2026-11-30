// Replay every design with the same Cache class as the graded Part A executable.
#include "cache.h"
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <vector>
#include <sstream>
#include <string>
struct Ref { char op; uint32_t addr; };
struct Design { unsigned block, size, ways, repl, write; };
int main(int argc, char** argv) {
    if (argc != 2) return 2;
    std::ifstream trace(argv[1]);
    std::vector<Ref> refs;
    Ref ref;
    while (trace >> ref.op >> std::hex >> ref.addr) refs.push_back(ref);
    if (!trace.eof() || refs.empty()) return 2;
    std::vector<Design> jobs;
    Design d;
    while (std::cin >> d.block >> d.size >> d.ways >> d.repl >> d.write) jobs.push_back(d);
    std::vector<std::string> rows(jobs.size());
    #pragma omp parallel for schedule(dynamic, 8)
    for (int i=0; i<static_cast<int>(jobs.size()); ++i) {
        const Design& p=jobs[i];
        Cache c(p.block,p.size,p.ways,p.repl,p.write);
        for (const Ref& r : refs) c.access(r.op,r.addr);
        std::ostringstream row;
        row << p.block << ',' << p.size << ',' << p.ways << ',' << p.repl << ',' << p.write << ','
            << c.get_reads() << ',' << c.get_read_misses() << ',' << c.get_writes() << ',' << c.get_write_misses() << ','
            << c.get_writebacks() << ',' << c.get_total_memory_traffic() << ',' << std::setprecision(14) << c.get_average_access_time();
        rows[i]=row.str();
    }
    for (const auto& row : rows) std::cout << row << '\n';
}
