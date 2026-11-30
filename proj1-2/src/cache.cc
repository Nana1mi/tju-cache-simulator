#include "cache.h"

#include <algorithm>
#include <cstdio>

uint32_t CacheLevel::log2_exact(uint32_t val) {
    uint32_t bits = 0;
    while (val > 1) {
        val >>= 1;
        ++bits;
    }
    return bits;
}

CacheLevel::CacheLevel(uint32_t block_size, uint32_t cache_size, uint32_t assoc)
    : enabled_(cache_size > 0 && assoc > 0 && block_size > 0),
      block_size_(block_size),
      cache_size_(cache_size),
      assoc_(assoc),
      num_sets_(enabled_ ? (cache_size / (assoc * block_size)) : 0),
      offset_bits_(enabled_ ? log2_exact(block_size) : 0),
      index_bits_(enabled_ ? log2_exact(num_sets_) : 0),
      sets_(num_sets_, CacheSet(enabled_ ? assoc : 0)),
      reads_(0),
      read_misses_(0),
      writes_(0),
      write_misses_(0),
      writebacks_(0) {}

uint32_t CacheLevel::get_index(uint32_t addr) const {
    if (num_sets_ <= 1) {
        return 0;
    }
    return (addr >> offset_bits_) & (num_sets_ - 1);
}

uint32_t CacheLevel::get_tag(uint32_t addr) const {
    return addr >> (offset_bits_ + index_bits_);
}

uint32_t CacheLevel::reconstruct_addr(uint32_t set_idx, uint32_t tag) const {
    return ((tag << index_bits_) | set_idx) << offset_bits_;
}

