use_module <- function(source) {
  reg <- mlir_registry()
  mlir_register(reg, c("func", "arith"))
  mlir_parse(source, mlir_context(reg))
}

test_that("a module without operands has a stable empty schema", {
  empty <- data.frame(consumer = integer(), operand = integer(), source = integer(),
                      result = integer(), block = integer(), argument = integer(),
                      value_id = integer())
  expect_identical(mlir_uses(mlir_module()), empty)
})

test_that("each operand refers to the corresponding operation row", {
  m <- use_module("func.func @sum() -> i32 {
    %a = arith.constant 2 : i32
    %b = arith.constant 3 : i32
    %c = arith.addi %a, %b : i32
    return %c : i32
  }")
  before <- as.character(m)
  ops <- mlir_ops(m)
  uses <- mlir_uses(m)
  expect_identical(uses$consumer, c(5L, 5L, 6L))
  expect_identical(uses$operand, c(1L, 2L, 1L))
  expect_identical(uses$source, c(3L, 4L, 5L))
  expect_identical(ops$name[uses$source],
                   c("arith.constant", "arith.constant", "arith.addi"))
  expect_identical(uses$result, rep(1L, 3))
  expect_true(all(is.na(uses$block) & is.na(uses$argument)))
  expect_identical(as.character(m), before)
  expect_identical(mlir_uses(use_module(before)), uses)
})

test_that("repeated uses of the same argument survive module collection", {
  m <- use_module("module { module @inner {
    func.func @double(%x: i32) -> i32 {
      %y = arith.addi %x, %x : i32
      return %y : i32
    }
  }}")
  invisible(gc())
  uses <- mlir_uses(m)
  expect_identical(mlir_uses(m), uses)
  rm(m)
  invisible(gc())
  expect_identical(uses, data.frame(
    consumer = c(4L, 4L, 5L), operand = c(1L, 2L, 1L), source = c(3L, 3L, 4L),
    result = c(NA_integer_, NA_integer_, 1L), block = c(1L, 1L, NA_integer_),
    argument = c(1L, 1L, NA_integer_), value_id = c(1L, 1L, 2L)
  ))
})

test_that("result number is independent of operand position", {
  m <- use_module("func.func @pair(%a: i32, %b: i32) -> (i1, i32) {
    %sum, %overflow = arith.addui_extended %a, %b : i32, i1
    return %overflow, %sum : i1, i32
  }")
  uses <- mlir_uses(m)
  expect_identical(uses$argument, c(1L, 2L, NA_integer_, NA_integer_))
  expect_identical(uses$result, c(NA_integer_, NA_integer_, 2L, 1L),
                   info = "Incorrect SSA result number")
})

test_that("block numbers distinguish arguments and restart for each function", {
  m <- use_module("module {
    func.func @blocks(%x: i32) -> i32 {
      return %x : i32
    ^bb1(%y: i32):
      return %y : i32
    }
    func.func @id(%z: i32) -> i32 { return %z : i32 }
  }")
  uses <- mlir_uses(m)
  expect_identical(uses$source, c(2L, 2L, 5L))
  expect_identical(uses$value_id, 1:3)
  expect_identical(mlir_values(m)$block, c(1L, 2L, 1L))
  expect_identical(uses$block, c(1L, 2L, 1L))
  expect_identical(uses$argument, c(1L, 1L, 1L))
})

test_that("invalid and restored modules retain the public error contract", {
  x <- mlir_context()
  err <- mlir_try(mlir_uses(x))$error
  expect_s3_class(err, "mlir_error_handle")
  expect_identical(conditionCall(err), quote(mlir_uses(x)))
  expect_identical(err$reason, "invalid")
  restored <- unserialize(serialize(mlir_module(), NULL))
  expect_identical(mlir_try(mlir_uses(restored))$error$reason, "expired")
})

test_that("unused definitions leave gaps and repeated inputs keep their positions", {
  m <- use_module("func.func @second(%dead: i32, %x: i32) -> i32 {
    %unused = arith.constant 9 : i32
    %s = arith.addi %x, %x : i32
    return %s : i32
  }")
  expect_identical(mlir_uses(m), data.frame(
    consumer = c(4L, 4L, 5L), operand = c(1L, 2L, 1L), source = c(2L, 2L, 4L),
    result = c(NA_integer_, NA_integer_, 1L), block = c(1L, 1L, NA_integer_),
    argument = c(2L, 2L, NA_integer_), value_id = c(2L, 2L, 4L)
  ))
})
