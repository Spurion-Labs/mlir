test_that("a constructed constant matches parsed IR including the signed limits", {
  reg <- mlir_registry()
  mlir_register(reg, "arith")
  ctx <- mlir_context(reg)
  for (value in list(42L, 0, -7L, -2147483648, 2147483647)) {
    m <- mlir_constant(value)
    ref <- mlir_parse(sprintf("%%c = arith.constant %.0f : i32", value), ctx)
    for (inspect in list(mlir_ops, mlir_attributes, mlir_values, mlir_types, mlir_uses)) {
      expect_identical(inspect(m), inspect(ref))
    }
  }
})

test_that("invalid values fail before any conversion or context access", {
  expect_error(mlir_constant(), class = "mlir_error_input")
  for (bad in list(NULL, numeric(), 1:2, TRUE, "1", 1i, factor("1"), matrix(1),
                   NA_integer_, NA_real_, NaN, Inf, -Inf, 1.5, -2147483649, 2147483648)) {
    err <- mlir_try(mlir_constant(bad, stop("forced context")))$error
    expect_s3_class(err, "mlir_error_input")
    expect_identical(err$argument, "value")
    expect_identical(conditionCall(err)[[1L]], quote(mlir_constant))
  }
})

test_that("the constructor respects shared contexts and module lifetimes", {
  ctx <- mlir_context()
  expect_error(mlir_constant(1L, ctx), class = "mlir_error_dialect")
  expect_error(mlir_parse("%c = arith.constant 1 : i32", ctx), class = "mlir_error_parse")
  expect_error(mlir_constant(1L, mlir_module()), class = "mlir_error_context")
  stale <- unserialize(serialize(ctx, NULL))
  expect_error(mlir_constant(1L, stale), class = "mlir_error_context")

  reg <- mlir_registry()
  mlir_register(reg, "arith")
  ctx <- mlir_context(reg)
  a <- mlir_constant(1L, ctx)
  b <- mlir_constant(2L, ctx)
  expect_true(cpp_module_belongs_to(a, ctx))
  expect_identical(mlir_attributes(a)$value, "1 : i32")
  rm(a, reg, ctx)
  invisible(gc())
  expect_identical(mlir_attributes(b)$value, "2 : i32")
})
