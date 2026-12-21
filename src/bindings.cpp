#include <Rcpp.h>
#include <cmath>
#include "diagnostics.h"
#include <climits>
#include "module.h"
#include "integer_columns.h"
#include "registry.h"

namespace {
using rmlir::Context;
using rmlir::Module;
using rmlir::Registry;
using rmlir::SharedContext;

SEXP registry_tag() {
  return Rf_install("mlir::Registry_v1");
}

Registry& checked_registry(SEXP handle) {
  if (TYPEOF(handle) != EXTPTRSXP || R_ExternalPtrTag(handle) != registry_tag()) {
    throw rmlir::Failure("registry", "Supply a live MLIR registry.", "invalid");
  }
  if (!R_ExternalPtrAddr(handle)) {
    throw rmlir::Failure("registry", "MLIR registry is no longer live.", "expired");
  }
  return *Rcpp::XPtr<Registry>(handle);
}

SEXP context_tag() {
  return Rf_install("mlir::Context_v1");
}

SharedContext checked_context(SEXP handle) {
  if (TYPEOF(handle) != EXTPTRSXP || R_ExternalPtrTag(handle) != context_tag()) {
    throw rmlir::Failure("context", "Invalid MLIR context. Supply an mlir_context or NULL.", "invalid");
  }
  if (!R_ExternalPtrAddr(handle)) {
    throw rmlir::Failure("context", "MLIR context is no longer live. Create a new context in this session.", "expired");
  }
  return *Rcpp::XPtr<SharedContext>(handle);
}

SEXP module_tag() {
  return Rf_install("mlir::Module_v2");
}

// Borrowed while the calling R frame keeps the handle reachable.
const Module& checked_module(SEXP handle) {
  if (TYPEOF(handle) != EXTPTRSXP || R_ExternalPtrTag(handle) != module_tag()) {
    throw rmlir::Failure("handle", "Invalid MLIR module handle.", "invalid");
  }
  if (!R_ExternalPtrAddr(handle)) {
    throw rmlir::Failure("handle", "MLIR module is no longer live. Create a new module in this session.", "expired");
  }
  return *Rcpp::XPtr<Module>(handle);
}

int coordinate(unsigned value) {
  return value && value <= INT_MAX ? static_cast<int>(value) : NA_INTEGER;
}

Rcpp::List records(const rmlir::Diagnostics& diagnostics) {
  Rcpp::List result(diagnostics.size());
  for (size_t i = 0; i < diagnostics.size(); ++i) {
    const auto& d = diagnostics[i];
    result[i] = Rcpp::List::create(
        Rcpp::_["message"] = d.message, Rcpp::_["severity"] = d.severity,
        Rcpp::_["location"] = d.location, Rcpp::_["line"] = coordinate(d.line),
        Rcpp::_["column"] = coordinate(d.column), Rcpp::_["notes"] = records(d.notes));
  }
  return result;
}

// Signal in R only after the native operation and its handlers have unwound.
template <typename Operation>
SEXP run_native(Operation operation) {
  rmlir::Diagnostics diagnostics;
  try {
    Rcpp::Shield<SEXP> value(operation(diagnostics));
    if (diagnostics.empty()) return value;
    auto result = Rcpp::List::create(Rcpp::_["value"] = static_cast<SEXP>(value),
                                     Rcpp::_["diagnostics"] = records(diagnostics));
    result.attr("class") = "mlir_native_result";
    return result;
  } catch (const rmlir::Failure& error) {
    auto result = Rcpp::List::create(
        Rcpp::_["kind"] = error.kind, Rcpp::_["message"] = error.what(),
        Rcpp::_["reason"] = error.reason, Rcpp::_["diagnostics"] = records(diagnostics));
    result.attr("class") = "mlir_native_failure";
    return result;
  }
}

template <typename... Args>
SEXP make_module(SEXP context, const Args&... args) {
  return run_native([&](rmlir::Diagnostics& diagnostics) -> SEXP {
    Rcpp::XPtr<Module> handle(static_cast<Module*>(nullptr), true, module_tag());
    const auto owner = Rf_isNull(context) ? std::make_shared<Context>()
                                         : checked_context(context);
    rmlir::DiagnosticScope capture(owner->get(), diagnostics);
    auto module = std::make_unique<Module>(owner, args...);
    module->verify(owner->get());
    // Transfer ownership only after verification succeeds.
    R_SetExternalPtrAddr(handle, module.release());
    return handle;
  });
}
} // namespace

