addition <- "module {
  func.func @add(%x: i32, %y: i32) -> i32 {
    %sum = arith.addi %x, %y : i32
    return %sum : i32
  }
}"

test_that("a registry supplies independent snapshots to multiple contexts", {
  reg <- mlir_registry()
  expect_s3_class(reg, "mlir_registry")
  before <- mlir_context(reg)
  result <- withVisible(mlir_register(reg, c("arith", "func")))
  expect_false(result$visible)
  expect_identical(result$value, reg)
  first <- mlir_context(reg)
  second <- mlir_context(registry = reg)
  rm(reg, result)
  invisible(gc())

  expect_error(mlir_parse(addition, before), class = "mlir_error_parse")
  expect_error(mlir_parse(addition), class = "mlir_error_parse")
  for (ctx in list(first, second)) {
    m <- mlir_parse(addition, ctx)
    expect_match(as.character(m), "arith.addi", fixed = TRUE)
    expect_true(cpp_module_belongs_to(m, ctx))
  }
})

test_that("registration is cumulative and repeated names are harmless", {
  reg <- mlir_registry()
  mlir_register(reg, character())
  mlir_register(reg, c("func", "func"))
  mlir_register(reg, "func")
  only_func <- mlir_context(reg)
  expect_s3_class(mlir_parse("func.func private @f()", only_func), "mlir_module")
  expect_error(mlir_parse(addition, only_func), class = "mlir_error_parse")
  mlir_register(reg, "arith")
  expect_s3_class(mlir_parse(addition, mlir_context(reg)), "mlir_module")
})

test_that("a rejected vector leaves every registration untouched", {
  reg <- mlir_registry()
  e <- mlir_try(mlir_register(reg, c("func", "bad", "other", "bad")))$error
  expect_s3_class(e, "mlir_error_dialect")
  expect_identical(e$dialects, c("bad", "other"))
  for (bad in list(NA_character_, "", " ", c("func", NA), NULL, 42)) {
    expect_error(mlir_register(reg, bad), class = "mlir_error_input")
  }
  expect_error(mlir_parse("func.func private @f()", mlir_context(reg)),
               class = "mlir_error_parse")
})

test_that("wrong and restored registry handles give structured errors", {
  restored <- unserialize(serialize(mlir_registry(), NULL))
  e <- mlir_try(mlir_context(restored))$error
  expect_s3_class(e, "mlir_error_registry")
  expect_s3_class(e, "mlir_error_handle")
  expect_identical(e$reason, "expired")
  expect_identical(e$argument, "registry")
  expect_error(mlir_register(restored, "func"), class = "mlir_error_registry")
  expect_error(mlir_context(mlir_context()), class = "mlir_error_registry")
  expect_error(mlir_register(NULL, "arith"), class = "mlir_error_registry")
})
