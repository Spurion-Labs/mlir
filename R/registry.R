#' Register MLIR dialects for new contexts
#'
#' A registry collects dialect definitions for [mlir_context()]. Registration
#' changes the registry in place. Each context copies the registrations at
#' creation and loads dialects as needed when parsing assembly.
#'
#' @param registry A live registry created by `mlir_registry()`.
#' @param dialects Character vector of case-sensitive names. Supported names
#'   are `"arith"` and `"func"`. Repeated names and `character()` have no
#'   additional effect. Invalid batches leave the registry unchanged.
#' @return `mlir_registry()` returns a session-local registry handle.
#'   `mlir_register()` returns the same registry invisibly.
#' @section Errors:
#' Unknown names raise `mlir_error_dialect` with the unsupported names in
#' `dialects`. Invalid or expired registries raise `mlir_error_registry`.
#' @examples
#' reg <- mlir_registry()
#' mlir_register(reg, c("arith", "func"))
#' ctx <- mlir_context(reg)
#' mlir_parse("func.func private @example()", ctx)
#' @export
mlir_registry <- function() {
  x <- mlir_call(cpp_registry_create())
  class(x) <- "mlir_registry"
  x
}

#' @rdname mlir_registry
#' @export
mlir_register <- function(registry, dialects) {
  if (missing(registry)) {
    abort_mlir("Supply an MLIR registry.", "mlir_error_input", argument = "registry")
  }
  if (missing(dialects) || !is.character(dialects) || !is.null(dim(dialects)) ||
      anyNA(dialects) || any(!nzchar(trimws(dialects)))) {
    abort_mlir("Supply a character vector of non-empty dialect names.",
               "mlir_error_input", argument = "dialects")
  }
  force(registry)
  dialects <- unique(enc2utf8(dialects))
  unknown <- mlir_call(cpp_registry_register(registry, dialects))
  if (length(unknown)) {
    abort_mlir(paste("Unsupported MLIR dialects:", paste(unknown, collapse = ", ")),
               "mlir_error_dialect", argument = "dialects", dialects = unknown)
  }
  invisible(registry)
}
