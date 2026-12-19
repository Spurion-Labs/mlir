#include <Rcpp.h>
#include "module.h"

namespace {
using rmlir::Context;
using rmlir::Module;
using rmlir::SharedContext;

SEXP context_tag() {
  return Rf_install("mlir::Context_v1");
}

SharedContext checked_context(SEXP handle) {
  if (TYPEOF(handle) != EXTPTRSXP || R_ExternalPtrTag(handle) != context_tag()) {
    Rcpp::stop("Invalid MLIR context. Supply an mlir_context or NULL.");
  }
  if (!R_ExternalPtrAddr(handle)) {
    Rcpp::stop("MLIR context is no longer live. Create a new context in this session.");
  }
  return *Rcpp::XPtr<SharedContext>(handle);
}

SEXP module_tag() {
  return Rf_install("mlir::Module_v2");
}

// Borrowed while the calling R frame keeps the handle reachable.
const Module& checked_module(SEXP handle) {
  if (TYPEOF(handle) != EXTPTRSXP || R_ExternalPtrTag(handle) != module_tag()) {
    Rcpp::stop("Invalid MLIR module handle.");
  }
  if (!R_ExternalPtrAddr(handle)) {
    Rcpp::stop("MLIR module is no longer live. Create a new module in this session.");
  }
  return *Rcpp::XPtr<Module>(handle);
}

SEXP make_module(SEXP context, const std::string* source) {
  // Register the finalizer before allocating the native owner.
  Rcpp::XPtr<Module> handle(static_cast<Module*>(nullptr), true, module_tag());
  const auto owner = Rf_isNull(context) ? std::make_shared<Context>()
                                        : checked_context(context);
  R_SetExternalPtrAddr(handle, source ? new Module(owner, *source)
                                     : new Module(owner));
  handle->verify(owner->get());
  return handle;
}
} // namespace

// [[Rcpp::export(rng = false)]]
SEXP cpp_context_create() {
  Rcpp::XPtr<SharedContext> handle(static_cast<SharedContext*>(nullptr),
                                  true, context_tag());
  R_SetExternalPtrAddr(handle, new SharedContext(std::make_shared<Context>()));
  return handle;
}

// [[Rcpp::export(rng = false)]]
SEXP cpp_module_create(SEXP context) {
  return make_module(context, nullptr);
}

// [[Rcpp::export(rng = false)]]
SEXP cpp_module_parse(std::string source, SEXP context) {
  try {
    return make_module(context, &source);
  } catch (const rmlir::ParseError& error) {
    // Return diagnostic data after the native parser has unwound.
    return Rcpp::List::create(
        Rcpp::_["diagnostic"] = error.what(),
        Rcpp::_["line"] = error.line ? static_cast<int>(error.line) : NA_INTEGER,
        Rcpp::_["column"] = error.column ? static_cast<int>(error.column) : NA_INTEGER);
  }
}

// [[Rcpp::export(rng = false)]]
std::string cpp_module_text(SEXP handle) {
  return checked_module(handle).assembly();
}

// Internal identity check. Compare against the original R context handle.
// [[Rcpp::export(rng = false)]]
bool cpp_module_belongs_to(SEXP module, SEXP context) {
  return checked_module(module).belongs_to(checked_context(context)->get());
}
