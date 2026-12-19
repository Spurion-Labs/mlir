#' Create and inspect an empty MLIR module
#'
#' Create a verified module with its own MLIR context. Use the module
#' directly for interactive inspection or extract its assembly as text.
#'
#' @details
#' Assignment shares the same native module. When its last R reference
#' becomes unreachable, a finalizer can release the module and its context.
#' Handles belong to the current R session. A serialized handle cannot
#' be used after restoration. Save the assembly string instead.
#'
#' Use `mlir_empty_module()` when only the text is needed. It releases
#' the native resources before returning.
#'
#' @param x A live module created by `mlir_module()`.
#' @param ... Additional arguments, currently ignored.
#' @return `mlir_module()` returns an object of class `mlir_module`.
#'   `as.character()` and `mlir_empty_module()` return a single assembly
#'   string. `print()` displays the assembly and returns `x` invisibly.
#' @examples
#' m <- mlir_module()
#' print(m)
#' text <- as.character(m)
#' identical(text, mlir_empty_module())
#' @useDynLib mlir, .registration = TRUE
#' @importFrom Rcpp evalCpp
#' @export
mlir_module <- function() {
  x <- cpp_module_create()
  class(x) <- "mlir_module"
  x
}

#' @rdname mlir_module
#' @export
as.character.mlir_module <- function(x, ...) {
  cpp_module_text(x)
}

#' @rdname mlir_module
#' @export
print.mlir_module <- function(x, ...) {
  text <- as.character(x)
  cat(text, if (endsWith(text, "\n")) "" else "\n", sep = "")
  invisible(x)
}

#' @rdname mlir_module
#' @export
mlir_empty_module <- function() {
  cpp_empty_module()
}
