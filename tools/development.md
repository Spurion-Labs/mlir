# Developing the mlir package

The build targets Linux with LLVM 18. Set `MLIR_PREFIX` if LLVM is installed
outside `/usr/lib/llvm-18`. Run the commands below from the repository root.

## Build and check

After editing Rcpp bindings or roxygen2 comments, regenerate the exports
and help pages before building.

```sh
sudo apt install r-cran-testthat r-cran-roxygen2
Rscript -e 'Rcpp::compileAttributes(); roxygen2::roxygenise(load_code=roxygen2::load_source)'
R CMD build .
R CMD check --no-manual mlir_0.0.0.9000.tar.gz
```

Run the lifetime checks against the package that just passed. Valgrind
is optional.

```sh
export R_LIBS="$PWD/mlir.Rcheck"
Rscript --vanilla tools/check-lifetime.R
R -d "valgrind --leak-check=full --errors-for-leak-kinds=definite --error-exitcode=42" --vanilla --slave -f tools/check-lifetime.R
```

## Inspect operation attributes

- `Module::attributes()` in `src/inspection.cpp` visits operations in
  `mlir_ops()` order. Count every operation, even those without attributes.
- MLIR owns the attributes. Copy their names and printed values while
  the module is live. Keep large integers as text to avoid rounding.
- `cpp_module_attributes()` in `src/bindings.cpp` protects the R columns
  during allocation. `R/attributes.R` checks the names and returns a data frame.

MLIR 18 can list discardable attributes, but looking up an inherent
attribute such as a constant's value requires its name. We use the deprecated
`mlirOperationGetNumAttributes` and `mlirOperationGetAttribute` to list both
kinds. Track replacements in [LLVM issue #254658](https://github.com/llvm/llvm-project/issues/254658).

For integer tables, see [column allocation and benchmarks](inspection.md).

## Check native ownership

This standalone test checks context lifetimes, mismatched contexts and
attribute text after the module and context are gone. It also changes a cloned
addition to `8 + 8` and verifies that the original still contains `42 + 8`.

```sh
prefix=${MLIR_PREFIX:-/usr/lib/llvm-18}
out=$(mktemp -d)
c++ -std=c++17 -Isrc -I"$prefix/include" tools/check-native.cpp src/module.cpp src/inspection.cpp src/builders.cpp src/diagnostics.cpp \
  -L"$prefix/lib" -Wl,-rpath,"$prefix/lib" -lMLIRCAPIArith -lMLIRCAPIFunc -lMLIRCAPIIR -lMLIR -lLLVM-18 \
  -o "$out/check-native" && "$out/check-native"
```

## Memory pressure

On Linux with glibc and `prlimit`, run the following in a fresh process.

```sh
R_LIBS="$PWD/mlir.Rcheck" Rscript --vanilla tools/check-memory.R
```

The test forces garbage collection at every allocation while copying
types and attributes. It then tests recovery for `mlir_types()`,
`mlir_values()` and `mlir_uses()` with 24,000 tensor shapes and one million
additions. Each inspection must fail three times and then succeed on the
same module after the limit is lifted.

Two workers run in sequence, each capped at 2 GiB of address space.
One leaves about 10 MiB on the R vector heap. The other allows 1 MiB
of extra address space after parsing. Expect about 500 MiB of resident
memory on Ubuntu 24.04 with R 4.3.3. Limits and errors vary by platform.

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
- Assign index one to every result definition. A reversed pair of results must fail to
  join to the expected definitions.
- Underestimate and overestimate the operand count by one in separate builds.
  The table writer must reject both mismatches.
- Retain an extra context owner. The standalone C++ test must detect the
  lifetime error even when compiled with `-DNDEBUG`.

Both baseline tests must pass. A surviving mutation, unexpected failure,
build error or missing mutation site fails the command.

## Migrating a module operation to typed MLIR

Keep MLIR C++ headers in the implementation file that uses them. For example,
`src/builders.cpp` defines constructors declared in `module.h`. Neither the
Rcpp bridge nor other translation units need the arithmetic headers.

1. Capture the existing R behavior first, including the public call, condition
   classes and diagnostic fields. Compare the resulting IR with parsed IR.
2. Borrow the existing module with `unwrap`. Check dialect availability by
   name before building operations so the caller's registry stays in control.
   Insert operands in separate statements to preserve their order.
3. Keep ownership in `Module`. Inserted operations belong to the block.
   A cloned root needs its own owner and must retain the shared context.
   Verify before handing a module to R.
4. Throw `rmlir::Failure` for expected failures. Let the diagnostic scope unwind
   before R signals a condition. The R bridge preserves unexpected Rcpp
   exceptions as the parent of `mlir_error_native`.
5. Run the package and standalone lifetime checks above. If you add a source
   file, update both the standalone compile command and `tools/check-mutations.R`.
