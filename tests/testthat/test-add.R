test_that("both operands point to the intended constants in a verified module", {
  reg <- mlir_registry()
  mlir_register(reg, "arith")
  ctx <- mlir_context(reg)
  for (pair in list(c(42L, 8L), c(-1L, -1L), c(-2147483648, -1), c(2147483647, 1))) {
    m <- mlir_add(pair[1], pair[2])
    ref <- mlir_parse(sprintf(
      "%%a = arith.constant %.0f : i32
       %%b = arith.constant %.0f : i32
       %%s = arith.addi %%a, %%b : i32", pair[1], pair[2]), ctx)
    for (inspect in list(mlir_ops, mlir_attributes, mlir_values, mlir_types, mlir_uses)) {
      expect_identical(inspect(m), inspect(ref))
    }
    expect_identical(mlir_uses(m)$source, c(2L, 3L))
  }
})

test_that("invalid operands identify the argument before forcing the context", {
  expect_identical(mlir_try(mlir_add())$error$argument, "lhs")
  expect_identical(mlir_try(mlir_add(1))$error$argument, "rhs")
  for (bad in list(NA_integer_, 0.5, 2147483648, -2147483649, 1:2, TRUE, mlir_constant(1))) {
    err <- mlir_try(mlir_add(bad, 1, stop("forced context")))$error
    expect_s3_class(err, "mlir_error_input")
    expect_identical(err$argument, "lhs")
    err <- mlir_try(mlir_add(1, bad, stop("forced context")))$error
    expect_s3_class(err, "mlir_error_input")
    expect_identical(err$argument, "rhs")
    expect_identical(conditionCall(err)[[1L]], quote(mlir_add))
  }
})

test_that("addition retains the supplied context and rejects unusable ones", {
  ctx <- mlir_context()
  expect_error(mlir_add(1, 2, ctx), class = "mlir_error_dialect")
  stale <- unserialize(serialize(ctx, NULL))
  expect_error(mlir_add(1, 2, stale), class = "mlir_error_context")
  reg <- mlir_registry()
  mlir_register(reg, "arith")
  ctx <- mlir_context(reg)
  m <- mlir_add(42L, 8L, ctx)
  expect_true(cpp_module_belongs_to(m, ctx))
  rm(ctx, reg)
  invisible(gc())
  expect_identical(mlir_ops(m)$name,
                   c("builtin.module", "arith.constant", "arith.constant", "arith.addi"))
})
