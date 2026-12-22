test_that("named modules round-trip through MLIR assembly", {
  m <- mlir_parse("module @outer { module @inner {} }")
  expect_s3_class(m, "mlir_module")
  text <- as.character(m)
  expect_match(text, "module @outer", fixed = TRUE)
  expect_match(text, "module @inner", fixed = TRUE)
  copy <- mlir_parse(text)
  expect_false(identical(copy, m))
  expect_identical(as.character(copy), text)
  expect_identical(as.character(mlir_parse("module {}")),
                   as.character(mlir_module()))
})

test_that("parse errors leave shared contexts usable", {
  ctx <- mlir_context()
  a <- mlir_parse("module @a {}", ctx)
  expect_error(mlir_parse("module {", ctx), "MLIR parse failed: .+")
  b <- mlir_parse("module @b {}", context = ctx)
  expect_true(cpp_module_belongs_to(a, ctx))
  expect_true(cpp_module_belongs_to(b, ctx))
  rm(ctx, a)
  invisible(gc())
  expect_match(as.character(b), "module @b", fixed = TRUE)
})

test_that("invalid sources and contexts fail at the API boundary", {
  for (x in list(NULL, 1, NA_character_, character(), c("a", "b"), "", " \n")) {
    expect_error(mlir_parse(x), "non-empty character string")
  }
  expect_error(mlir_parse("module {}", mlir_module()), "Invalid MLIR context")
  restored <- unserialize(serialize(mlir_context(), NULL))
  expect_error(mlir_parse("module {}", restored), "no longer live")
})

test_that("parser diagnostics are available through base R conditions", {
  ctx <- mlir_context()
  err <- tryCatch(mlir_parse("module {", ctx), mlir_error_parse = identity)
  expect_identical(class(err), c("mlir_error_parse", "mlir_error", "error", "condition"))
  expect_identical(conditionCall(err), quote(mlir_parse("module {", ctx)))
  expect_identical(err$line, 1L)
  expect_identical(err$column, 7L)
  expect_true(nzchar(err$diagnostic))
  expect_match(conditionMessage(err), err$diagnostic, fixed = TRUE)

  next_err <- tryCatch(mlir_parse("\nmodule {", ctx), mlir_error = identity)
  expect_identical(next_err$line, 2L)
  expect_s3_class(mlir_parse("module {}", ctx), "mlir_module")
})

test_that("invalid R input is distinct from invalid assembly", {
  err <- tryCatch(mlir_parse(NA_character_), mlir_error = identity)
  expect_s3_class(err, "mlir_error_input")
  expect_identical(err$argument, "source")
  expect_false(inherits(err, "mlir_error_parse"))
})

test_that("a failed parse preserves source coordinates before the next parse", {
  ctx <- mlir_context()
  e <- mlir_try(mlir_parse("\nmodule {", ctx))$error
  expect_identical(e$location, 'loc("-":2:7)')
  expect_identical(e$diagnostics[[1L]]$location, e$location)
  expect_identical(conditionCall(e), quote(mlir_parse("\nmodule {", ctx)))
  expect_s3_class(mlir_parse("module {}", ctx), "mlir_module")
})
