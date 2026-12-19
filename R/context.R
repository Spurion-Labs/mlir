#' Create an MLIR context
#'
#' A context holds shared resources such as types and attributes. Modules
#' created with the same context have independent bodies. Each retains the
#' context even if the original R handle is garbage collected.
#'
#' @param registry An optional [mlir_registry()]. Later registrations do not
#'   change this context. By default only the builtin dialect is available.
#' @return A session-local `mlir_context` handle for [mlir_module()].
#'   Serialized handles cannot be reused after restoration.
#' @examples
#' ctx <- mlir_context()
#' a <- mlir_module(ctx)
#' b <- mlir_module(ctx)
#' rm(ctx)
#' print(a)
#' print(b)
#' @export
mlir_context <- function(registry = NULL) {
  force(registry)
  x <- mlir_call(cpp_context_create(registry))
  class(x) <- "mlir_context"
  x
}
