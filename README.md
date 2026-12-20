# mlir

Experimental R bindings to the MLIR C API. Create or parse a verified module,
inspect it in the console and extract its textual assembly.

## Install on Ubuntu 24.04

Run these commands from the repository root with a writable R library.

```sh
sudo apt install r-base-dev r-cran-rcpp llvm-18-dev libmlir-18-dev
R CMD INSTALL .
```

The build targets Linux with LLVM 18. Set MLIR_PREFIX if LLVM is installed
outside /usr/lib/llvm-18.

## Create and inspect a module

```r
library(mlir)

m <- mlir_module()
print(m)
# module {
# }

text <- as.character(m)
cat(text)
```

By default each module has a private context. To share MLIR resources
such as types and attributes across independent modules, pass the same
context to both constructors.

```r
ctx <- mlir_context()
a <- mlir_module(context = ctx)
b <- mlir_module(context = ctx)
rm(ctx)
print(b)  # Both modules retain the context.
```

Assigning `other <- m` shares an existing module. The context is released
when its own handle and all modules using it have been finalized.

Save the assembly string if you need to keep the representation across R
sessions. A restored module handle is invalid.

## Parse assembly

Use `mlir_parse()` for trusted MLIR text. Both constructors return an
`mlir_module` with the same printing and lifetime behavior.

```r
ctx <- mlir_context()
m <- mlir_parse("module @example {}", context = ctx)
print(m)
# module @example {
# }

copy <- mlir_parse(as.character(m))
identical(as.character(copy), as.character(m))
# [1] TRUE
```

Invalid assembly raises an R error. Reuse the same context after correcting
the source. MLIR may normalize whitespace and drop comments when printing.

Catch `mlir_error_parse` to inspect the diagnostic without matching message text.
Catch `mlir_error` to also handle invalid source arguments.

```r
err <- tryCatch(mlir_parse("module {"), mlir_error_parse = identity)
err$line
# [1] 1
err$column
# [1] 7
err$diagnostic
# [1] "expected operation name in quotes"
```

## Register dialects

The default context supports the builtin dialect. Register `func` and
`arith` to parse a function that adds two 32-bit integers.

```r
registry <- mlir_registry()
mlir_register(registry, c("arith", "func"))
ctx <- mlir_context(registry)

source <- "module {
  func.func @add(%x: i32, %y: i32) -> i32 {
    %sum = arith.addi %x, %y : i32
    return %sum : i32
  }
}"
m <- mlir_parse(source, context = ctx)
print(m)
```

This parses and verifies the function without executing it. Each new
context copies the current registrations and loads dialects on demand.
Changes to the registry affect only contexts created afterward.

## Inspect nested operations

Use `mlir_ops()` on the addition module above to see which operations
are inside the function. Each row precedes its children. The outer module
has depth zero.

```r
ops <- mlir_ops(m)
ops$name[ops$depth == 2L]
# [1] "arith.addi"  "func.return"
```

## Trace operands to their sources

For the same addition, trace each input using row numbers from `mlir_ops(m)`.

```r
uses <- mlir_uses(m)
uses
#   consumer operand source result block argument
# 1        3       1      2     NA     1        1
# 2        3       2      2     NA     1        2
# 3        4       1      3      1    NA       NA
```

The addition (row 3) reads arguments 1 and 2 of the function (row 2).
The return (row 4) reads the first result of the addition. All indices
start at one. Unused values have no rows.

## Handle errors

Use `mlir_try()` for a value or a structured error. It catches only
`mlir_error` conditions, so unrelated errors still reach the caller.

```r
result <- mlir_try(mlir_parse("module @outer { module @a {} module @a {} }"))
err <- result$error
err$diagnostic
# [1] "redefinition of symbol named 'a'"
vapply(err$notes, function(note) note$column, integer(1))
# [1] 30 17
```

Here the second note locates the original definition. Each note has its
own message, severity, location and coordinates. Use `err$diagnostics`
for the complete sequence. For targeted recovery, use base R handlers.

```r
tryCatch(mlir_parse("module {}", context = 42),
         mlir_error_context = function(e) e$reason)
# [1] "invalid"
```

## Development

See [Allocating integer columns](tools/inspection.md) for the inspection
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

### Mutation testing

From the repository root, run `Rscript tools/check-mutations.R` with the
development dependencies above. The base R runner builds temporary copies
and checks eight regressions.

- Ignore a supplied R context and create a private one instead. The R test
  must detect that the module belongs to a different context.
- Drop diagnostic notes. The R test must detect the missing definition site.
- Apply part of a rejected registration batch. The registry must stay unchanged.
- Remove the reversal of pending children. The R test must detect operations
  visited in the wrong order across blocks.
- Force all operands produced by operations to refer to result one. The R
  test must detect the missing reference to result two.
- Underestimate and overestimate the operand count by one in separate builds.
  The table writer must reject both mismatches.
- Retain an extra context owner. The standalone C++ test must detect the
  lifetime error even when compiled with `-DNDEBUG`.

Both baseline tests must pass. A surviving mutation, unexpected failure,
build error or missing mutation site fails the command.
