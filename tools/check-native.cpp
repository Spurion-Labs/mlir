#include <mlir-c/Diagnostics.h>
// Standalone ownership regression test. Compile without R or Rcpp.
#include "diagnostics.h"
#include "module.h"
#include "registry.h"
#include <iostream>
#include <stdexcept>

void require(bool condition, const char* message) {
  if (!condition) throw std::runtime_error(message);
}

void check_registry() {
  using namespace rmlir;
  auto first = std::make_shared<Context>();
  Context second;
  const auto registered = mlirContextGetNumRegisteredDialects(first->get());
  const auto loaded = mlirContextGetNumLoadedDialects(first->get());
  {
    Registry registry;
    require(!registry.insert({"func", "unknown"}).empty(), "Unknown name accepted");
    registry.append_to(first->get());
    require(mlirContextGetNumRegisteredDialects(first->get()) == registered,
            "Partially registered invalid batch");
    require(registry.insert({"func", "arith"}).empty(), "Registration failed");
    registry.append_to(first->get());
    registry.append_to(second.get());
  }
  require(mlirContextGetNumRegisteredDialects(first->get()) == registered + 2,
          "Registrations lost");
  require(mlirContextGetNumLoadedDialects(first->get()) == loaded,
          "Registration loaded a dialect prematurely");
  Module parsed(first, "func.func private @f()");
  parsed.verify(first->get());
  require(mlirContextGetNumLoadedDialects(first->get()) > loaded,
          "Parser did not load func");
  require(mlirContextGetNumLoadedDialects(second.get()) == loaded,
          "Loading leaked into another context");
}

void check_attributes() {
  using namespace rmlir;
  std::vector<Attribute> rows;
  {
    auto owner = std::make_shared<Context>();
    Registry registry;
    registry.insert({"func", "arith"});
    registry.append_to(owner->get());
    Module m(owner, "func.func @big() -> i64 { "
             "%c = arith.constant -9007199254740993 : i64 return %c : i64 }");
    m.verify(owner->get());
    rows = m.attributes();
  }
  require(rows.size() == 3 && rows.back().operation == 3 &&
          rows.back().name == "value" && rows.back().value == "-9007199254740993 : i64",
          "Constant attribute lost after context destruction");
}

namespace rmlir {
void check_clone_independence() {
  auto owner = std::make_shared<Context>();
  Registry registry;
  registry.insert({"arith"});
  registry.append_to(owner->get());
  Diagnostics diagnostics;
  Module original(owner, 42, 8);
  const auto before = original.assembly();
  auto copy = original.clone(diagnostics);
  require(copy->assembly() == before, "Clone differs before mutation");

  // Change only the first constant in the copy, turning 42 + 8 into 8 + 8.
  auto lhs = mlirBlockGetFirstOperation(mlirModuleGetBody(copy->module_));
  require(!mlirOperationIsNull(lhs), "Missing first constant");
  auto rhs = mlirOperationGetNextInBlock(lhs);
  require(!mlirOperationIsNull(rhs), "Missing second constant");
  auto name = mlirStringRefCreateFromCString("value");
  auto eight = mlirOperationGetAttributeByName(rhs, name);
  require(!mlirAttributeIsNull(eight), "Missing second constant value");
  mlirOperationSetAttributeByName(lhs, name, eight);

  copy->verify(owner->get());
  original.verify(owner->get());
  require(original.assembly() == before, "Editing the clone changed the original");
  Module expected(owner, 8, 8);
  require(copy->assembly() == expected.assembly(), "Clone did not change to 8 + 8");
}
} // namespace rmlir

void check_clone() {
  using namespace rmlir;
  auto owner = std::make_shared<Context>();
  std::weak_ptr<Context> lifetime = owner;
  Registry registry;
  registry.insert({"arith"});
  registry.append_to(owner->get());
  Diagnostics diagnostics;
  std::unique_ptr<Module> copy;
  std::string expected;
  {
    Module original(owner, 42, 8);
    expected = original.assembly();
    copy = original.clone(diagnostics);
    require(copy->belongs_to(owner->get()), "Clone changed context");
    owner.reset();
  }
  require(!lifetime.expired(), "Clone lost its context");
  copy->verify(lifetime.lock()->get());
  require(copy->assembly() == expected, "Clone lost operations");
  copy.reset();
  require(lifetime.expired(), "Context retained after clone destruction");
}

int main() try {
  rmlir::check_clone_independence();
  check_clone();
  check_attributes();
  check_registry();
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
