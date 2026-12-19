test_that("an empty module includes its root", {
  expect_identical(mlir_ops(mlir_module()),
                   data.frame(name = "builtin.module", depth = 0L))
})

test_that("inspection visits parents before children and resumes at siblings", {
  reg <- mlir_registry()
  mlir_register(reg, c("func", "arith"))
  ctx <- mlir_context(reg)
  m <- mlir_parse("module {
    module @inner {
      func.func @two() -> i32 {
        %c = arith.constant 2 : i32
        return %c : i32
      }
    }
    func.func private @other()
  }", ctx)
  before <- as.character(m)
  copy <- mlir_parse(before, ctx)
  rm(ctx, reg)
  invisible(gc())
  ops <- mlir_ops(m)
  expect_identical(mlir_ops(m), ops)
  expect_identical(as.character(m), before)
  expect_identical(mlir_ops(copy), ops)
  rm(copy)
  rm(m)
  invisible(gc())
  expect_identical(ops$name, c("builtin.module", "builtin.module", "func.func",
                               "arith.constant", "func.return", "func.func"))
  expect_identical(ops$depth, c(0L, 1L, 2L, 3L, 3L, 1L),
                   info = "Incorrect operation depths")
})

test_that("inspection rejects invalid or expired handles", {
  x <- mlir_context()
  err <- mlir_try(mlir_ops(x))$error
  expect_s3_class(err, "mlir_error_handle")
  expect_identical(conditionCall(err), quote(mlir_ops(x)))
  expect_identical(err$reason, "invalid")
  restored <- unserialize(serialize(mlir_module(), NULL))
  expect_identical(mlir_try(mlir_ops(restored))$error$reason, "expired")
})

test_that("inspection preserves operation order and depth across blocks", {
  reg <- mlir_registry()
  mlir_register(reg, c("func", "arith"))
  m <- mlir_parse("func.func @blocks() {
    return
  ^bb1:
    %x = arith.constant 2 : i32
    %y = arith.addi %x, %x : i32
    return
  }", mlir_context(reg))

  ops <- mlir_ops(m)
  expect_identical(ops$name, c("builtin.module", "func.func", "func.return",
                               "arith.constant", "arith.addi", "func.return"),
                   info = "Incorrect operation order across blocks")
  expect_identical(ops$depth, c(0L, 1L, 2L, 2L, 2L, 2L))
})
