#' Build an integer addition from two constants
#'
#' Build two `i32` constants and an `arith.addi` operation that reads them
#' in order. The addition remains in the module for inspection. No sum is
#' computed in R, even when the mathematical sum exceeds the signed range.
#'
#' @param lhs,rhs Left and right operands. Each must be a whole number in
#'   the signed 32-bit range accepted by [mlir_constant()].
#' @inheritParams mlir_constant
#' @return A verified [mlir_module()] containing both constants and the addition.
#' @examples
#' m <- mlir_add(42L, 8L)
#' mlir_ops(m)
#' mlir_uses(m)
#' mlir_try(mlir_add(42L, 0.5))$error$argument
#' @export
mlir_add <- function(lhs, rhs, context = NULL) {
  check_i32(lhs, "lhs", sys.call())
  check_i32(rhs, "rhs", sys.call())
  context <- arithmetic_context(context)
  x <- mlir_call(cpp_module_add(lhs, rhs, context))
  class(x) <- "mlir_module"
  x
}
