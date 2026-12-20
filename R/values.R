#' Inspect SSA definitions and their types
#'
#' Each operation result and block argument appears once, including unused
#' values. In [mlir_ops()] order, each operation contributes its results
#' followed by the arguments of its directly owned blocks in block order.
#' The snapshot remains usable after the module is collected.
#'
#' @param x A live module from [mlir_module()] or [mlir_parse()].
#' @return A data frame with one-based integer indices and a character column
#'   containing the MLIR type of each definition.
#'   * `value_id` is the row number in this snapshot before filtering or
#'     sorting. Join on this column only within the same unchanged module.
#'   * `source` is the [mlir_ops()] row that produces the result or owns the block.
#'   * `result` is the result position, or `NA` for a block argument.
#'   * `block` and `argument` give the block number and the position within
#'     that block. Blocks are numbered across the source operation's regions,
#'     starting at one for each operation. Both fields are `NA` for results.
#'   * `type` is the type printed by MLIR, such as `i32` or `tensor<2xf64>`.
#' @seealso [mlir_uses()] for the operands that refer to these definitions.
#' @examples
#' reg <- mlir_registry()
#' mlir_register(reg, "func")
#' m <- mlir_parse("func.func @pick(%x: i32, %y: i64) -> i64 {
#'   return %y : i64
#' }", mlir_context(reg))
#' values <- mlir_values(m)
#' inputs <- mlir_uses(m)[c("value_id", "consumer", "operand")]
#' merge(values, inputs, by = "value_id", all.x = TRUE)
#' @export
mlir_values <- function(x) {
  snapshot <- mlir_call(cpp_module_values(x))
  values <- snapshot$values
  values$type <- snapshot$types[values$type]
  as.data.frame(values, stringsAsFactors = FALSE)
}
