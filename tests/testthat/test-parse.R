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
