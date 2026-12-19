\name{mlir_empty_module}
\alias{mlir_empty_module}
\title{Create and verify an empty MLIR module}
\usage{mlir_empty_module()}
\description{Creates a fresh context and an empty module. Verifies the module
and prints its assembly into an R string before releasing both native objects.
Raises an error if verification fails.}
\value{One character string containing MLIR assembly.}
\examples{
cat(mlir_empty_module())
}
