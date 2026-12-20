test_that("empty snapshots have typed columns and reject invalid handles", {
  expect_identical(mlir_values(mlir_module()), data.frame(
    value_id = integer(), source = integer(), result = integer(),
    block = integer(), argument = integer(), type = character()
  ))
  x <- mlir_context()
  err <- mlir_try(mlir_values(x))$error
  expect_s3_class(err, "mlir_error_handle")
  expect_identical(conditionCall(err), quote(mlir_values(x)))
  restored <- unserialize(serialize(mlir_module(), NULL))
  expect_identical(mlir_try(mlir_values(restored))$error$reason, "expired")
})

test_that("a left join preserves unused definitions and repeated uses", {
  reg <- mlir_registry()
  mlir_register(reg, c("func", "arith"))
  m <- mlir_parse("func.func @twice(%x: i32, %y: i64) -> i32 {
    %unused = arith.constant 1 : i32
    %z = arith.addi %x, %x : i32
    return %z : i32
  }", mlir_context(reg))
  values <- mlir_values(m)
  uses <- mlir_uses(m)
  expect_identical(mlir_values(m), values)
  rm(m)
  invisible(gc())
  expect_identical(values, data.frame(
    value_id = 1:4, source = c(2L, 2L, 3L, 4L),
    result = c(NA_integer_, NA_integer_, 1L, 1L),
    block = c(1L, 1L, NA_integer_, NA_integer_),
    argument = c(1L, 2L, NA_integer_, NA_integer_),
    type = c("i32", "i64", "i32", "i32")
  ))
  joined <- merge(values, uses[c("value_id", "consumer")], by = "value_id", all.x = TRUE)
  expect_identical(joined$value_id, c(1L, 1L, 2L, 3L, 4L))
  expect_identical(joined$consumer, c(4L, 4L, NA_integer_, NA_integer_, 5L))
})

test_that("result IDs follow definitions even when uses reverse their order", {
  reg <- mlir_registry()
  mlir_register(reg, c("func", "arith"))
  m <- mlir_parse("func.func @pair(%a: i32, %b: i32) -> (i1, i32) {
    %sum, %overflow = arith.addui_extended %a, %b : i32, i1
    return %overflow, %sum : i1, i32
  }", mlir_context(reg))
  values <- mlir_values(m)
  uses <- mlir_uses(m)
  expect_identical(uses$value_id, c(1L, 2L, 4L, 3L), info = "Incorrect definition join")
  expect_identical(values$type[uses$value_id], c("i32", "i32", "i1", "i32"))
  only_second <- mlir_parse("func.func @carry(%a: i32, %b: i32) -> i1 {
    %sum, %overflow = arith.addui_extended %a, %b : i32, i1
    return %overflow : i1
  }", mlir_context(reg))
  expect_identical(mlir_uses(only_second)$value_id, c(1L, 2L, 4L))
  for (field in c("source", "result", "block", "argument")) {
    expect_identical(values[[field]][uses$value_id], uses[[field]])
  }
})

test_that("type text preserves shaped types and mixed-width adds fail at parse time", {
  reg <- mlir_registry()
  mlir_register(reg, c("func", "arith"))
  ctx <- mlir_context(reg)
  m <- mlir_parse("func.func @id(%x: tensor<?x2xf64>) -> tensor<?x2xf64> {
    return %x : tensor<?x2xf64>
  }", ctx)
  expect_identical(mlir_values(m)$type, "tensor<?x2xf64>")
  expect_error(mlir_parse("func.func @bad(%x: i32, %y: i64) -> i32 {
    %z = arith.addi %x, %y : i32
    return %z : i32
  }", ctx), class = "mlir_error_parse")
})
