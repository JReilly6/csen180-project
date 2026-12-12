CC      ?= cc
CFLAGS  ?= -O2 -std=c11 -Wall -Wextra -Wpedantic
LDLIBS  += -lm

SRC := main.c entropy.c huffman.c arith.c
HDR := bitio.h codec.h entropy.h

entropy_bench: $(SRC) $(HDR)
	$(CC) $(CFLAGS) -o $@ $(SRC) $(LDLIBS)

.PHONY: run sweep check clean
run: entropy_bench
	./entropy_bench

sweep: entropy_bench
	./entropy_bench --sweep --n 500000

# quick lossless round-trip test (non-zero exit on any mismatch)
check: entropy_bench
	./entropy_bench --n 100000 --reps 1 > /dev/null && \
	./entropy_bench --sweep --n 50000 --reps 1 > /dev/null && echo "check OK"

clean:
	rm -f entropy_bench
