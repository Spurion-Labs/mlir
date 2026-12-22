test_that("context and module handles have typed errors and public calls", {
  e <- mlir_try(mlir_parse("module {}", context = 42))$error
  expect_s3_class(e, "mlir_error_context")
  expect_s3_class(e, "mlir_error_handle")
  expect_identical(conditionCall(e), quote(mlir_parse("module {}", context = 42)))
  expect_identical(e$reason, "invalid")
  expect_identical(e$argument, "context")

  ctx <- unserialize(serialize(mlir_context(), NULL))
  e <- tryCatch(mlir_module(ctx), mlir_error = identity)
  expect_s3_class(e, "mlir_error_context")
  expect_identical(e$reason, "expired")
  expect_identical(conditionCall(e), quote(mlir_module(ctx)))

  m <- unserialize(serialize(mlir_module(), NULL))
  for (fun in list(print, as.character)) {
    e <- mlir_try(fun(m))$error
    expect_s3_class(e, "mlir_error_handle")
    expect_identical(e$argument, "x")
    expect_identical(e$reason, "expired")
  }
})

test_that("diagnostic notes retain the original definition and do not leak across calls", {
  ctx <- mlir_context()
  src <- "module @outer {\n  module @a {}\n  module @a {}\n}"
  e <- mlir_try(mlir_parse(src, ctx))$error
  expect_s3_class(e, "mlir_error_parse")
  expect_identical(e$line, 3L)
  expect_identical(e$severity, "error")
  expect_identical(e$diagnostics[[1]]$notes, e$notes)
  lines <- vapply(e$notes, function(note) note$line, integer(1))
  expect_true(2L %in% lines, info = "Missing original definition")
  note <- e$notes[[which(lines == 2L)[1]]]
  expect_identical(note$severity, "note")
  expect_identical(note$column, 3L)
  expect_true(nzchar(note$message))
  expect_true(nzchar(note$location))
  expect_length(mlir_try(mlir_parse("module {", ctx))$error$notes, 0)
  expect_s3_class(mlir_parse("module @ok {}", ctx), "mlir_module")
})

test_that("mlir_try catches only MLIR conditions", {
  ok <- mlir_try(mlir_module())
  expect_s3_class(ok$value, "mlir_module")
  expect_null(ok$error)
  expect_identical(mlir_try(NULL), list(value = NULL, error = NULL))
  bad <- mlir_try(mlir_parse(NA_character_))
  expect_null(bad$value)
  expect_s3_class(bad$error, "mlir_error_input")
  expect_error(mlir_try(stop("unrelated")), "unrelated")
  expect_error(mlir_try(mlir_parse(stop("caller failed"))), "caller failed")
})

test_that("a missing source reports an input condition", {
  expect_s3_class(mlir_try(mlir_parse())$error, "mlir_error_input")
})

test_that("the bridge retains unexpected native exceptions", {
  cause <- errorCondition("native problem", class = "C++Error")
  e <- mlir_try(mlir_call(stop(cause)))$error
  expect_s3_class(e, "mlir_error_native")
  expect_identical(e$parent, cause)
})

test_that("the bridge preserves diagnostics and dispatches by kind", {
  note <- list(message = "extra detail", severity = "note")
  diagnostic <- list(message = "bad type", severity = "error",
                     location = "loc(unknown)", line = NA_integer_,
                     column = NA_integer_, notes = list(note))
  failure <- structure(list(kind = "verification", message = "Verification failed",
                            diagnostics = list(note, diagnostic)),
                       class = "mlir_native_failure")
  e <- mlir_try(mlir_call(failure))$error
  expect_s3_class(e, "mlir_error_verification")
  expect_identical(e$diagnostic, "bad type")
  expect_identical(e$notes, list(note))
  expect_identical(e$diagnostics, failure$diagnostics)
  failure$kind <- "print"
  failure$diagnostics <- list()
  expect_s3_class(mlir_try(mlir_call(failure))$error, "mlir_error_print")

  warning <- list(message = "check source", severity = "warning")
  result <- structure(list(value = 42L, diagnostics = list(warning)),
                      class = "mlir_native_result")
  expect_warning(out <- mlir_call(result), class = "mlir_warning")
  expect_identical(out, 42L)
})

test_that("arithmetic dialect failures retain the public call and diagnostic", {
  ctx <- mlir_context()
  for (expr in list(quote(mlir_constant(1L, ctx)), quote(mlir_add(1L, 2L, ctx)))) {
    e <- mlir_try(eval(expr))$error
    expect_s3_class(e, "mlir_error_dialect")
    expect_identical(conditionCall(e), expr)
    expect_identical(e$severity, "error")
    expect_identical(e$diagnostic, "Register arith before creating the context.")
    expect_identical(e$diagnostics, list())
  }
  expect_s3_class(mlir_module(ctx), "mlir_module")
})

test_that("a real Rcpp exception retains its cause across the condition bridge", {
  # Bypass public input validation to exercise the native i32 guard.
  e <- mlir_try(mlir_call(cpp_module_add(1, 0.5, NULL)))$error
  expect_s3_class(e, "mlir_error_native")
  expect_s3_class(e$parent, "C++Error")
  expect_identical(conditionMessage(e), conditionMessage(e$parent))
  expect_match(conditionMessage(e), "signed i32 range")
})
