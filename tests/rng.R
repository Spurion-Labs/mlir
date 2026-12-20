# Run in a separate R process so the test framework cannot initialize the RNG.
library(mlir)

exercise_module <- function() {
  m <- mlir_module()
  reg <- mlir_registry()
  mlir_register(reg, c("arith", "func"))
  invisible(mlir_context(reg))
  invisible(mlir_parse("module @rng {}"))
  invisible(mlir_module(mlir_context()))
  invisible(as.character(m))
  invisible(mlir_ops(m))
  invisible(mlir_uses(m))
  invisible(mlir_values(m))
  invisible(capture.output(print(m)))
}

if (exists(".Random.seed", envir = .GlobalEnv, inherits = FALSE)) {
  rm(.Random.seed, envir = .GlobalEnv)
}
exercise_module()
stopifnot(!exists(".Random.seed", envir = .GlobalEnv, inherits = FALSE))

set.seed(42)
before <- .Random.seed
exercise_module()
stopifnot(identical(before, .Random.seed))
