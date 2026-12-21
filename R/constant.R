#' Build a module containing one integer constant
#'
#' Create an `arith.constant` operation directly in a fresh module.
#' The result has signless MLIR type `i32`. Values use the signed range.
#'
#' @param value One unclassed integer or double representing a whole number
#'   from -2147483648 through 2147483647. Use a double for the lower bound
#'   because R reserves that integer bit pattern for `NA_integer_`.
#' @param context A live [mlir_context()] with `arith` registered, or
#'   `NULL` to create a private context with `arith` available.
#' @return A verified [mlir_module()] that owns the constant.
#' @examples
#' m <- mlir_constant(42L)
#' mlir_attributes(m)
#' mlir_values(m)
#' mlir_try(mlir_constant(1.5))$error
#' @export
mlir_constant <- function(value, context = NULL) {
  check_i32(value, "value", sys.call())
  context <- arithmetic_context(context)
  x <- mlir_call(cpp_module_constant(value, context))
  class(x) <- "mlir_module"
  x
}

check_i32 <- function(value, argument, call) {
  if (missing(value) || is.object(value) || !is.null(dim(value)) ||
      !(typeof(value) %in% c("integer", "double")) || length(value) != 1L ||
      !is.finite(value) || value != trunc(value) ||
      value < -2147483648 || value > 2147483647) {
    abort_mlir("Supply one whole number from -2147483648 to 2147483647.",
               "mlir_error_input", argument = argument, call = call)
  }
}

arithmetic_context <- function(context) {
  if (is.null(context)) {
    registry <- mlir_registry()
    mlir_register(registry, "arith")
    context <- mlir_context(registry)
  }
  context
}
