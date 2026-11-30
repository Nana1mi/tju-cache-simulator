#include "cache.h"

#include <cstdio>
#include <cstdlib>

uint32_t Cache::log2_exact(uint32_t val) {
    uint32_t bits = 0;
    while (val > 1) {
        val >>= 1;
        ++bits;
    }
    return bits;
}

Cache::Cache(uint32_t block_size,
             uint32_t cache_size,
             uint32_t assoc,
             uint32_t repl_policy,
             uint32_t write_policy)
    : block_size_(block_size),
      cache_size_(cache_size),
      assoc_(assoc),
      repl_policy_(repl_policy),
      write_policy_(write_policy),
      num_sets_(cache_size / (assoc * block_size)),
      offset_bits_(log2_exact(block_size)),
      index_bits_(log2_exact(num_sets_)),
      sets_(num_sets_, CacheSet(assoc)),
      reads_(0),
      read_misses_(0),
      writes_(0),
      write_misses_(0),
      writebacks_(0) {}

void Cache::update_lru_on_access(CacheSet& set, uint32_t way, bool was_valid) {
    if (!was_valid) {
        for (uint32_t i = 0; i < assoc_; ++i) {
            if (i != way && set.lines[i].valid) {
                set.lines[i].lru_counter++;
            }
        }
        set.lines[way].lru_counter = 0;
    } else {
        uint32_t old_rank = set.lines[way].lru_counter;
        for (uint32_t i = 0; i < assoc_; ++i) {
            if (set.lines[i].valid && set.lines[i].lru_counter < old_rank) {
                set.lines[i].lru_counter++;
            }
        }
        set.lines[way].lru_counter = 0;
    }
}

uint32_t Cache::select_victim(const CacheSet& set) const {
    if (repl_policy_ == 0) {
        // LRU: highest lru_counter
        uint32_t victim = 0;
        uint32_t max_rank = set.lines[0].lru_counter;
        for (uint32_t i = 1; i < assoc_; ++i) {
            if (set.lines[i].lru_counter > max_rank) {
                max_rank = set.lines[i].lru_counter;
                victim = i;
            }
        }
        return victim;
    } else {
        // Dynamic Aging LFU: lowest lfu_count; tie-break by smallest way index
        uint32_t victim = 0;
        uint64_t min_cnt = set.lines[0].lfu_count;
        for (uint32_t i = 1; i < assoc_; ++i) {
            if (set.lines[i].lfu_count < min_cnt) {
                min_cnt = set.lines[i].lfu_count;
                victim = i;
            }
        }
        return victim;
    }
}

void Cache::allocate_block(CacheSet& set, uint32_t tag, bool is_write) {
    // Step 1: check for first invalid block
    int free_way = -1;
    for (uint32_t i = 0; i < assoc_; ++i) {
        if (!set.lines[i].valid) {
            free_way = static_cast<int>(i);
            break;
        }
    }

    uint32_t target_way = 0;
    bool was_valid = false;
    if (free_way != -1) {
        target_way = static_cast<uint32_t>(free_way);
        was_valid = false;
    } else {
        target_way = select_victim(set);
        was_valid = true;
        if (write_policy_ == 0 && set.lines[target_way].dirty) {
            writebacks_++;
        }
        if (repl_policy_ == 1) {
            set.set_age = set.lines[target_way].lfu_count;
        }
    }

    // Step 2: load block X into target_way
    CacheLine& line = set.lines[target_way];
    line.valid = true;
    line.tag = tag;
    line.dirty = (is_write && write_policy_ == 0);

    if (repl_policy_ == 0) {
        update_lru_on_access(set, target_way, was_valid);
    } else {
        line.lfu_count = set.set_age + 1;
    }
}

