test_that("a module prints assembly and returns itself invisibly", {
  m <- mlir_module()
  expect_s3_class(m, "mlir_module")
  text <- as.character(m)
  expect_type(text, "character")
  expect_length(text, 1L)
  expect_identical(gsub("[[:space:]]", "", text), "module{}")
  output <- capture.output(result <- withVisible(print(m)))
  expect_identical(output, strsplit(text, "\n", fixed = TRUE)[[1]])
  expect_false(result$visible)
  expect_identical(result$value, m)
  expect_identical(mlir_empty_module(), text)
})

test_that("aliases keep a module alive and text survives collection", {
  m <- mlir_module()
  alias <- m
  rm(m)
  invisible(gc())
  text <- as.character(alias)
  rm(alias)
  invisible(gc())
  expect_identical(text, mlir_empty_module())
})

test_that("invalid and restored handles fail before dereferencing", {
  fake <- structure(list(), class = "mlir_module")
  expect_error(as.character(fake), "Invalid MLIR module")
  foreign <- methods::new("externalptr")
  class(foreign) <- "mlir_module"
  expect_error(as.character(foreign), "Invalid MLIR module")
  restored <- unserialize(serialize(mlir_module(), NULL))
  expect_error(as.character(restored), "no longer live")
})
