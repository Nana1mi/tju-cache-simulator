#ifndef CACHE_H
#define CACHE_H

#include <stdint.h>
#include <string>
#include <vector>

struct CacheLine {
    bool valid;
    bool dirty;
    uint32_t tag;
    uint32_t lru_counter;
    uint64_t lfu_count;

    CacheLine() : valid(false), dirty(false), tag(0), lru_counter(0), lfu_count(0) {}
};

struct CacheSet {
    std::vector<CacheLine> lines;
    uint64_t set_age;

    explicit CacheSet(uint32_t assoc) : lines(assoc), set_age(0) {}
};

class Cache {
public:
    Cache(uint32_t block_size,
          uint32_t cache_size,
          uint32_t assoc,
          uint32_t repl_policy,
          uint32_t write_policy);

    void access(char op, uint32_t addr);
    void print_results(const std::string& trace_name) const;

    uint64_t get_reads() const { return reads_; }
    uint64_t get_read_misses() const { return read_misses_; }
    uint64_t get_writes() const { return writes_; }
    uint64_t get_write_misses() const { return write_misses_; }
    uint64_t get_writebacks() const { return writebacks_; }
    uint64_t get_total_memory_traffic() const;
    double get_miss_rate() const;
    double get_average_access_time() const;

private:
    uint32_t block_size_;
    uint32_t cache_size_;
    uint32_t assoc_;
    uint32_t repl_policy_;   // 0: LRU, 1: Dynamic Aging LFU
    uint32_t write_policy_;  // 0: WBWA, 1: WTNA

    uint32_t num_sets_;
    uint32_t offset_bits_;
    uint32_t index_bits_;

    std::vector<CacheSet> sets_;

    uint64_t reads_;
    uint64_t read_misses_;
    uint64_t writes_;
    uint64_t write_misses_;
    uint64_t writebacks_;

    static uint32_t log2_exact(uint32_t val);
    void update_lru_on_access(CacheSet& set, uint32_t way, bool was_valid);
    uint32_t select_victim(const CacheSet& set) const;
    void allocate_block(CacheSet& set, uint32_t tag, bool is_write);
};

#endif  // CACHE_H
