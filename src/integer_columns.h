#ifndef RMLIR_INTEGER_COLUMNS_H
#define RMLIR_INTEGER_COLUMNS_H

#include <Rcpp.h>
#include "diagnostics.h"
#include <array>

namespace rmlir {

// The list roots every column during allocation. The producer calls allocate
// once, then appends complete rows synchronously without calling R.
template <size_t N>
class IntegerColumns {
 public:
  explicit IntegerColumns(const std::array<const char*, N>& names) : columns_(N) {
    columns_.attr("names") = Rcpp::wrap(names.begin(), names.end());
  }

  void allocate(size_t n) {
    if (allocated_ || n > R_XLEN_T_MAX) throw Failure("native", "Invalid table size.");
    // Convert R allocation errors to unwinding so native indexes are released.
    Rcpp::unwindProtect([&]() -> SEXP {
      for (size_t j = 0; j < N; ++j) {
        SEXP column = PROTECT(Rf_allocVector(INTSXP, n));
        SET_VECTOR_ELT(columns_, j, column);
        data_[j] = INTEGER(column);
        UNPROTECT(1);
      }
      return R_NilValue;
    });
    size_ = n;
    allocated_ = true;
  }

  void append(const std::array<int, N>& row) {
    if (next_ >= size_) throw Failure("native", "Too many rows for table.");
    for (size_t j = 0; j < N; ++j) data_[j][next_] = row[j];
    ++next_;
  }

  Rcpp::List finish() const {
    if (!allocated_ || next_ != size_) throw Failure("native", "Incomplete table.");
    return columns_;
  }

 private:
  Rcpp::List columns_;
  std::array<int*, N> data_{};
  size_t size_ = 0, next_ = 0;
  bool allocated_ = false;
};

} // namespace rmlir
#endif
