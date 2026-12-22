#include "module.h"
#include <mlir/CAPI/IR.h>

namespace rmlir {

// The wrapped clone belongs to this Module. Both modules retain the context.
Module::Module(const Module& source)
    : context_(source.context_), module_(wrap(unwrap(source.module_).clone())) {}

} // namespace rmlir
