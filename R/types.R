#' Inspect distinct types and their element types
#'
#' Starting with [mlir_values()] in row order, include each new type once,
#' immediately followed by any unseen element types, recursively. Tuple fields
#' and function signatures are not element types. The data frame remains
#' usable after the module is collected.
#'
#' @param x A live module from [mlir_module()] or [mlir_parse()].
#' @return A data frame with one row per distinct type.
#'   * `type` is MLIR's printed type. Join it to [mlir_values()] by `type`
#'     within the same unchanged module.
#'   * `kind` is integer, float, index, tensor, vector, memref, complex,
#'     tuple, function, none or other for unrecognized types.
#'   * `bit_width` is the integer width of a recognized integer or floating
#'     point scalar, or `NA` otherwise.
#'   * `shape` is a list of numeric vectors. Dynamic and scalable dimensions
#'     are `NA`, rank zero is `numeric(0)`, and unranked or non-shaped types
#'     have `NULL`. Dimensions above 2^53 raise an error to avoid rounding.
#'   * `element_type` refers to another row by `type` for shaped and complex
#'     types, or is `NA` when there is no element type.
#' @examples
#' reg <- mlir_registry()
#' mlir_register(reg, "func")
#' m <- mlir_parse("func.func @example(%x: tensor<2x3xf64>) {
#'   return
#' }", mlir_context(reg))
#' types <- mlir_types(m)
#' types$shape[[1]]
#' types$bit_width[match(types$element_type[1], types$type)]
#' @export
mlir_types <- function(x) {
  rows <- mlir_call(cpp_module_types(x))
  out <- data.frame(type = rows$type, kind = rows$kind,
                    bit_width = rows$bit_width, stringsAsFactors = FALSE)
  out$shape <- rows$shape
  out$element_type <- rows$type[rows$element]
  out
}
