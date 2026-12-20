test_that("an empty module has a typed empty attribute table", {
  expect_identical(mlir_attributes(mlir_module()), data.frame(
    operation = integer(), name = character(), value = character()
  ))
})

test_that("attributes point to the owning operation and keep large integers exact", {
  reg <- mlir_registry()
  mlir_register(reg, c("func", "arith"))
  m <- mlir_parse("func.func @big() -> i64 {
    %c = arith.constant -9007199254740993 : i64
    return %c : i64
  }", mlir_context(reg))
  ops <- mlir_ops(m)
  attrs <- mlir_attributes(m)
  expect_identical(mlir_attributes(m), attrs)
  rm(m, reg)
  invisible(gc())
  expect_identical(attrs$operation, c(2L, 2L, 3L))
  expect_identical(ops$name[attrs$operation], c("func.func", "func.func", "arith.constant"))
  expect_identical(attrs$value[match(c("sym_name", "function_type", "value"), attrs$name)],
                   c('"big"', "() -> i64", "-9007199254740993 : i64"))
})

test_that("a nested dictionary stays in one row on the root operation", {
  m <- mlir_parse('module attributes {test.cfg = {a = 1, b = {c = "deep"}}} {}')
  expect_identical(mlir_attributes(m), data.frame(
    operation = 1L, name = "test.cfg", value = '{a = 1 : i64, b = {c = "deep"}}'
  ))
})

test_that("invalid handles and unrepresentable names produce explicit errors", {
  x <- mlir_context()
  err <- mlir_try(mlir_attributes(x))$error
  expect_s3_class(err, "mlir_error_handle")
  expect_identical(conditionCall(err), quote(mlir_attributes(x)))
  restored <- unserialize(serialize(mlir_module(), NULL))
  expect_identical(mlir_try(mlir_attributes(restored))$error$reason, "expired")
  m <- mlir_parse('module attributes {"test.x\\00z" = 1 : i32} {}')
  expect_error(mlir_attributes(m), "zero byte", class = "mlir_error_native")
  m <- mlir_parse('module attributes {"test.x\\FFz" = 1 : i32} {}')
  expect_error(mlir_attributes(m), "UTF-8", class = "mlir_error_native")
})
