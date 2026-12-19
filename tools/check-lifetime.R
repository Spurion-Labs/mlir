# Run in a fresh R process under Valgrind after installing this checkout.
library(mlir)
survivor <- mlir_module()
expected <- as.character(survivor)
for (i in seq_len(100)) {
  x <- mlir_module()
  y <- x
  rm(x)
  if (i %% 25 == 0) invisible(gc())
  stopifnot(identical(as.character(y), expected),
            identical(as.character(survivor), expected))
  z <- unserialize(serialize(y, NULL))
  stopifnot(inherits(try(as.character(z), silent = TRUE), "try-error"))
  rm(y, z)
}
invisible(gc())
invisible(gc())
stopifnot(identical(as.character(survivor), expected))
rm(survivor)
invisible(gc())
