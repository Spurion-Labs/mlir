// Standalone ownership regression test. Compile without R or Rcpp.
#include "module.h"
#include <cassert>
#include <stdexcept>

int main() {
  using namespace rmlir;
  auto owner = std::make_shared<Context>();
  std::weak_ptr<Context> lifetime = owner;
  const MlirContext borrowed = owner->get();
  {
    Module first(owner);
    {
      Module second(owner);
      owner.reset();
      assert(!lifetime.expired());
      first.verify(borrowed);
      second.verify(borrowed);
      assert(first.assembly() == second.assembly());
    }
    assert(!lifetime.expired());
    first.verify(borrowed);
    assert(!first.assembly().empty());

    Context other;
    try {
      first.verify(other.get());
      return 1;
    } catch (const std::runtime_error&) {
      // A structurally valid module must still reject an unrelated context.
    }
  }
  assert(lifetime.expired());

  try {
    Module invalid(nullptr);
    return 1;
  } catch (const std::invalid_argument&) {
    return 0;
  }
}
