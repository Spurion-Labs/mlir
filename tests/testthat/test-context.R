test_that("modules retain a shared context after its R handle is collected", {
  ctx <- mlir_context()
  expect_s3_class(ctx, "mlir_context")
  a <- mlir_module(context = ctx)
  b <- mlir_module(ctx)
  expect_false(identical(a, b))
  rm(ctx)
  invisible(gc())

  expected <- as.character(mlir_module())
  expect_identical(as.character(a), expected)
  rm(a)
  invisible(gc())
  expect_identical(as.character(b), expected)
})

test_that("a context can be reused after its modules are collected", {
  ctx <- mlir_context()
  m <- mlir_module(ctx)
  text <- as.character(m)
  rm(m)
  invisible(gc())
  expect_identical(as.character(mlir_module(ctx)), text)
  expect_identical(as.character(mlir_module(NULL)), text)
})

test_that("invalid contexts fail before native access", {
  expect_error(mlir_module(mlir_module()), "Invalid MLIR context")
  expect_error(mlir_module(structure(list(), class = "mlir_context")),
               "Invalid MLIR context")
  ctx <- mlir_context()
  restored <- unserialize(serialize(ctx, NULL))
  expect_error(mlir_module(restored), "no longer live")
  expect_s3_class(mlir_module(ctx), "mlir_module")
})

test_that("a temporary context outlives its R handle", {
  m <- mlir_module(mlir_context())
  invisible(gc())
  expect_identical(as.character(m), as.character(mlir_module()))
})

test_that("the supplied context is used by the native module", {
  ctx <- mlir_context()
  other <- mlir_context()
  a <- mlir_module(ctx)
  b <- mlir_module(context = ctx)
  expect_true(cpp_module_belongs_to(a, ctx), info = "Supplied context ignored")
  expect_true(cpp_module_belongs_to(b, ctx))
  expect_false(cpp_module_belongs_to(a, other))
  expect_false(cpp_module_belongs_to(mlir_module(), ctx))
})
