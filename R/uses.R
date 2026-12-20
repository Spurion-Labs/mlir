#' Trace operand uses to their definitions
#'
#' Each row describes one operand. Together, `consumer` and `operand` identify
#' a use. If an operation reads a value twice, both rows share its `value_id`.
#' Unused results and unused arguments have no rows. Rows follow [mlir_ops()]
#' order and then operand order. The snapshot contains no native handles.
#'
#' @param x A live module from [mlir_module()] or [mlir_parse()].
#' @return A data frame of one-based integer indices. Use the same module
#'   for both this table and [mlir_ops()]. Inapplicable fields are `NA`.
#'   * `consumer` is the row of the operation using the value in [mlir_ops()].
#'   * `operand` is the input position on that operation.
#'   * `source` is the row of the operation producing the result or containing
#'     the block that declares the argument.
#'   * `result` is the output position on the producing operation.
#'   * `block` counts blocks across the source operation's regions in order,
#'     restarting at one for each source operation.
#'   * `argument` is the position in that block's argument list.
#'   * `value_id` identifies the definition in [mlir_values()] for the same
#'     unchanged module.
#' @seealso [mlir_ops()] to look up operation names by row number.
#' @examples
#' reg <- mlir_registry()
#' mlir_register(reg, c("func", "arith"))
#' m <- mlir_parse("func.func @sum() -> i32 {
#'   %a = arith.constant 2 : i32
#'   %b = arith.constant 3 : i32
#'   %c = arith.addi %a, %b : i32
#'   return %c : i32
#' }", mlir_context(reg))
#' ops <- mlir_ops(m)
#' uses <- mlir_uses(m)
#' uses
#' # Which operation produced the returned value?
#' returned <- uses[ops$name[uses$consumer] == "func.return", ]
#' ops$name[returned$source]
#' @export
mlir_uses <- function(x) {
  as.data.frame(mlir_call(cpp_module_uses(x)), stringsAsFactors = FALSE)
}
