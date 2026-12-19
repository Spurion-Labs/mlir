# Signal only after the native call has returned and released its resources.
abort_mlir <- function(message, class, ..., call = sys.call(sys.parent())) {
  stop(errorCondition(message, ..., class = c(class, "mlir_error"), call = call))
}
