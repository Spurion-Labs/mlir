#' Inspect operation attributes
#'
#' An attribute describes an operation. For example, the `value` attribute
#' of `arith.constant` holds the constant. Use `operation` to look up its
#' owner in [mlir_ops()] for the same unchanged module.
#'
#' @param x A live module from [mlir_module()] or [mlir_parse()].
#' @return A data frame with one row per named attribute in operation order.
#'   Operations without attributes contribute no rows. The table remains
#'   usable after R collects the module.
#'   * `operation` is the one-based integer row number in [mlir_ops()].
#'   * `name` is the attribute name as text.
#'   * `value` is the text printed by MLIR. It keeps type annotations,
#'     quotes around strings and all digits of large integers. MLIR may
#'     change the spelling used in the input. A dictionary stays in one row.
#' @details Attribute names must be valid UTF-8 without zero bytes.
#'   Other names raise an `mlir_error_native` error.
#' @examples
#' reg <- mlir_registry()
#' mlir_register(reg, c("func", "arith"))
#' m <- mlir_parse("func.func @big() -> i64 {
#'   %c = arith.constant -9007199254740993 : i64
#'   return %c : i64
#' }", mlir_context(reg))
#' attrs <- mlir_attributes(m)
#' ops <- mlir_ops(m)
#' attrs$value[ops$name[attrs$operation] == "arith.constant" & attrs$name == "value"]
#' @export
mlir_attributes <- function(x) {
  rows <- mlir_call(cpp_module_attributes(x))
  if (!all(validUTF8(rows$name))) {
    abort_mlir("Attribute names must be valid UTF-8.", "mlir_error_native")
  }
  as.data.frame(rows, stringsAsFactors = FALSE)
}
