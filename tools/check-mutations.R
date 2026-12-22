# Run from the repository root. Only disposable source copies are modified.
run <- function(command, args = character(), expected = NULL) {
  output <- suppressWarnings(system2(command, shQuote(args),
                                    stdout = TRUE, stderr = TRUE))
  status <- attr(output, "status")
  if (is.null(status)) {
    if (!is.null(expected)) stop("Mutation survived: ", expected)
    return(invisible(NULL))
  }
  if (is.null(expected) || status != 1L ||
      !any(grepl(expected, output, fixed = TRUE))) {
    stop("Unexpected failure running ", command, "\n",
         paste(output, collapse = "\n"), call. = FALSE)
  }
  message("Detected: ", expected)
}

mutate <- function(path, original, replacement) {
  lines <- readLines(path)
  hits <- gregexpr(original, lines, fixed = TRUE)
  if (sum(unlist(hits) > 0L) != 1L) {
    stop("Expected exactly one mutation site in ", path, ": ", original)
  }
  writeLines(sub(original, replacement, lines, fixed = TRUE), path)
}

native_test <- function(expected = NULL) {
  prefix <- Sys.getenv("MLIR_PREFIX", "/usr/lib/llvm-18")
  lib <- file.path(prefix, "lib")
  run("c++", c("-std=c++17", "-DNDEBUG", "-Isrc", paste0("-I", prefix, "/include"),
               "tools/check-native.cpp", "src/module.cpp", "src/inspection.cpp", "src/builders.cpp", "src/diagnostics.cpp",
               "src/registry.cpp", paste0("-L", lib),
               paste0("-Wl,-rpath,", lib), "-lMLIR", "-lLLVM-18",
               "-o", "check-native"))
  run("./check-native", expected = expected)
}

bridge_test <- function(expected = NULL, filter = "context|conditions|ops|uses|values") {
  lib <- tempfile("library-")
  stopifnot(dir.create(lib))
  run(file.path(R.home("bin"), "R"),
      c("CMD", "INSTALL", "--preclean", "-l", lib, "."))
  # Each build needs a fresh process so a previously loaded DLL cannot mask a defect.
  run(file.path(R.home("bin"), "Rscript"), c("--vanilla", "-e", '
    lib <- commandArgs(TRUE)[1]
    .libPaths(c(lib, .libPaths()))
    stopifnot(normalizePath(find.package("mlir")) ==
              normalizePath(file.path(lib, "mlir")))
    testthat::test_dir("tests/testthat", filter = commandArgs(TRUE)[2],
                       package = "mlir", load_package = "installed",
                       reporter = "summary", stop_on_failure = TRUE)
  ', lib, filter), expected)
}

main <- function() {
  root <- getwd()
  work <- tempfile("mlir-mutations-")
  stopifnot(dir.create(work))
  on.exit({
    setwd(root)
    unlink(work, recursive = TRUE)
  })

  files <- c("DESCRIPTION", "NAMESPACE", "LICENSE", "R", "src", "tests", "tools")
  stopifnot(all(file.copy(files, work, recursive = TRUE)))
  setwd(work)

  native_test()
  bridge_test()
  message("Both baselines passed.")

  mutate("src/bindings.cpp", ": checked_context(context);",
         ": std::make_shared<Context>();")
  bridge_test("Supplied context ignored")
  stopifnot(file.copy(file.path(root, "src/bindings.cpp"), "src/bindings.cpp",
                      overwrite = TRUE))

  mutate("src/diagnostics.cpp", "result.notes.push_back(copy_diagnostic(note));", "(void)note;")
  bridge_test("Missing original definition", "conditions")
  stopifnot(file.copy(file.path(root, "src/diagnostics.cpp"), "src/diagnostics.cpp",
                      overwrite = TRUE))

  mutate("src/registry.cpp", "if (unknown.empty())", "if (true)")
  native_test("Partially registered invalid batch")
  stopifnot(file.copy(file.path(root, "src/registry.cpp"), "src/registry.cpp",
                      overwrite = TRUE))

  mutate("src/inspection.cpp", "std::reverse(pending.begin() + start, pending.end());", "")
  bridge_test("Incorrect operation order across blocks", "ops")
  stopifnot(file.copy(file.path(root, "src/inspection.cpp"), "src/inspection.cpp",
                      overwrite = TRUE))

  mutate("src/inspection.cpp", "position(result.getResultNumber())", "1")
  bridge_test("Incorrect SSA result number", "uses")
  stopifnot(file.copy(file.path(root, "src/inspection.cpp"), "src/inspection.cpp",
                      overwrite = TRUE))

  mutate("src/inspection.cpp", "op->getResult(i), position(i)", "op->getResult(i), 1")
  bridge_test("Incorrect definition join", "values")
  stopifnot(file.copy(file.path(root, "src/inspection.cpp"), "src/inspection.cpp",
                      overwrite = TRUE))

  # Force both count mismatches. Reject them before writing past the end
  # or returning an incompletely initialized R vector.
  for (delta in c(-1L, 1L)) {
    mutate("src/inspection.cpp", "allocate(count);",
           if (delta < 0) "allocate(count ? count - 1 : 0);" else "allocate(count + 1);")
    bridge_test(if (delta < 0) "Too many rows for table." else "Incomplete table.", "uses")
    stopifnot(file.copy(file.path(root, "src/inspection.cpp"), "src/inspection.cpp",
                        overwrite = TRUE))
  }

  # Check lifetime independently with assertions disabled.
  mutate("src/module.cpp", "module_.reset(mlir::ModuleOp::create",
         "static std::vector<SharedContext> retained; retained.push_back(context_);\n  module_.reset(mlir::ModuleOp::create")
  native_test("Context retained after clone destruction")
}

main()
