## How to Run
#### Paste this command into terminal after downloading all files
make
./entropy_bench --n 100000 --reps 3 --csv
./entropy_bench --sweep --n 100000 --reps 3 --csv
./entropy_bench --csv main.c huffman.c arith.c
