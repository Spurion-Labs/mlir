# Run in a fresh R process under Valgrind after installing this checkout.
library(mlir)
ctx <- mlir_context()
survivor <- mlir_module(ctx)
expected <- as.character(survivor)
for (i in seq_len(100)) {
  x <- mlir_module(ctx)
  y <- x
  rm(x)
  if (i %% 25 == 0) invisible(gc())
  stopifnot(identical(as.character(y), expected),
            identical(as.character(survivor), expected))
  z <- unserialize(serialize(y, NULL))
  stopifnot(inherits(try(as.character(z), silent = TRUE), "try-error"))
  rm(y, z)
}
rm(ctx)
invisible(gc())
invisible(gc())
stopifnot(identical(as.character(survivor), expected))
rm(survivor)
invisible(gc())
