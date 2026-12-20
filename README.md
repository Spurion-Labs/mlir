# mlir

Our goal is to make modern compiler infrastructure accessible to R package developers.

**mlir** lets you explore a program as R data frames. It reads
[MLIR](https://mlir.llvm.org/), a format compilers use to represent
programs as a collection of operations and the values they exchange.

- `mlir_parse()` reads MLIR text and checks that it's well formed.
- `mlir_ops()` lists the operations in a program.
- `mlir_values()` lists every value and its type, including unused values.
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

Count how often the function uses each argument, without running it.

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

### How the tables fit together

Following Hadley Wickham’s [Tidy Data](https://doi.org/10.18637/jss.v059.i10),
each table has one kind of row — an operation, a value definition or an input use.
Within one module, join definitions to uses by `value_id` and look up `source`
and `consumer` in the operation table.

[Trace the addition and join the tables in base R →](inst/guides/inspect.md#join-definitions-to-uses)

## Install on Ubuntu 24.04

This experimental package targets LLVM 18. From the repository root, run

```sh
sudo apt install r-base-dev r-cran-rcpp llvm-18-dev libmlir-18-dev
R CMD INSTALL .
```

[Development and testing](tools/development.md)
