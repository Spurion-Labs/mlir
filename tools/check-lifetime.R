# Run in a fresh R process under Valgrind after installing this checkout.
library(mlir)

ctx <- mlir_context()
survivor <- mlir_module(ctx)
expected <- as.character(survivor)

for (i in seq_len(100)) {
  # Exercise both a long-lived shared context and a short-lived one.
  registry <- mlir_registry()
  mlir_register(registry, c("arith", "func"))
  registered <- mlir_context(registry)
  constant <- mlir_constant(i, registered)
  addition <- mlir_add(i, -i, registered)
  stopifnot(inherits(mlir_try(mlir_add(i, -i, ctx))$error, "mlir_error_dialect"))
  stopifnot(inherits(mlir_try(mlir_constant(i, ctx))$error, "mlir_error_dialect"))
  rm(registry)
  if (i %% 25 == 0) invisible(gc())
  fn <- mlir_parse("func.func @double(%x: i32) -> i32 {
    %y = arith.addi %x, %x : i32
    return %y : i32
  }", registered)
  types <- mlir_types(mlir_parse(
    "func.func @shape(%x: tensor<?xvector<4xf64>>) { return }", registered))
  attrs <- mlir_attributes(fn)
  values <- mlir_values(fn)
  uses <- mlir_uses(fn)
  snapshot <- mlir_ops(fn)
  copy <- mlir_clone(fn)
  rm(fn, registered)
  if (i %% 25 == 0) invisible(gc())
  stopifnot(identical(mlir_attributes(constant)$value, paste(i, ": i32")))
  rm(constant)
  if (i %% 25 == 0) invisible(gc())
  stopifnot(identical(mlir_uses(addition)$source, c(2L, 3L)))
  rm(addition)
  if (i %% 25 == 0) invisible(gc())
  stopifnot(identical(mlir_uses(copy), uses), identical(mlir_ops(copy), snapshot))
  rm(copy)
  stopifnot(identical(snapshot$name, c("builtin.module", "func.func",
                                        "arith.addi", "func.return")),
            identical(types$shape, list(NA_real_, 4, NULL)),
            identical(types$element_type, c("vector<4xf64>", "f64", NA)),
            identical(attrs$value[attrs$name == "sym_name"], '"double"'),
            identical(values$type, c("i32", "i32")),
            identical(uses$source, c(2L, 2L, 3L)))
  peer <- mlir_module(ctx)
  duplicate <- mlir_try(mlir_parse("module @outer { module @a {} module @a {} }", ctx))
  stopifnot(length(duplicate$error$notes) > 0L)
  rm(duplicate)
  failed <- tryCatch(mlir_parse("module {", ctx), mlir_error_parse = identity)
  stopifnot(inherits(failed, "mlir_error_parse"), identical(failed$line, 1L))
  parsed <- mlir_parse("module @ok {}", ctx)
  stopifnot(grepl("@ok", as.character(parsed), fixed = TRUE))
  rm(failed, parsed)
  temporary <- mlir_context()
  a <- mlir_module(temporary)
  b <- mlir_module(temporary)
  alias <- a
  rm(a, temporary)
  if (i %% 25 == 0) invisible(gc())

  stopifnot(
    identical(as.character(peer), expected),
    identical(as.character(alias), expected),
    identical(as.character(b), expected),
    identical(as.character(survivor), expected)
  )

  restored <- unserialize(serialize(peer, NULL))
  stopifnot(inherits(try(as.character(restored), silent = TRUE), "try-error"))
  rm(peer, alias, b, restored)
}

rm(ctx)
invisible(gc())
stopifnot(identical(as.character(survivor), expected))
rm(survivor)
invisible(gc())
