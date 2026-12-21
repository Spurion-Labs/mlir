#' Create and inspect an empty MLIR module
#'
#' Create a verified module with a private or shared MLIR context. Use the module
#' directly for interactive inspection or extract its assembly as text.
#'
#' @details
#' Assignment shares the same native module. Use [mlir_clone()] for a copy.
#' A finalizer can release a module once its last R reference becomes
#' unreachable. Each module keeps
#' its context alive until the module itself is released.
#' Handles belong to the current R session. A serialized handle cannot
#' be used after restoration. Save the assembly string instead.
#'
#' @param context A live [mlir_context()] to share across modules, or
#'   `NULL` to create a private context for this module.
#' @param x A live module created by `mlir_module()`.
#' @param ... Additional arguments, currently ignored.
#' @return `mlir_module()` returns an object of class `mlir_module`.
#'   `as.character()` returns a single assembly
#'   string. `print()` displays the assembly and returns `x` invisibly.
#' @examples
#' m <- mlir_module()
#' print(m)
#' text <- as.character(m)
#' rm(m)
#' cat(text)  # The string is independent of the module.
#' @useDynLib mlir, .registration = TRUE
#' @importFrom Rcpp evalCpp
#' @export
mlir_module <- function(context = NULL) {
  force(context)
  x <- mlir_call(cpp_module_create(context))
  class(x) <- "mlir_module"
  x
}

#' @rdname mlir_module
#' @export
as.character.mlir_module <- function(x, ...) {
  mlir_call(cpp_module_text(x))
}

#' @rdname mlir_module
#' @export
print.mlir_module <- function(x, ...) {
  text <- mlir_call(cpp_module_text(x))
  cat(text, if (endsWith(text, "\n")) "" else "\n", sep = "")
  invisible(x)
}
