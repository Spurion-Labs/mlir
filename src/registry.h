#ifndef RMLIR_REGISTRY_H
#define RMLIR_REGISTRY_H

#include <memory>
#include <string>
#include <vector>

namespace mlir { class MLIRContext; class DialectRegistry; }

namespace rmlir {

class Registry {
 public:
  Registry();
  ~Registry();
  Registry(const Registry&) = delete;
  Registry& operator=(const Registry&) = delete;

  std::vector<std::string> insert(const std::vector<std::string>& names);
  void append_to(mlir::MLIRContext* context) const;

 private:
  std::unique_ptr<mlir::DialectRegistry> registry_;
};

} // namespace rmlir

#endif
