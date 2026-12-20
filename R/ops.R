#' Inspect the operations in an MLIR module
#'
#' Visit each operation before its children, in region, block and operation
#' order. The result is a snapshot that remains usable after the module
#' is collected. Regions and blocks do not contribute to depth.
#'
#' @param x A live module from [mlir_module()] or [mlir_parse()].
#' @return A data frame with one row per operation. `name` is the fully
#'   qualified operation name (character) and `depth` is the number of
#'   enclosing operations (integer). The first row is always `builtin.module`
#'   at depth zero.
#' @seealso [mlir_attributes()] for named attributes and [mlir_uses()] for inputs.
#' @examples
#' reg <- mlir_registry()
#' mlir_register(reg, c("func", "arith"))
#' m <- mlir_parse("func.func @two() -> i32 {
#'   %c = arith.constant 2 : i32
#'   return %c : i32
#' }", mlir_context(reg))
#' ops <- mlir_ops(m)
#' ops
#' ops$name[ops$depth == 2L]
#' @export
mlir_ops <- function(x) {
  as.data.frame(mlir_call(cpp_module_ops(x)), stringsAsFactors = FALSE)
}
