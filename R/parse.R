#' Parse MLIR assembly
#'
#' Read trusted textual MLIR assembly into a new module. The parser uses
#' the builtin dialect. Other dialects such as func and arith are not yet
#' registered. Printing the module may normalize spacing and comments.
#'
#' @param source One non-empty character string containing MLIR assembly.
#' @inheritParams mlir_module
#' @return A verified [mlir_module()] object. Invalid assembly raises an R
#'   error with the MLIR diagnostic when available.
#' @examples
#' ctx <- mlir_context()
#' m <- mlir_parse("module @example {}", context = ctx)
#' print(m)
#' copy <- mlir_parse(as.character(m))
#' identical(as.character(m), as.character(copy))
#' @export
mlir_parse <- function(source, context = NULL) {
  if (!is.character(source) || length(source) != 1L ||
      is.na(source) || !nzchar(trimws(source))) {
    stop("Expected one non-empty character string containing MLIR assembly.")
  }
  x <- cpp_module_parse(enc2utf8(source), context)
  class(x) <- "mlir_module"
  x
}
