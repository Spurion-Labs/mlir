# Allocating integer columns for inspection tables

Use this pattern when a traversal can count the output rows cheaply and
every column holds integers. For example, an addition using the same input
twice contributes two rows to `mlir_uses()`. An unused constant contributes
none. Counting definitions or distinct inputs would give the wrong size.

## Count, allocate, fill

1. **Count while indexing.** In `Module::visit_uses`, add each operation's
   operand count while indexing operations and blocks. Check index and total
   count limits before addition. Finish the index first because a use can
   precede its definition in traversal order.
2. **Allocate once per column.** In the binding, construct
   `IntegerColumns<N>` with the column names. Pass the count to `allocate()`
   once, including for empty tables. The writer checks R's vector length
   limit. Its Rcpp list keeps the vectors reachable across allocations.
   `Rcpp::unwindProtect` lets C++ release the indexes if R raises an error
   during vector allocation.
3. **Fill directly.** The native visitor emits one temporary record at a
   time. The binding converts optional positions to `NA_INTEGER` and passes
   the complete row to `append()`. The writer checks capacity before writing
   through pointers to the R vectors. `finish()` checks the final row count
   before returning the named list. The R wrapper constructs the data frame.

A two-column binding could use the same writer like this.

```cpp
rmlir::IntegerColumns<2> output({"operation", "operand"});
output.allocate(2);
output.append({3, 1});
output.append({3, 2});
return output.finish();
```

Keep the writer local to one binding call. Use synchronous callbacks only.
Never retain a row reference or a borrowed MLIR handle, expose column
pointers, mutate the module between phases, or call R while filling rows.
Native code owns its indexes and has no R dependency. R owns the returned
columns. For strings or unknown row counts, reconsider the storage design.

The previous implementation collected all records in a growing native
vector before allocating R columns. Direct writes remove that vector and
the copy. Index memory still scales with operations and blocks. At one
million rows, six four-byte integers take about 22.9 MiB per full set of
columns. Actual peak RSS also depends on the loaded module, allocator reuse
and when temporary storage is released.

## Reproduce the comparison

From the repository root on Linux with writable `/proc/self/clear_refs`,
install the two benchmark commits separately. The later addition of
`value_id` changes the output schema, so pin both revisions for equality.

```sh
work=$(mktemp -d)
mkdir "$work/base" "$work/direct" "$work/old" "$work/new"
git archive ee7048ea1d69e8609fb470681b51edf061ff27db | tar -x -C "$work/base"
git archive 9ef1f405598a0d9fe7edde16ccb9108c1c15c5e0 | tar -x -C "$work/direct"
R CMD INSTALL -l "$work/old" "$work/base"
R CMD INSTALL -l "$work/new" "$work/direct"
Rscript --vanilla tools/benchmark-uses.R "$work/old" "$work/new"
```

The driver runs five pairs per size in fresh processes, alternating order.
Each function repeats an addition of its argument to itself. Parsing,
warm-up on an empty module, garbage collection and result serialization
are outside the timer. The driver resets the process high-water mark after
parsing and reads peak resident memory immediately after inspection.
It checks each pair with `identical()`, including names, types and row order.

Medians on Ubuntu 24.04 under WSL, R 4.3.3, Rcpp 1.0.12 and MLIR 18

| Uses | Old ms | Direct ms | Old peak KiB | Direct peak KiB |
| ---: | ---: | ---: | ---: | ---: |
| 1,000 | <1 | <1 | 131,444 | 131,452 |
| 10,000 | 1 | 1 | 131,456 | 131,376 |
| 100,000 | 7 | 5 | 149,284 | 147,020 |
| 1,000,000 | 64 | 47 | 328,516 | 305,728 |

All 20 pairs matched. The smallest timings are near the millisecond timer
resolution. Peak RSS includes the R process, loaded libraries and module.
These measurements describe this workload only. Use `Rscript tools/check-mutations.R`
to check that both an undersized and an oversized allocation are rejected.