int CacheLevel::find_way(uint32_t set_idx, uint32_t tag) const {
    const CacheSet& set = sets_[set_idx];
    for (uint32_t i = 0; i < assoc_; ++i) {
        if (set.lines[i].valid && set.lines[i].tag == tag) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

int CacheLevel::find_invalid_way(uint32_t set_idx) const {
    const CacheSet& set = sets_[set_idx];
    for (uint32_t i = 0; i < assoc_; ++i) {
        if (!set.lines[i].valid) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

uint32_t CacheLevel::find_lru_way(uint32_t set_idx) const {
    const CacheSet& set = sets_[set_idx];
    uint32_t victim = 0;
    uint32_t max_rank = set.lines[0].lru_counter;
    for (uint32_t i = 1; i < assoc_; ++i) {
        if (set.lines[i].lru_counter > max_rank) {
            max_rank = set.lines[i].lru_counter;
            victim = i;
        }
    }
    return victim;
}

void CacheLevel::update_lru(uint32_t set_idx, uint32_t way, bool was_valid) {
    CacheSet& set = sets_[set_idx];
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

void CacheLevel::access_standalone(bool is_write, uint32_t addr) {
    uint32_t set_idx = get_index(addr);
    uint32_t tag = get_tag(addr);

    if (is_write) {
        writes_++;
    } else {
        reads_++;
    }

    int hit_way = find_way(set_idx, tag);
    if (hit_way != -1) {
        uint32_t way = static_cast<uint32_t>(hit_way);
        update_lru(set_idx, way, true);
        if (is_write) {
            sets_[set_idx].lines[way].dirty = true;
        }
        return;
    }

    // Miss in this level (WBWA)
    if (is_write) {
        write_misses_++;
    } else {
        read_misses_++;
    }

    int free_way = find_invalid_way(set_idx);
    uint32_t target_way = 0;
    bool was_valid = false;
    if (free_way != -1) {
        target_way = static_cast<uint32_t>(free_way);
        was_valid = false;
    } else {
        target_way = find_lru_way(set_idx);
        was_valid = true;
        if (sets_[set_idx].lines[target_way].dirty) {
            writebacks_++;
        }
    }

    CacheLine& line = sets_[set_idx].lines[target_way];
    line.valid = true;
    line.tag = tag;
    line.dirty = is_write;
    update_lru(set_idx, target_way, was_valid);
}

static bool more_recent(const CacheLine* a, const CacheLine* b) {
    return a->lru_counter < b->lru_counter;
}

void CacheLevel::print_contents_lru_order(const char* header) const {
    std::printf("%s\n", header);
    for (uint32_t s = 0; s < num_sets_; ++s) {
        std::printf("set %u:", s);
        std::vector<const CacheLine*> valid_lines;
        valid_lines.reserve(assoc_);
        for (uint32_t w = 0; w < assoc_; ++w) {
            if (sets_[s].lines[w].valid) {
                valid_lines.push_back(&sets_[s].lines[w]);
            }
        }
        std::sort(valid_lines.begin(), valid_lines.end(), more_recent);
        for (size_t i = 0; i < valid_lines.size(); ++i) {
            const CacheLine* line = valid_lines[i];
            if (line->dirty) {
                std::printf(" %x D ", line->tag);
            } else {
                std::printf(" %x   ", line->tag);
            }
        }
        std::printf("\n");
    }
}

CacheHierarchy::CacheHierarchy(uint32_t block_size,
                               uint32_t l1_size,
                               uint32_t l1_assoc,
                               uint32_t vc_size,
                               uint32_t l2_size,
                               uint32_t l2_assoc)
    : block_size_(block_size),
      l1_size_(l1_size),
      l1_assoc_(l1_assoc),
      vc_size_(vc_size),
      l2_size_(l2_size),
      l2_assoc_(l2_assoc),
      l1_(block_size, l1_size, l1_assoc),
      vc_(block_size, vc_size, (vc_size > 0 && block_size > 0) ? (vc_size / block_size) : 0),
      l2_(block_size, l2_size, l2_assoc),
      swaps_(0),
      vc_writebacks_(0) {}

void CacheHierarchy::send_write_to_next(uint32_t addr) {
    if (l2_.enabled()) {
        l2_.access_standalone(true, addr);
    }
}

void CacheHierarchy::send_read_to_next(uint32_t addr) {
    if (l2_.enabled()) {
        l2_.access_standalone(false, addr);
    }
}

void CacheHierarchy::access(char op, uint32_t addr) {
    bool is_write = (op == 'w' || op == 'W');
    if (is_write) {
        l1_.inc_writes();
    } else {
        l1_.inc_reads();
    }

    uint32_t l1_set_idx = l1_.get_index(addr);
    uint32_t l1_tag = l1_.get_tag(addr);

    // 1. Lookup in L1
    int l1_hit = l1_.find_way(l1_set_idx, l1_tag);
    if (l1_hit != -1) {
        uint32_t way = static_cast<uint32_t>(l1_hit);
        l1_.update_lru(l1_set_idx, way, true);
        if (is_write) {
            l1_.set_at(l1_set_idx).lines[way].dirty = true;
        }
        return;
    }

    // 2. L1 Miss -> check Victim Cache if enabled
    if (vc_.enabled()) {
        uint32_t vc_tag = vc_.get_tag(addr);
        int vc_hit = vc_.find_way(0, vc_tag);
        if (vc_hit != -1) {
            // L1 Miss, VC Hit -> swap VC hit block with L1 LRU block
            swaps_++;
            uint32_t vc_way = static_cast<uint32_t>(vc_hit);
            uint32_t l1_victim_way = l1_.find_lru_way(l1_set_idx);

            CacheLine& l1_line = l1_.set_at(l1_set_idx).lines[l1_victim_way];
            CacheLine& vc_line = vc_.set_at(0).lines[vc_way];

            uint32_t evicted_l1_addr = l1_.reconstruct_addr(l1_set_idx, l1_line.tag);
            bool evicted_l1_dirty = l1_line.dirty;
            bool incoming_dirty = vc_line.dirty;

            // Place VC hit block into L1
            l1_line.valid = true;
            l1_line.tag = l1_tag;
            l1_line.dirty = incoming_dirty || is_write;
            l1_.update_lru(l1_set_idx, l1_victim_way, true);

            // Place evicted L1 block into VC
            vc_line.valid = true;
            vc_line.tag = vc_.get_tag(evicted_l1_addr);
            vc_line.dirty = evicted_l1_dirty;
            vc_.update_lru(0, vc_way, true);
            return;
        }
    }

    // 3. L1 Miss and (VC disabled or VC Miss)
    if (is_write) {
        l1_.inc_write_misses();
    } else {
        l1_.inc_read_misses();
    }

    int free_l1_way = l1_.find_invalid_way(l1_set_idx);
    if (free_l1_way != -1) {
        // Cold miss in L1: allocate invalid slot directly, do NOT touch VC
        send_read_to_next(addr);
        uint32_t target_way = static_cast<uint32_t>(free_l1_way);
        CacheLine& line = l1_.set_at(l1_set_idx).lines[target_way];
        line.valid = true;
        line.tag = l1_tag;
        line.dirty = is_write;
        l1_.update_lru(l1_set_idx, target_way, false);
        return;
    }

    // L1 set is full -> evict L1 LRU block
    uint32_t l1_victim_way = l1_.find_lru_way(l1_set_idx);
    CacheLine& l1_victim = l1_.set_at(l1_set_idx).lines[l1_victim_way];
    uint32_t evicted_l1_addr = l1_.reconstruct_addr(l1_set_idx, l1_victim.tag);
    bool evicted_l1_dirty = l1_victim.dirty;

    if (vc_.enabled()) {
        // Move evicted L1 block into VC
        int free_vc_way = vc_.find_invalid_way(0);
        if (free_vc_way != -1) {
            uint32_t vc_target = static_cast<uint32_t>(free_vc_way);
            CacheLine& vc_line = vc_.set_at(0).lines[vc_target];
            vc_line.valid = true;
            vc_line.tag = vc_.get_tag(evicted_l1_addr);
            vc_line.dirty = evicted_l1_dirty;
            vc_.update_lru(0, vc_target, false);
        } else {
            uint32_t vc_victim_way = vc_.find_lru_way(0);
            CacheLine& vc_victim = vc_.set_at(0).lines[vc_victim_way];
            if (vc_victim.dirty) {
                uint32_t evicted_vc_addr = vc_.reconstruct_addr(0, vc_victim.tag);
                vc_writebacks_++;
                send_write_to_next(evicted_vc_addr);
            }
            vc_victim.valid = true;
            vc_victim.tag = vc_.get_tag(evicted_l1_addr);
            vc_victim.dirty = evicted_l1_dirty;
            vc_.update_lru(0, vc_victim_way, true);
        }
    } else {
        // No VC: write back dirty L1 victim directly to next level
        if (evicted_l1_dirty) {
            l1_.inc_writebacks();
            send_write_to_next(evicted_l1_addr);
        }
    }

    // Read requested block X from next level and place into L1
    send_read_to_next(addr);
    l1_victim.valid = true;
    l1_victim.tag = l1_tag;
    l1_victim.dirty = is_write;
    l1_.update_lru(l1_set_idx, l1_victim_way, true);
}

double CacheHierarchy::get_l1_miss_rate() const {
    uint64_t total = l1_.reads() + l1_.writes();
    if (total == 0) {
        return 0.0;
    }
    return static_cast<double>(l1_.read_misses() + l1_.write_misses()) /
           static_cast<double>(total);
}

double CacheHierarchy::get_l2_miss_rate() const {
    if (!l2_.enabled() || l2_.reads() == 0) {
        return 0.0;
    }
    return static_cast<double>(l2_.read_misses()) / static_cast<double>(l2_.reads());
}

uint64_t CacheHierarchy::get_total_memory_traffic() const {
    if (l2_.enabled()) {
        return l2_.read_misses() + l2_.write_misses() + l2_.writebacks();
    }
    if (vc_.enabled()) {
        return l1_.read_misses() + l1_.write_misses() + vc_writebacks_;
    }
    return l1_.read_misses() + l1_.write_misses() + l1_.writebacks();
}

double CacheHierarchy::get_average_access_time() const {
    double ht_l1 = 0.25 +
                   2.5 * (static_cast<double>(l1_size_) / (512.0 * 1024.0)) +
                   0.025 * (static_cast<double>(block_size_) / 16.0) +
                   0.025 * static_cast<double>(l1_assoc_);
    double miss_penalty = 20.0 + 0.5 * (static_cast<double>(block_size_) / 16.0);
    double mr_l1 = get_l1_miss_rate();

    if (!l2_.enabled()) {
        return ht_l1 + mr_l1 * miss_penalty;
    }

    double ht_l2 = 2.5 +
                   2.5 * (static_cast<double>(l2_size_) / (512.0 * 1024.0)) +
                   0.025 * (static_cast<double>(block_size_) / 16.0) +
                   0.025 * static_cast<double>(l2_assoc_);
    double mr_l2 = get_l2_miss_rate();
    return ht_l1 + mr_l1 * (ht_l2 + mr_l2 * miss_penalty);
}

void CacheHierarchy::print_results(const std::string& trace_name) const {
    std::printf("===== Simulator configuration =====\n");
    std::printf("BLOCKSIZE:                    %u\n", block_size_);
    std::printf("L1_SIZE:                      %u\n", l1_size_);
    std::printf("L1_ASSOC:                     %u\n", l1_assoc_);
    std::printf("Victim_Cache_SIZE:            %u\n", vc_size_);
    std::printf("L2_SIZE:                      %u\n", l2_size_);
    std::printf("L2_ASSOC:                     %u\n", l2_assoc_);
    std::printf("trace_file:                   %s\n", trace_name.c_str());
    std::printf("===================================\n");

    l1_.print_contents_lru_order("===== L1 contents =====");
    if (vc_.enabled()) {
        vc_.print_contents_lru_order("===== Victim Cache contents =====");
    }
    if (l2_.enabled()) {
        l2_.print_contents_lru_order("===== L2 contents =====");
    }

    std::printf("====== Simulation results (raw) ======\n");
    std::printf("a. number of L1 reads:                %llu\n",
                static_cast<unsigned long long>(l1_.reads()));
    std::printf("b. number of L1 read misses:          %llu\n",
                static_cast<unsigned long long>(l1_.read_misses()));
    std::printf("c. number of L1 writes:               %llu\n",
                static_cast<unsigned long long>(l1_.writes()));
    std::printf("d. number of L1 write misses:         %llu\n",
                static_cast<unsigned long long>(l1_.write_misses()));
    std::printf("e. L1 miss rate:                      %.4f\n", get_l1_miss_rate());
    std::printf("f. number of swaps:                   %llu\n",
                static_cast<unsigned long long>(swaps_));
    std::printf("g. number of victim cache writeback:  %llu\n",
                static_cast<unsigned long long>(vc_writebacks_));
    std::printf("h. number of L2 reads:                %llu\n",
                static_cast<unsigned long long>(l2_.reads()));
    std::printf("i. number of L2 read misses:          %llu\n",
                static_cast<unsigned long long>(l2_.read_misses()));
    std::printf("j. number of L2 writes:               %llu\n",
                static_cast<unsigned long long>(l2_.writes()));
    std::printf("k. number of L2 write misses:         %llu\n",
                static_cast<unsigned long long>(l2_.write_misses()));
    if (l2_.enabled()) {
        std::printf("l. L2 miss rate:                      %.4f\n", get_l2_miss_rate());
    } else {
        std::printf("l. L2 miss rate:                      0\n");
    }
    std::printf("m. number of L2 writebacks:           %llu\n",
                static_cast<unsigned long long>(l2_.writebacks()));
    std::printf("n. total memory traffic:              %llu\n",
                static_cast<unsigned long long>(get_total_memory_traffic()));
    std::printf("==== Simulation results (performance) ====\n");
    std::printf("1. average access time:         %.4f ns\n", get_average_access_time());
}
