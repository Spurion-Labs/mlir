# mlir

**Explore compiler internals with R data frames.** Read and verify MLIR
(Multi-Level Intermediate Representation) text, list the operations in a
program and trace their inputs. This experimental package doesn't compile R code.

## Install on Ubuntu 24.04

From the repository root with a writable R library, run

```sh
sudo apt install r-base-dev r-cran-rcpp llvm-18-dev libmlir-18-dev
R CMD INSTALL .
```

## Which argument does this function return?

```r
library(mlir)
reg <- mlir_registry()
mlir_register(reg, "func")
m <- mlir_parse("func.func @pick(%x: i32, %y: i32) -> i32 {
  return %y : i32
}", mlir_context(reg))

mlir_uses(m)$argument
# [1] 2
```

The return reads the second argument. Change `%y` to `%x` on the return
line and the result becomes `1`.

[Trace an addition in R](inst/guides/inspect.md) ·
[Development and testing](tools/development.md)
