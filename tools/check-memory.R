# Linux/glibc stress test. Never change memory limits in the caller's session.
args <- commandArgs(TRUE)
if (!length(args)) {
  script <- sub("^--file=", "", grep("^--file=", commandArgs(), value = TRUE))
  stopifnot(length(script) == 1L, nzchar(Sys.which("prlimit")))
  for (mode in c("vector", "native")) {
    status <- system2("prlimit", c("--core=0", "--as=2147483648", "--",
      shQuote(file.path(R.home("bin"), "Rscript")), "--vanilla", shQuote(script), mode),
      env = c("LC_ALL=C", "R_MAX_VSIZE=64M", "MALLOC_MMAP_THRESHOLD_=131072",
              "MALLOC_TRIM_THRESHOLD_=131072"))
    stopifnot(status == 0L)
  }
  quit(save = "no")
}

library(mlir)
mode <- match.arg(args[1], c("vector", "native"))
n <- 1000000L
reg <- mlir_registry()
mlir_register(reg, c("func", "arith"))
m <- mlir_parse(paste0("func.func @many(%x: i32) {\n",
                       strrep("arith.addi %x, %x : i32\n", n), "return\n}"),
                mlir_context(reg))

# Restrict only the disposable worker and leave the hard limit unchanged.
set_limit <- function(bytes) {
  stopifnot(system2("prlimit", c(paste0("--pid=", Sys.getpid()),
                               sprintf("--as=%.0f:", bytes))) == 0L)
}

exercise <- function() {
  if (mode == "vector") {
    # Leave room for some output columns, but never the full table.
    stopifnot(mem.maxVSize() == 64)
    ballast <- raw(54 * 1024^2 - gc()["Vcells", "used"] * 8)
  } else {
    invisible(mem.maxVSize(256))
    invisible(gc())
    size <- grep("^VmSize:", readLines("/proc/self/status"), value = TRUE)
    kib <- as.numeric(strsplit(size, "[[:space:]]+")[[1]][2])
    set_limit(kib * 1024 + 1024^2)
    on.exit(set_limit(2^31))
  }

  for (inspect in list(mlir_values, mlir_uses)) {
    for (i in 1:3) {
      err <- tryCatch(inspect(m), error = identity)
      stopifnot(inherits(err, "error"))
      if (mode == "vector") {
        stopifnot(grepl("vector memory exhausted", conditionMessage(err), fixed = TRUE))
      } else {
        stopifnot(inherits(err, "mlir_error_native"),
                  grepl("bad_alloc", conditionMessage(err), fixed = TRUE))
      }
    }
    message(mode, " (three failures): ", conditionMessage(err))
  }
}

exercise()
invisible(mem.maxVSize(256))
invisible(gc())
values <- mlir_values(m)
uses <- mlir_uses(m)
rm(m)
invisible(gc())
stopifnot(identical(dim(values), c(n + 1L, 5L)), all(values$type == "i32"),
          identical(values$source, 2L:(n + 2L)),
          identical(dim(uses), c(2L * n, 6L)), all(uses$source == 2L),
          all(uses$argument == 1L), identical(uses$operand, rep(1:2, n)))
message(mode, " recovery: ", nrow(values), " definitions, ", nrow(uses), " uses")
