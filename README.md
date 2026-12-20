# mlir

Our goal is to make modern compiler infrastructure accessible to R package developers.

**mlir** lets you inspect [MLIR](https://mlir.llvm.org/) programs in R.
Five related data frames describe operations, their attributes, the values
they define, their types and where those values are used.

- `mlir_parse()` parses MLIR text and verifies the module.
- `mlir_ops()` lists the operations in a program.
- `mlir_attributes()` lists the names and printed values of operation attributes.
- `mlir_values()` lists operation results and block arguments, with types as text.
- `mlir_types()` lists distinct types, their shapes and their element types.
- `mlir_uses()` tells you where each operation gets its inputs.

## Example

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

In this relational model, join definitions to uses by `source`, `result`,
`block` and `argument`. Use tables from the same unchanged module.

[Trace the addition and join the tables in base R →](inst/guides/inspect.md)

## Inspect a tensor

With the registry above, find the dimensions and element width without
splitting the printed type string.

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

Which integer does this function return? Use the registry from the first
example. The `operation` column points to a row in `mlir_ops(m)`.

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

MLIR prints the value as text. This keeps every digit even when the
integer is too large for R to represent exactly as a double.

## Install on Ubuntu 24.04

This experimental package targets LLVM 18. From the repository root, run

```sh
sudo apt install r-base-dev r-cran-rcpp llvm-18-dev libmlir-18-dev
R CMD INSTALL .
```

[Development and testing](tools/development.md)
