#' Parse MLIR assembly
#'
#' Read trusted textual MLIR assembly into a new module. The parser uses
#' the builtin dialect by default. Supply a context created with a
#' [mlir_registry()] to enable additional dialects. Printing may normalize
#' spacing and comments.
#'
#' @param source One non-empty character string containing MLIR assembly.
#' @inheritParams mlir_module
#' @return A verified [mlir_module()] object.
#' @section Errors:
#' Invalid R input for `source` raises `mlir_error_input`. Invalid assembly
#' raises `mlir_error_parse` with `diagnostic`, `line` and `column` fields.
#' The first error also supplies `severity`, `location` and `notes`. The
#' `diagnostics` field contains all records, each with a message, severity,
#' location, line, column and nested notes. See [mlir_try()] for recovery.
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
  if (missing(source) || !is.character(source) || length(source) != 1L ||
      is.na(source) || !nzchar(trimws(source))) {
    abort_mlir("Expected one non-empty character string containing MLIR assembly.",
               "mlir_error_input", argument = "source")
  }
  force(context)
  x <- mlir_call(cpp_module_parse(enc2utf8(source), context))
  class(x) <- "mlir_module"
  x
}
