test_that("a clone has its own handle and keeps the original context alive", {
  reg <- mlir_registry()
  mlir_register(reg, "arith")
  ctx <- mlir_context(reg)
  original <- mlir_add(42L, 8L, ctx)
  alias <- original
  copy <- mlir_clone(original)
  expect_s3_class(copy, "mlir_module")
  expect_identical(alias, original)
  expect_false(identical(copy, original))
  expect_true(cpp_module_belongs_to(copy, ctx))
  before <- as.character(original)
  rm(alias, original, ctx, reg)
  invisible(gc())
  expect_identical(as.character(copy), before)
  expect_identical(mlir_uses(copy)$source, c(2L, 3L))
})

test_that("nested operations and references survive cloning in either order", {
  reg <- mlir_registry()
  mlir_register(reg, c("func", "arith"))
  original <- mlir_parse("module @outer {
    func.func @increment(%x: i32) -> i32 {
      %one = arith.constant 1 : i32
      %sum = arith.addi %x, %one : i32
      return %sum : i32
    }
  }", mlir_context(reg))
  inspect <- function(m) list(as.character(m), mlir_ops(m), mlir_attributes(m),
                              mlir_values(m), mlir_types(m), mlir_uses(m))
  expected <- inspect(original)
  copy <- mlir_clone(original)
  another <- mlir_clone(copy)
  rm(copy)
  invisible(gc())
  expect_identical(inspect(original), expected)
  rm(original)
  invisible(gc())
  expect_identical(inspect(another), expected)
  expect_identical(mlir_ops(mlir_clone(mlir_module()))$name, "builtin.module")
})

test_that("cloning rejects invalid and serialized handles at the public call", {
  x <- mlir_context()
  err <- mlir_try(mlir_clone(x))$error
  expect_s3_class(err, "mlir_error_handle")
  expect_identical(conditionCall(err), quote(mlir_clone(x)))
  expect_identical(err$reason, "invalid")
  x <- unserialize(serialize(mlir_module(), NULL))
  err <- mlir_try(mlir_clone(x))$error
  expect_s3_class(err, "mlir_error_handle")
  expect_identical(err$reason, "expired")
  expect_identical(err$argument, "x")
  expect_identical(conditionCall(err), quote(mlir_clone(x)))
})
