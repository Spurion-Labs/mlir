abort_mlir <- function(message, class, ..., call = sys.call(sys.parent())) {
  stop(errorCondition(message, ..., class = c(class, "mlir_error"), call = call))
}

# Force the public call before entering tryCatch. Never catch arbitrary R errors.
mlir_call <- function(expr, call = sys.call(sys.parent())) {
  force(call)
  result <- tryCatch(expr, `C++Error` = function(e) {
    abort_mlir(conditionMessage(e), "mlir_error_native", parent = e, call = call)
  })
  if (inherits(result, "mlir_native_failure")) {
    signal_failure(result, call)
  }
  if (!inherits(result, "mlir_native_result")) return(result)

  for (d in result$diagnostics) {
    if (identical(d$severity, "warning")) {
      warning(warningCondition(d$message, class = "mlir_warning",
                               diagnostic = d, call = call))
    } else {
      signalCondition(structure(list(message = d$message, call = call, diagnostic = d),
                                class = c("mlir_diagnostic", "condition")))
    }
  }
  result$value
}

signal_failure <- function(result, call) {
  kind <- result$kind
  class <- paste0("mlir_error_", kind)
  if (kind %in% c("handle", "context", "registry")) {
    if (kind != "handle") class <- c(class, "mlir_error_handle")
    abort_mlir(result$message, class, reason = result$reason,
               argument = if (kind == "handle") "x" else kind, call = call)
  }

  errors <- Filter(function(d) identical(d$severity, "error"), result$diagnostics)
  primary <- if (length(errors)) errors[[1L]] else {
    list(message = result$message, severity = "error", location = NA_character_,
         line = NA_integer_, column = NA_integer_, notes = list())
  }
  message <- result$message
  if (length(errors)) {
    where <- if (is.na(primary$line) || is.na(primary$column)) "" else
      sprintf("line %d, column %d: ", primary$line, primary$column)
    message <- paste0(message, ": ", where, primary$message)
  }
  abort_mlir(message, class, diagnostic = primary$message, severity = primary$severity,
             location = primary$location, line = primary$line, column = primary$column,
             notes = primary$notes, diagnostics = result$diagnostics, call = call)
}

#' Capture an MLIR error as a value
#'
#' Evaluate an expression once. Only errors inheriting from `mlir_error`
#' are caught. Other R errors, warnings and interrupts propagate normally.
#'
#' @param expr An R expression to evaluate.
#' @return A list with `value` and `error`. On success `error` is NULL.
#'   On failure `value` is NULL and `error` is the original condition.
#' @section Error classes:
#' All package errors inherit from `mlir_error`, `error` and `condition`.
#' Invalid arguments raise `mlir_error_input`. Invalid or expired handles
#' raise `mlir_error_handle` with `argument` and `reason` fields. Context
#' and registry errors also inherit from `mlir_error_context` and
#' `mlir_error_registry` respectively. Unknown dialects raise `mlir_error_dialect`.
#' Parsing, verification and printing use `mlir_error_parse`,
#' `mlir_error_verification` and `mlir_error_print` respectively.
#' Unexpected C++ exceptions use `mlir_error_native` and retain their
#' original condition in `parent`.
#' @examples
#' result <- mlir_try(mlir_parse("module {"))
#' conditionMessage(result$error)
#' result$error$line
#' mlir_try(mlir_module())$value
#' @export
mlir_try <- function(expr) {
  tryCatch(list(value = force(expr), error = NULL),
           mlir_error = function(e) list(value = NULL, error = e))
}
