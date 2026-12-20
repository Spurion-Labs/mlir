#' Inspect operation attributes
#'
#' An attribute describes an operation. For example, `arith.constant`
#' stores its constant in the `value` attribute.
#'
#' @param x A live module from [mlir_module()] or [mlir_parse()].
#' @return A data frame with one row per named attribute in operation order.
#'   Operations without attributes have no rows.
#'   * `operation` is the row number in [mlir_ops()] for the same module.
#'   * `name` is the attribute name.
#'   * `value` is MLIR's printed text. It preserves large integers exactly.
#'     A dictionary stays in one row. Spelling may differ from the input.
#' @details The table remains usable after R collects the module.
#'   Names with invalid UTF-8 or zero bytes raise `mlir_error_native`.
#' @seealso [mlir_uses()] to trace the inputs of an operation.
#' @examples
#' reg <- mlir_registry()
#' mlir_register(reg, c("func", "arith"))
#' m <- mlir_parse("func.func @big() -> i64 {
#'   %c = arith.constant -9007199254740993 : i64
#'   return %c : i64
#' }", mlir_context(reg))
#' attrs <- mlir_attributes(m)
#' ops <- mlir_ops(m)
#' constant <- ops$name[attrs$operation] == "arith.constant"
#' attrs$value[constant & attrs$name == "value"]
#' @export
mlir_attributes <- function(x) {
  rows <- mlir_call(cpp_module_attributes(x))
  if (!all(validUTF8(rows$name))) {
    abort_mlir("Attribute names must be valid UTF-8.", "mlir_error_native")
  }
  as.data.frame(rows, stringsAsFactors = FALSE)
}