// [[Rcpp::export(rng = false)]]
SEXP cpp_registry_create() {
  Rcpp::XPtr<Registry> handle(static_cast<Registry*>(nullptr), true, registry_tag());
  R_SetExternalPtrAddr(handle, new Registry());
  return handle;
}

// [[Rcpp::export(rng = false)]]
SEXP cpp_registry_register(SEXP registry, std::vector<std::string> names) {
  return run_native([&](rmlir::Diagnostics&) {
    return Rcpp::wrap(checked_registry(registry).insert(names));
  });
}

// [[Rcpp::export(rng = false)]]
SEXP cpp_context_create(SEXP registry) {
  return run_native([&](rmlir::Diagnostics&) -> SEXP {
    Rcpp::XPtr<SharedContext> handle(static_cast<SharedContext*>(nullptr),
                                    true, context_tag());
    auto owner = std::make_shared<Context>();
    if (!Rf_isNull(registry)) checked_registry(registry).append_to(owner->get());
    R_SetExternalPtrAddr(handle, new SharedContext(std::move(owner)));
    return handle;
  });
}

// [[Rcpp::export(rng = false)]]
SEXP cpp_module_create(SEXP context) {
  return make_module(context);
}

// [[Rcpp::export(rng = false)]]
SEXP cpp_module_parse(std::string source, SEXP context) {
  return make_module(context, source);
}

namespace {
int32_t checked_i32(double value) {
  if (!std::isfinite(value) || value != std::trunc(value) ||
      value < INT32_MIN || value > INT32_MAX) {
    Rcpp::stop("Expected an integer in the signed i32 range.");
  }
  return static_cast<int32_t>(value);
}
} // namespace

// [[Rcpp::export(rng = false)]]
SEXP cpp_module_constant(double value, SEXP context) {
  return make_module(context, checked_i32(value));
}

// [[Rcpp::export(rng = false)]]
SEXP cpp_module_add(double lhs, double rhs, SEXP context) {
  return make_module(context, checked_i32(lhs), checked_i32(rhs));
}

// [[Rcpp::export(rng = false)]]
SEXP cpp_module_clone(SEXP source) {
  return run_native([&](rmlir::Diagnostics& diagnostics) -> SEXP {
    Rcpp::XPtr<Module> handle(static_cast<Module*>(nullptr), true, module_tag());
    auto copy = checked_module(source).clone(diagnostics);
    R_SetExternalPtrAddr(handle, copy.release());
    return handle;
  });
}

// [[Rcpp::export(rng = false)]]
SEXP cpp_module_text(SEXP handle) {
  return run_native([&](rmlir::Diagnostics&) {
    return Rcpp::wrap(checked_module(handle).assembly());
  });
}

// Internal identity check. Compare against the original R context handle.
// [[Rcpp::export(rng = false)]]
bool cpp_module_belongs_to(SEXP module, SEXP context) {
  return checked_module(module).belongs_to(checked_context(context)->get());
}

// [[Rcpp::export(rng = false)]]
SEXP cpp_module_ops(SEXP handle) {
  return run_native([&](rmlir::Diagnostics&) {
    auto ops = checked_module(handle).operations();
    return Rcpp::List::create(Rcpp::_["name"] = ops.names,
                              Rcpp::_["depth"] = ops.depths);
  });
}

// [[Rcpp::export(rng = false)]]
SEXP cpp_module_uses(SEXP handle) {
  return run_native([&](rmlir::Diagnostics&) {
    const auto& module = checked_module(handle);
    rmlir::IntegerColumns<6> output({"consumer", "operand", "source", "result",
                                     "block", "argument"});
    module.visit_uses([&](size_t n) { output.allocate(n); },
                      [&](const rmlir::OperandUse& use) {
      output.append({use.consumer, use.operand, use.source,
                     use.result ? use.result : NA_INTEGER,
                     use.block ? use.block : NA_INTEGER,
                     use.argument ? use.argument : NA_INTEGER});
    });
    return output.finish();
  });
}

