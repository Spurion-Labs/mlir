#' Parse MLIR assembly
#'
#' Read trusted textual MLIR assembly into a new module. The parser uses
#' the builtin dialect. Other dialects such as func and arith are not yet
#' registered. Printing the module may normalize spacing and comments.
#'
#' @param source One non-empty character string containing MLIR assembly.
#' @inheritParams mlir_module
#' @return A verified [mlir_module()] object.
#' @section Errors:
#' Invalid R input for `source` raises `mlir_error_input`. Invalid assembly
#' raises `mlir_error_parse` with `diagnostic`, `line` and `column` fields.
#' Missing coordinates are `NA_integer_`. Both classes inherit from
#' `mlir_error` and can be handled with [tryCatch()].
#' @examples
#' ctx <- mlir_context()
#' m <- mlir_parse("module @example {}", context = ctx)
#' print(m)
#' copy <- mlir_parse(as.character(m))
#' identical(as.character(m), as.character(copy))
#' err <- tryCatch(mlir_parse("module {"), mlir_error_parse = identity)
#' err$line
#' err$column
#' @export
mlir_parse <- function(source, context = NULL) {
  if (!is.character(source) || length(source) != 1L ||
      is.na(source) || !nzchar(trimws(source))) {
    abort_mlir("Expected one non-empty character string containing MLIR assembly.",
               "mlir_error_input", argument = "source")
  }
  x <- cpp_module_parse(enc2utf8(source), context)
  if (is.list(x)) {
    where <- if (is.na(x$line) || is.na(x$column)) {
      ""
    } else {
      sprintf("line %d, column %d: ", x$line, x$column)
    }
    abort_mlir(paste0("MLIR parse failed: ", where, x$diagnostic),
               "mlir_error_parse", diagnostic = x$diagnostic,
               line = x$line, column = x$column)
  }
  class(x) <- "mlir_module"
  x
}
