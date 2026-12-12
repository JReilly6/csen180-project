## How to Run
#### Run these commands in terminal after downloading all files
```
make
./entropy_bench --n 100000 --reps 3 --csv
./entropy_bench --sweep --n 100000 --reps 3 --csv
./entropy_bench --csv main.c huffman.c arith.c
```
