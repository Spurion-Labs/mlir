// Standalone ownership regression test. Compile without R or Rcpp.
#include "diagnostics.h"
#include "module.h"
#include <iostream>
#include <stdexcept>

void require(bool condition, const char* message) {
  if (!condition) throw std::runtime_error(message);
}

int main() try {
  using namespace rmlir;
  auto owner = std::make_shared<Context>();
  std::weak_ptr<Context> lifetime = owner;
  const MlirContext borrowed = owner->get();
  {
    Diagnostics outer, inner;
    DiagnosticScope capture(borrowed, outer);
    {
      DiagnosticScope nested(borrowed, inner);
      mlirEmitError(mlirLocationUnknownGet(borrowed), "nested");
    }
    mlirEmitError(mlirLocationUnknownGet(borrowed), "first");
    mlirEmitError(mlirLocationUnknownGet(borrowed), "second");
    require(inner.size() == 1 && inner[0].message == "nested", "Handler leaked");
    require(outer.size() == 2 && outer[0].message == "first" &&
            outer[1].message == "second", "Diagnostic order changed");
  }
  {
    Module first(owner);
    {
      Module second(owner);
      owner.reset();
      require(!lifetime.expired(), "Context released while a module is live");
      first.verify(borrowed);
      second.verify(borrowed);
      require(first.assembly() == second.assembly(), "Empty assemblies differ");
    }
    require(!lifetime.expired(), "Context released while a module is live");
    first.verify(borrowed);
    require(!first.assembly().empty(), "Missing module assembly");

    Context other;
    try {
      first.verify(other.get());
      return 1;
    } catch (const std::runtime_error&) {
      // A structurally valid module must still reject an unrelated context.
    }
  }
  require(lifetime.expired(), "Context retained after last module");

  try {
    Module invalid(nullptr);
    return 1;
  } catch (const std::invalid_argument&) {
    return 0;
  }
} catch (const std::exception& error) {
  std::cerr << error.what() << '\n';
  return 1;
}
