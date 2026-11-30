#ifndef CACHE_HIERARCHY_H
#define CACHE_HIERARCHY_H

#include <stdint.h>
#include <string>
#include <vector>

struct CacheLine {
    bool valid;
    bool dirty;
    uint32_t tag;
    uint32_t lru_counter;

    CacheLine() : valid(false), dirty(false), tag(0), lru_counter(0) {}
};

struct CacheSet {
    std::vector<CacheLine> lines;

    explicit CacheSet(uint32_t assoc) : lines(assoc) {}
};

// Generic LRU + WBWA Cache level (can represent L1, Victim Cache, or L2)
class CacheLevel {
public:
    CacheLevel(uint32_t block_size, uint32_t cache_size, uint32_t assoc);

    bool enabled() const { return enabled_; }
    uint32_t block_size() const { return block_size_; }
    uint32_t cache_size() const { return cache_size_; }
    uint32_t assoc() const { return assoc_; }
    uint32_t num_sets() const { return num_sets_; }
    uint32_t offset_bits() const { return offset_bits_; }
    uint32_t index_bits() const { return index_bits_; }

    uint64_t reads() const { return reads_; }
    uint64_t read_misses() const { return read_misses_; }
    uint64_t writes() const { return writes_; }
    uint64_t write_misses() const { return write_misses_; }
    uint64_t writebacks() const { return writebacks_; }

    // Standard L2-style access (LRU + WBWA, next level is main memory)
    void access_standalone(bool is_write, uint32_t addr);

    // Low-level helpers used by L1 + Victim Cache coordination
    uint32_t get_index(uint32_t addr) const;
    uint32_t get_tag(uint32_t addr) const;
    uint32_t reconstruct_addr(uint32_t set_idx, uint32_t tag) const;

    int find_way(uint32_t set_idx, uint32_t tag) const;
    int find_invalid_way(uint32_t set_idx) const;
    uint32_t find_lru_way(uint32_t set_idx) const;
    void update_lru(uint32_t set_idx, uint32_t way, bool was_valid);

    CacheSet& set_at(uint32_t set_idx) { return sets_[set_idx]; }
    const CacheSet& set_at(uint32_t set_idx) const { return sets_[set_idx]; }

    void inc_reads() { reads_++; }
    void inc_read_misses() { read_misses_++; }
    void inc_writes() { writes_++; }
    void inc_write_misses() { write_misses_++; }
    void inc_writebacks() { writebacks_++; }

    void print_contents_lru_order(const char* header) const;

private:
    bool enabled_;
    uint32_t block_size_;
    uint32_t cache_size_;
    uint32_t assoc_;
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
};

class CacheHierarchy {
public:
    CacheHierarchy(uint32_t block_size,
                   uint32_t l1_size,
                   uint32_t l1_assoc,
                   uint32_t vc_size,
                   uint32_t l2_size,
                   uint32_t l2_assoc);

    void access(char op, uint32_t addr);
    void print_results(const std::string& trace_name) const;

    double get_l1_miss_rate() const;
    double get_l2_miss_rate() const;
    uint64_t get_total_memory_traffic() const;
    double get_average_access_time() const;

private:
    uint32_t block_size_;
    uint32_t l1_size_;
    uint32_t l1_assoc_;
    uint32_t vc_size_;
    uint32_t l2_size_;
    uint32_t l2_assoc_;

    CacheLevel l1_;
    CacheLevel vc_;
    CacheLevel l2_;

    uint64_t swaps_;
    uint64_t vc_writebacks_;

    void send_write_to_next(uint32_t addr);
    void send_read_to_next(uint32_t addr);
};

#endif  // CACHE_HIERARCHY_H
