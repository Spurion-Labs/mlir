# mlir

Experimental R bindings to the MLIR C API. Create a verified empty module,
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
identical(text, mlir_empty_module())
# [1] TRUE
```

Each call to `mlir_module()` creates a module and a context. Assigning
`other <- m` shares that module. Once the last reference becomes unreachable,
R can release the module and then its context during garbage collection.

Save the assembly string if you need to keep the representation across R
sessions. A restored module handle is invalid. If you only need text,
`mlir_empty_module()` returns it and immediately releases the native resources.

## Development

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
