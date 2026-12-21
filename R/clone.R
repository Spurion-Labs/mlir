#' Clone an MLIR module
#'
#' Assignment (`alias <- x`) shares a module. `mlir_clone(x)` copies the
#' operations into a separate module in the same context. Either module can
#' be garbage collected first. Cloning preserves the program as it is now.
#'
#' @param x A live [mlir_module()] from this R session.
#' @return A verified `mlir_module` with its own operations.
#' @examples
#' original <- mlir_add(42L, 8L)
#' copy <- mlir_clone(original)
#' identical(original, copy)
#' identical(as.character(original), as.character(copy))
#' rm(original)
#' invisible(gc())
#' mlir_uses(copy)
#' @export
mlir_clone <- function(x) {
  force(x)
  copy <- mlir_call(cpp_module_clone(x))
  class(copy) <- "mlir_module"
  copy
}
