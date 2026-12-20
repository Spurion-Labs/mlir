# mlir

**Explore compiler internals with R data frames.**

You already know how to ask questions about data. What if the data were
the steps in a program?

```r
add <- function(x, y) x + y
add(2L, 3L)
# [1] 5
```

Now suppose someone accidentally writes `x + x`. A test with two equal
inputs would still pass. **Can you tell whether the addition uses both
arguments without running it?**

Compilers use an *intermediate representation* (IR) to describe a program
in a form they can analyze and transform. MLIR (Multi-Level Intermediate
Representation) is a framework for building these representations.
The `mlir` package turns the structure of an MLIR program into ordinary
R data frames you can filter, count and join.

For a simple integer addition written in MLIR, you can see the entire
function in four rows.

```text
            name depth
1 builtin.module     0
2      func.func     1
3     arith.addi     2
4    func.return     2
```

One table tells you **what's in the program**. A second tells you **how
the steps connect**. Follow the return in row 4 back to the addition in
row 3, then follow the addition back to its two inputs. You can do all
of this without running the program or writing C++.

**Current scope.** This experimental package reads, verifies and inspects
MLIR text. You supply the MLIR yourself. It doesn't translate R functions
into MLIR or speed up your R code.

[Install](#install-on-ubuntu-2404) · [Trace an addition](#trace-an-addition) ·
[Work with modules](#create-and-inspect-a-module) ·
[Handle errors](#handle-errors) · [Development](#development)

## Install on Ubuntu 24.04

Run these commands from the repository root with a writable R library.

```sh
sudo apt install r-base-dev r-cran-rcpp llvm-18-dev libmlir-18-dev
R CMD INSTALL .
```

The build targets Linux with LLVM 18. Set `MLIR_PREFIX` if LLVM is installed
outside `/usr/lib/llvm-18`.

## Trace an addition

Let's write the addition from the opening example in MLIR. We'll keep
it simple and use two individual integers. R's `+` also works on vectors.

Read the code from the inside out. `arith.addi` adds `%x` and `%y` and
names the result `%sum`. The next line returns it. The function `@add`
sits inside a module, a container for the program.

### Read the function into R

Parsing turns text into a structure you can inspect. A *context* keeps
track of the kinds of operations the parser understands.

A dialect groups related operations. The default context supports
built-in operations such as `module`. Register `func` for the function
and its return, and `arith` for the addition. Here `i32` means a 32-bit integer.

```r
library(mlir)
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

`mlir_parse()` checks the function as it reads it. Each new context
copies the current registrations and loads dialects on demand.
Changes to the registry affect only contexts created afterward.

When you print the module, MLIR may rename `%x`, `%y` and `%sum` to
`%arg0`, `%arg1` and `%0`. The connections between operations stay the same.

### Read the operation table

`mlir_ops()` lists each operation before its children. The row number
identifies the operation. The depth counts how many operations enclose it.

```r
ops <- mlir_ops(m)
ops
#             name depth
# 1 builtin.module     0
# 2      func.func     1
# 3     arith.addi     2
# 4    func.return     2
```

Rows 3 and 4 are both inside the function. To see how they are connected,
follow the value `%sum` from the addition to the return.

### Follow the inputs

Each row of `mlir_uses()` describes one input (operand). Look up both
`consumer` and `source` in the operation table for the same module.

```r
uses <- mlir_uses(m)
uses
#   consumer operand source result block argument
# 1        3       1      2     NA     1        1
# 2        3       2      2     NA     1        2
# 3        4       1      3      1    NA       NA
```

Read the last row first. The return (operation 4) takes its first input
from result 1 of operation 3. You can look up that producer by name in R.

```r
returned <- uses[uses$consumer == 4L, ]
ops$name[returned$source]
# [1] "arith.addi"
```

The first two rows trace the addition back to `%x` and `%y`. These are
arguments 1 and 2 of the function's entry block, so `source` points to the
function (operation 2) and `result` is `NA`. An input used twice gets two
rows. Unused values get none.

### Try a change

What happens if the function adds `%x` to itself? Change just the inputs
of the addition, parse the new text and count how often each argument
appears. Use `tabulate()` with two bins so an unused argument shows up
as zero. It ignores the `NA` for the return.

```r
twice <- sub("addi %x, %y", "addi %x, %x", source, fixed = TRUE)
m2 <- mlir_parse(twice, context = ctx)
tabulate(uses$argument, nbins = 2)
# [1] 1 1
tabulate(mlir_uses(m2)$argument, nbins = 2)
# [1] 2 0
```

The function still declares two arguments. The first now supplies both
inputs to the addition, and the second goes unused. The operation names
alone wouldn't tell you that.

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

### Share a context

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

## Handle errors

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
