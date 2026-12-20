# Linux. Run with the two library directories described in tools/inspection.md.
args <- commandArgs(TRUE)

memory_kib <- function(field) {
  lines <- readLines("/proc/self/status")
  as.numeric(strsplit(grep(paste0("^", field, ":"), lines, value = TRUE),
                      "[[:space:]]+")[[1]][2])
}

measure <- function(lib, n, output) {
  library(mlir, lib.loc = lib)
  inspect <- if ("mlir_uses" %in% getNamespaceExports("mlir")) mlir_uses else mlir_values
  reg <- mlir_registry()
  mlir_register(reg, c("func", "arith"))
  source <- paste0("func.func @many(%x: i32) {\n",
                   strrep("arith.addi %x, %x : i32\n", n / 2), "return\n}")
  m <- mlir_parse(source, mlir_context(reg))
  rm(source)
  invisible(inspect(mlir_module()))
  invisible(gc())
  # Discard the parser's peak. Resident pages retained by malloc still count.
  writeLines("5", "/proc/self/clear_refs")
  start <- memory_kib("VmRSS")
  begin <- proc.time()[["elapsed"]]
  uses <- inspect(m)
  elapsed <- proc.time()[["elapsed"]] - begin
  peak <- memory_kib("VmHWM")
  stopifnot(nrow(uses) == n)
  saveRDS(uses, output, compress = FALSE)
  cat(n, elapsed * 1000, start, peak, "\n")
}

if (length(args) == 3L) {
  measure(args[1], as.integer(args[2]), args[3])
} else {
  stopifnot(length(args) == 2L)
  script <- sub("^--file=", "", grep("^--file=", commandArgs(), value = TRUE))
  files <- c(tempfile(), tempfile())
  results <- list()
  for (n in c(1000L, 10000L, 100000L, 1000000L)) {
    for (trial in 1:5) {
      for (i in if (trial %% 2) 1:2 else 2:1) {
        line <- system2(file.path(R.home("bin"), "Rscript"),
                        shQuote(c("--vanilla", script, args[i], n, files[i])),
                        stdout = TRUE)
        stopifnot(is.null(attr(line, "status")))
        row <- read.table(text = line, col.names = c("uses", "ms", "start_KiB", "peak_KiB"))
        results[[length(results) + 1L]] <- data.frame(build = c("old", "new")[i], trial, row)
      }
      stopifnot(identical(readRDS(files[1]), readRDS(files[2])))
    }
  }
  unlink(files)
  runs <- do.call(rbind, results)
  print(runs, row.names = FALSE)
  print(aggregate(cbind(ms, start_KiB, peak_KiB) ~ uses + build, runs, median))
}