void Cache::access(char op, uint32_t addr) {
    bool is_write = (op == 'w' || op == 'W');
    uint32_t index = (num_sets_ == 1) ? 0 : ((addr >> offset_bits_) & (num_sets_ - 1));
    uint32_t tag = addr >> (offset_bits_ + index_bits_);

    CacheSet& set = sets_[index];

    if (is_write) {
        writes_++;
    } else {
        reads_++;
    }

    // Tag lookup
    int hit_way = -1;
    for (uint32_t i = 0; i < assoc_; ++i) {
        if (set.lines[i].valid && set.lines[i].tag == tag) {
            hit_way = static_cast<int>(i);
            break;
        }
    }

    if (hit_way != -1) {
        uint32_t way = static_cast<uint32_t>(hit_way);
        if (repl_policy_ == 0) {
            update_lru_on_access(set, way, true);
        } else {
            set.lines[way].lfu_count++;
        }
        if (is_write && write_policy_ == 0) {
            set.lines[way].dirty = true;
        }
    } else {
        if (is_write) {
            write_misses_++;
            if (write_policy_ == 0) {
                // WBWA: allocate on write miss
                allocate_block(set, tag, true);
            }
            // WTNA: do not allocate, write goes directly to memory
        } else {
            read_misses_++;
            allocate_block(set, tag, false);
        }
    }
}

uint64_t Cache::get_total_memory_traffic() const {
    if (write_policy_ == 0) {
        // WBWA: read misses + write misses + writebacks
        return read_misses_ + write_misses_ + writebacks_;
    } else {
        // WTNA: read misses + all writes
        return read_misses_ + writes_;
    }
}

double Cache::get_miss_rate() const {
    uint64_t total_accesses = reads_ + writes_;
    if (total_accesses == 0) {
        return 0.0;
    }
    return static_cast<double>(read_misses_ + write_misses_) /
           static_cast<double>(total_accesses);
}

double Cache::get_average_access_time() const {
    double ht_l1 = 0.25 +
                   2.5 * (static_cast<double>(cache_size_) / (512.0 * 1024.0)) +
                   0.025 * (static_cast<double>(block_size_) / 16.0) +
                   0.025 * static_cast<double>(assoc_);
    double miss_penalty_l1 = 20.0 + 0.5 * (static_cast<double>(block_size_) / 16.0);
    return ht_l1 + get_miss_rate() * miss_penalty_l1;
}

void Cache::print_results(const std::string& trace_name) const {
    std::printf("  ===== Simulator configuration =====\n");
    std::printf("  L1_BLOCKSIZE:         %11u\n", block_size_);
    std::printf("  L1_SIZE:              %11u\n", cache_size_);
    std::printf("  L1_ASSOC:             %11u\n", assoc_);
    std::printf("  L1_REPLACEMENT_POLICY:%11u\n", repl_policy_);
    std::printf("  L1_WRITE_POLICY:      %11u\n", write_policy_);
    std::printf("  trace_file:           %11s\n", trace_name.c_str());
    std::printf("  ===================================\n\n");

    std::printf("===== L1 contents =====\n");
    for (uint32_t s = 0; s < num_sets_; ++s) {
        std::printf("set%4u:", s);
        for (uint32_t w = 0; w < assoc_; ++w) {
            const CacheLine& line = sets_[s].lines[w];
            if (line.valid) {
                std::printf("  %6x %c", line.tag, line.dirty ? 'D' : ' ');
            }
        }
        std::printf("\n");
    }

    std::printf("\n  ====== Simulation results (raw) ======\n");
    std::printf("  a. number of L1 reads:           %llu\n",
                static_cast<unsigned long long>(reads_));
    std::printf("  b. number of L1 read misses:     %llu\n",
                static_cast<unsigned long long>(read_misses_));
    std::printf("  c. number of L1 writes:          %llu\n",
                static_cast<unsigned long long>(writes_));
    std::printf("  d. number of L1 write misses:    %llu\n",
                static_cast<unsigned long long>(write_misses_));
    std::printf("  e. L1 miss rate:                %.4f\n", get_miss_rate());
    std::printf("  f. number of writebacks from L1: %llu\n",
                static_cast<unsigned long long>(writebacks_));
    std::printf("  g. total memory traffic:        %llu\n",
                static_cast<unsigned long long>(get_total_memory_traffic()));

    std::printf("\n  ==== Simulation results (performance) ====\n");
    std::printf("  1. average access time:         %.4f ns", get_average_access_time());
}
