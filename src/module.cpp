#include <Rcpp.h>
#include <mlir-c/IR.h>
#include <string>

namespace {
struct Module {
  MlirContext context = mlirContextCreate();
  MlirModule module = mlirModuleCreateEmpty(mlirLocationUnknownGet(context));

  Module() = default;
  Module(const Module&) = delete;
  Module& operator=(const Module&) = delete;
  ~Module() {
    mlirModuleDestroy(module);
    mlirContextDestroy(context);
  }
};

void append_text(MlirStringRef part, void* data) {
  static_cast<std::string*>(data)->append(part.data, part.length);
}
} // namespace

// [[Rcpp::export]]
std::string mlir_empty_module() {
  Module owner;
  MlirOperation op = mlirModuleGetOperation(owner.module);
  if (!mlirOperationVerify(op)) {
    Rcpp::stop("MLIR failed to verify the empty module.");
  }
  std::string result;
  mlirOperationPrint(op, append_text, &result);
  return result;
}
