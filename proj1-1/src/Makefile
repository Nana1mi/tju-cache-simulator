CXX = g++
CXXFLAGS = -std=gnu++98 -O3 -Wall -Wextra

.PHONY: all clean clobber
all: sim_cache

sim_cache: main.o cache.o
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $^ $(LDLIBS)

main.o: main.cc cache.h sim_input.h
cache.o: cache.cc cache.h

clean clobber:
	$(RM) main.o cache.o sim_cache
