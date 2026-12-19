# mlir

Experimental R bindings to the MLIR C API for Spurion Labs.
The first example exercises the native library from R without exposing raw pointers.

## Build on Ubuntu 24.04

```sh
sudo apt install r-base-dev r-cran-rcpp llvm-18-dev libmlir-18-dev
R CMD INSTALL .
Rscript tests/module.R
```

## Lesson 1. Create a module

```r
cat(mlir::mlir_empty_module())
# module {
# }
```

The context owns shared MLIR state. The module owns a top-level operation.
The binding verifies that operation, collects the printer output, and destroys
the module before the context. Only the assembly string survives in R.

Equivalent example with the official MLIR Python bindings installed separately:

```python
from mlir.ir import Context, Location, Module

with Context(), Location.unknown():
    module = Module.create()
    module.operation.verify()
    print(module)
```

## Development

Edit src/module.cpp and regenerate the wrappers with
`Rscript -e 'Rcpp::compileAttributes()'`. Run `R CMD build .` and
`R CMD check --no-manual mlir_0.0.0.9000.tar.gz`.
The build targets Linux with LLVM 18. Set MLIR_PREFIX if installed outside
/usr/lib/llvm-18. Parsing user input and running passes are outside this first example.
