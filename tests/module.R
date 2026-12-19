library(mlir)
for (i in seq_len(10)) {
  assembly <- as.character(mlir_module())
  stopifnot(is.character(assembly), length(assembly) == 1L,
            identical(gsub("[[:space:]]", "", assembly), "module{}"))
}
