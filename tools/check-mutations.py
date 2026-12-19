"""Run focused ownership mutations on disposable source copies."""

import os
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
PREFIX = Path(os.environ.get("MLIR_PREFIX", "/usr/lib/llvm-18"))


def mutate(path, original, replacement):
    text = path.read_text()
    if text.count(original) != 1:
        raise RuntimeError(f"Expected one mutation site in {path.name}: {original}")
    path.write_text(text.replace(original, replacement))


def check(command, expected=None):
    run = subprocess.run(command, capture_output=True, text=True)
    output = run.stdout + run.stderr
    if expected is None:
        if run.returncode:
            raise RuntimeError(f"Baseline failed\n{output}")
    elif run.returncode == 0:
        raise RuntimeError(f"Mutation survived: {expected}")
    elif run.returncode != 1 or expected not in output:
        raise RuntimeError(f"Unexpected failure\n{output}")
    else:
        print(f"Detected: {expected}", flush=True)


def native_test(work, expected=None):
    exe = work / "check-native"
    subprocess.run([
        "c++", "-std=c++17", "-DNDEBUG", "-Isrc", f"-I{PREFIX}/include",
        "tools/check-native.cpp", "src/module.cpp", f"-L{PREFIX}/lib",
        f"-Wl,-rpath,{PREFIX}/lib", "-lMLIRCAPIIR", "-lMLIR", "-lLLVM-18",
        "-o", exe,
    ], check=True)
    check([exe], expected)


def bridge_test(work, expected=None):
    lib = work / ("mutant" if expected else "baseline")
    lib.mkdir()
    subprocess.run(["R", "CMD", "INSTALL", "--preclean", "-l", lib, "."],
                   check=True)
    check(["Rscript", "--vanilla", "-e", """
        lib <- commandArgs(TRUE)[1]
        .libPaths(c(lib, .libPaths()))
        stopifnot(normalizePath(find.package("mlir")) ==
                  normalizePath(file.path(lib, "mlir")))
        testthat::test_dir("tests/testthat", filter = "context",
                           package = "mlir", load_package = "installed",
                           reporter = "summary", stop_on_failure = TRUE)
    """, lib], expected)


def main(work):
    source = work / "mlir"
    source.mkdir()
    for name in ("R", "src", "tests", "tools"):
        shutil.copytree(ROOT / name, source / name,
                        ignore=shutil.ignore_patterns("*.o", "*.so", "*.dll"))
    for name in ("DESCRIPTION", "NAMESPACE", "LICENSE"):
        shutil.copy2(ROOT / name, source)
    os.chdir(source)
    native_test(work)
    bridge_test(work)
    mutate(Path("src/bindings.cpp"), ": checked_context(context);",
           ": std::make_shared<Context>();")
    bridge_test(work, "Supplied context ignored")
    # The standalone build does not compile bindings.cpp.
    mutate(Path("src/module.cpp"), "module_ = mlirModuleCreateEmpty",
           "static auto retained = context_;\n  module_ = mlirModuleCreateEmpty")
    native_test(work, "Context retained after last module")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        main(Path(tmp).resolve())
