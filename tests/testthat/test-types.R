test_that("empty type tables and invalid modules follow the inspection API", {
  empty <- data.frame(type = character(), kind = character(), bit_width = integer())
  empty$shape <- list()
  empty$element_type <- character()
  expect_identical(mlir_types(mlir_module()), empty)
  x <- mlir_context()
  err <- mlir_try(mlir_types(x))$error
  expect_s3_class(err, "mlir_error_handle")
  expect_identical(conditionCall(err), quote(mlir_types(x)))
  restored <- unserialize(serialize(mlir_module(), NULL))
  expect_identical(mlir_try(mlir_types(restored))$error$reason, "expired")
})

test_that("element chains share rows and join to arguments and results", {
  reg <- mlir_registry()
  mlir_register(reg, c("func", "arith"))
  m <- mlir_parse("func.func @f(%a: tensor<2x3xf64>, %b: tensor<2x3xf64>,
                        %c: tensor<?xvector<4xf64>>, %d: complex<f64>) {
    %x = arith.constant 1 : i32
    return
  }", mlir_context(reg))
  types <- mlir_types(m)
  expect_identical(mlir_types(m), types)
  values <- mlir_values(m)
  rm(m, reg)
  invisible(gc())
  expect_identical(types$type, c("tensor<2x3xf64>", "f64",
    "tensor<?xvector<4xf64>>", "vector<4xf64>", "complex<f64>", "i32"))
  expect_identical(types$kind, c("tensor", "float", "tensor", "vector", "complex", "integer"))
  expect_identical(types$bit_width, c(NA, 64L, NA, NA, NA, 32L))
  expect_identical(types$shape, list(c(2, 3), NULL, NA_real_, 4, NULL, NULL))
  expect_identical(types$element_type, c("f64", NA, "vector<4xf64>", "f64", "f64", NA))
  expect_identical(match(values$type, types$type), c(1L, 1L, 3L, 5L, 6L))
})

test_that("dimensions distinguish rank zero, unknown rank and dynamic extents", {
  reg <- mlir_registry()
  mlir_register(reg, "func")
  ctx <- mlir_context(reg)
  m <- mlir_parse("func.func @f(%a: tensor<i8>, %b: tensor<*xi8>,
    %c: memref<?x0xi8>, %d: vector<[4]xi8>, %e: tensor<4294967296xi8>) {
    return
  }", ctx)
  types <- mlir_types(m)
  expect_identical(types$shape, list(numeric(), NULL, NULL, c(NA, 0), NA_real_, 2^32))
  expect_identical(types$kind, c("tensor", "integer", "tensor", "memref", "vector", "tensor"))
  huge <- mlir_parse("func.func @g(%a: tensor<9007199254740993xi8>) { return }", ctx)
  expect_error(mlir_types(huge), class = "mlir_error_native")
  expect_identical(mlir_types(m), types)
})

test_that("scalar widths include extended floats and leave index unspecified", {
  reg <- mlir_registry()
  mlir_register(reg, "func")
  m <- mlir_parse("func.func @f(%a: index, %b: i7, %c: bf16, %d: f32,
    %e: f80, %f: f128) { return }", mlir_context(reg))
  types <- mlir_types(m)
  expect_identical(types$kind, c("index", "integer", rep("float", 4)))
  expect_identical(types$bit_width, c(NA, 7L, 16L, 32L, 80L, 128L))
})
