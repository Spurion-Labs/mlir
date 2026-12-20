# Developing the mlir package

The build targets Linux with LLVM 18. Set `MLIR_PREFIX` if LLVM is installed
outside `/usr/lib/llvm-18`. Run the commands below from the repository root.

See [Allocating integer columns](inspection.md) for the inspection
pattern, its ownership rules and the reproducible SSA benchmark.

Install testthat and roxygen2 to run the tests and regenerate documentation.
Run these commands after changing the native bindings or R documentation.

```sh
sudo apt install r-cran-testthat r-cran-roxygen2
Rscript -e 'Rcpp::compileAttributes(); roxygen2::roxygenise(load_code=roxygen2::load_source)'
R CMD build .
R CMD check --no-manual mlir_0.0.0.9000.tar.gz
```

For a focused native lifetime check, install the current checkout and run
the following with Valgrind available. Confirm that the installed package
comes from this branch before interpreting results.

```sh
R -d "valgrind --leak-check=full --errors-for-leak-kinds=definite --error-exitcode=42" --vanilla --slave -f tools/check-lifetime.R
```

To check native ownership independently of R and Rcpp, run this from the
repository root. The test verifies that modules retain their shared context
until the last module is destroyed and reject a mismatched context.

```sh
prefix=${MLIR_PREFIX:-/usr/lib/llvm-18}
out=$(mktemp -d)
c++ -std=c++17 -Isrc -I"$prefix/include" tools/check-native.cpp src/module.cpp src/diagnostics.cpp \
  -L"$prefix/lib" -Wl,-rpath,"$prefix/lib" -lMLIRCAPIArith -lMLIRCAPIFunc -lMLIRCAPIIR -lMLIR -lLLVM-18 \
  -o "$out/check-native" && "$out/check-native"
```

## Mutation testing

From the repository root, run `Rscript tools/check-mutations.R` with the
development dependencies above. The base R runner builds temporary copies
and checks nine regressions.

- Ignore a supplied R context and create a private one instead. The R test
  must detect that the module belongs to a different context.
- Drop diagnostic notes. The R test must detect the missing definition site.
- Apply part of a rejected registration batch. The registry must stay unchanged.
- Remove the reversal of pending children. The R test must detect operations
  visited in the wrong order across blocks.
- Force all operands produced by operations to refer to result one. The R
  test must detect the missing reference to result two.
- Drop the result group offset. A reversed pair of results must fail to
  join to the expected definitions.
- Underestimate and overestimate the operand count by one in separate builds.
  The table writer must reject both mismatches.
- Retain an extra context owner. The standalone C++ test must detect the
  lifetime error even when compiled with `-DNDEBUG`.

Both baseline tests must pass. A surviving mutation, unexpected failure,
build error or missing mutation site fails the command.
