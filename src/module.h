#ifndef RMLIR_MODULE_H
#define RMLIR_MODULE_H

#include "context.h"
#include <stdexcept>
#include <string>

namespace rmlir {

class ParseError : public std::runtime_error {
 public:
  ParseError(const std::string& message, unsigned line, unsigned column)
      : std::runtime_error(message), line(line), column(column) {}
  const unsigned line;
  const unsigned column;
};

class Module {
 public:
  explicit Module(const SharedContext& owner);
  Module(const SharedContext& owner, const std::string& source);
  Module(const Module&) = delete;
  Module& operator=(const Module&) = delete;
  ~Module();

  bool belongs_to(MlirContext requested) const;
  void verify(MlirContext requested) const;
  std::string assembly() const;

 private:
  // Keep the context alive through destruction of the module.
  SharedContext context_;
  MlirModule module_;
};

} // namespace rmlir

#endif
