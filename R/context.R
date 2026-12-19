#' Create an MLIR context
#'
#' A context holds shared resources such as types and attributes. Modules
#' created with the same context have independent bodies. Each retains the
#' context even if the original R handle is garbage collected.
#'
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
mlir_context <- function() {
  x <- mlir_call(cpp_context_create())
  class(x) <- "mlir_context"
  x
}
