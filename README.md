# mlir

**mlir** helps R package developers inspect [MLIR](https://mlir.llvm.org/)
programs. Use `mlir_parse()` to read and verify a module, then explore it
with five R data frames.

| Function | One row per |
| --- | --- |
| `mlir_ops()` | Operation |
| `mlir_attributes()` | Named attribute on an operation |
| `mlir_values()` | Result or block argument |
| `mlir_types()` | Distinct type, including element types |
| `mlir_uses()` | Input to an operation |

## Build an integer constant

Create a verified module and inspect the constant without writing assembly.

```r
library(mlir)
m <- mlir_constant(42L)
mlir_attributes(m)
#>   operation  name    value
#> 1         2 value 42 : i32
```

## Trace an integer addition

Build two constants and inspect which operations supply the addition.

```r
m <- mlir_add(42L, 8L)
mlir_uses(m)[c("consumer", "operand", "source")]
#>   consumer operand source
#> 1        4       1      2
#> 2        4       2      3
```

Operation 4 reads the constants in rows 2 and 3 of `mlir_ops(m)`.
The module keeps the addition for inspection without evaluating it.

## Keep an independent copy

Assignment shares a module. Clone it to keep a separate copy of the operations
in the same context. Either module can be released first.

```r
original <- mlir_add(42L, 8L)
copy <- mlir_clone(original)
identical(original, copy)
#> [1] FALSE
identical(as.character(original), as.character(copy))
#> [1] TRUE
```

## Find an unused argument

Can you spot the bug in this function? It's meant to add two integers.

```r
library(mlir)

reg <- mlir_registry()
mlir_register(reg, c("func", "arith"))

m <- mlir_parse("func.func @add(%x: i32, %y: i32) -> i32 {
  %sum = arith.addi %x, %x : i32
  return %sum : i32
}", context = mlir_context(reg))
```

Count how often this function reads each argument without running it.

```r
uses <- mlir_uses(m)
data.frame(
  argument = c("x", "y"),
  uses = tabulate(uses$argument, nbins = 2)
)
#>   argument uses
#> 1        x    2
#> 2        y    0
```

The function adds `x` to itself. Change the second `%x` on the addition
line to `%y` and both counts become one.

[Trace the addition and join the tables in base R →](inst/guides/inspect.md)

## Inspect a tensor

Reuse the registry above to find the shape and element width.

```r
m <- mlir_parse("func.func @example(%x: tensor<2x3xf64>) {
  return
}", mlir_context(reg))
types <- mlir_types(m)
tensor <- subset(types, kind == "tensor")
tensor$shape[[1]]
#> [1] 2 3
types$bit_width[match(tensor$element_type, types$type)]
#> [1] 64
```

Join `mlir_values(m)` to `types` by `type`. Each element type has its own row,
even when no value has that type directly.

## Read a constant

An attribute describes an operation. For `arith.constant`, the `value`
attribute holds the number. Use `operation` to find its owner in `mlir_ops(m)`.

```r
m <- mlir_parse("func.func @big() -> i64 {
  %c = arith.constant -9007199254740993 : i64
  return %c : i64
}", mlir_context(reg))
ops <- mlir_ops(m)
attrs <- mlir_attributes(m)
constant <- ops$name[attrs$operation] == "arith.constant"
attrs$value[constant & attrs$name == "value"]
#> [1] "-9007199254740993 : i64"
```

The text keeps every digit. Converting this number to an R double would round it.

## Install on Ubuntu 24.04

This experimental package targets LLVM 18. From the repository root, run

```sh
sudo apt install r-base-dev r-cran-rcpp llvm-18-dev libmlir-18-dev
R CMD INSTALL .
```

[Development and testing](tools/development.md)