// [[Rcpp::export(rng = false)]]
SEXP cpp_module_values(SEXP handle) {
  return run_native([&](rmlir::Diagnostics&) {
    const auto& module = checked_module(handle);
    rmlir::IntegerColumns<5> output({"source", "result", "block", "argument", "type"});
    auto types = module.visit_values([&](size_t n) { output.allocate(n); },
                                     [&](const rmlir::Definition& def) {
      output.append({def.source, def.result ? def.result : NA_INTEGER,
                     def.block ? def.block : NA_INTEGER,
                     def.argument ? def.argument : NA_INTEGER, def.type_index});
    });
    return Rcpp::List::create(Rcpp::_["values"] = output.finish(),
                              Rcpp::_["types"] = types);
  });
}

// [[Rcpp::export(rng = false)]]
SEXP cpp_module_types(SEXP handle) {
  return run_native([&](rmlir::Diagnostics&) {
    const auto& module = checked_module(handle);
    Rcpp::List columns(5);
    columns.attr("names") = Rcpp::CharacterVector::create(
        "type", "kind", "bit_width", "shape", "element");
    const auto rows = module.types();
    const int n = static_cast<int>(rows.size());
    // Root each allocation immediately. Unwind the native snapshot if R
    // runs out of memory while copying strings or variable-length shapes.
    Rcpp::unwindProtect([&]() -> SEXP {
      auto allocate = [](SEXP list, int index, SEXPTYPE kind, R_xlen_t size) {
        SEXP value = PROTECT(Rf_allocVector(kind, size));
        SET_VECTOR_ELT(list, index, value);
        UNPROTECT(1);
        return value;
      };
      SEXP type = allocate(columns, 0, STRSXP, n);
      SEXP kind = allocate(columns, 1, STRSXP, n);
      SEXP width = allocate(columns, 2, INTSXP, n);
      SEXP shape = allocate(columns, 3, VECSXP, n);
      SEXP element = allocate(columns, 4, INTSXP, n);
      for (int i = 0; i < n; ++i) {
        const auto& row = rows[i];
        SET_STRING_ELT(type, i, Rf_mkChar(row.type.c_str()));
        SET_STRING_ELT(kind, i, Rf_mkChar(row.kind));
        INTEGER(width)[i] = row.bit_width ? row.bit_width : NA_INTEGER;
        INTEGER(element)[i] = row.element ? row.element : NA_INTEGER;
        if (!row.shape) continue;
        SEXP dims = allocate(shape, i, REALSXP, row.shape->size());
        for (size_t j = 0; j < row.shape->size(); ++j) {
          const auto& size = (*row.shape)[j];
          REAL(dims)[j] = size ? static_cast<double>(*size) : NA_REAL;
        }
      }
      return R_NilValue;
    });
    return columns;
  });
}

// [[Rcpp::export(rng = false)]]
SEXP cpp_module_attributes(SEXP handle) {
  return run_native([&](rmlir::Diagnostics&) {
    const auto& module = checked_module(handle);
    Rcpp::List columns(3);
    columns.attr("names") = Rcpp::CharacterVector::create("operation", "name", "value");
    const auto rows = module.attributes();
    if (rows.size() > R_XLEN_T_MAX) throw rmlir::Failure("native", "Too many attributes.");
    for (const auto& row : rows) {
      if (row.name.find('\0') != std::string::npos)
        throw rmlir::Failure("native", "R cannot represent an attribute name containing a zero byte.");
      if (row.name.size() > INT_MAX || row.value.size() > INT_MAX)
        throw rmlir::Failure("native", "Attribute text exceeds the R string length limit.");
    }
    const R_xlen_t n = rows.size();
    // Keep each column reachable and release the snapshot on R allocation errors.
    Rcpp::unwindProtect([&]() -> SEXP {
      SEXP operation = PROTECT(Rf_allocVector(INTSXP, n));
      SEXP name = PROTECT(Rf_allocVector(STRSXP, n));
      SEXP value = PROTECT(Rf_allocVector(STRSXP, n));
      SET_VECTOR_ELT(columns, 0, operation);
      SET_VECTOR_ELT(columns, 1, name);
      SET_VECTOR_ELT(columns, 2, value);
      for (R_xlen_t i = 0; i < n; ++i) {
        INTEGER(operation)[i] = rows[i].operation;
        SET_STRING_ELT(name, i, Rf_mkCharCE(rows[i].name.c_str(), CE_UTF8));
        SET_STRING_ELT(value, i, Rf_mkCharCE(rows[i].value.c_str(), CE_UTF8));
      }
      UNPROTECT(3);
      return R_NilValue;
    });
    return columns;
  });
}
