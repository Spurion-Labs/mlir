# Inspect an MLIR program in R

Start with a familiar R function.

```r
add <- function(x, y) x + y
add(2L, 3L)
# [1] 5
```

Now suppose someone accidentally writes `x + x`. A test with two equal
inputs would still pass. **Can you tell whether the addition uses both
arguments without running it?**

Compilers use an *intermediate representation* (IR) to describe a program
in a form they can analyze and transform. MLIR (Multi-Level Intermediate
Representation) is a framework for building these representations.
The `mlir` package turns the structure of an MLIR program into ordinary
R data frames you can filter, count and join.

This guide uses a handwritten MLIR example. The package does not translate
R code into MLIR. Follow the [installation instructions](https://github.com/Spurion-Labs/mlir#install-on-ubuntu-2404)
before running the examples.

## Trace an addition

Let's write the addition from the opening example in MLIR. We'll keep
it simple and use two individual integers. R's `+` also works on vectors.

Read the code from the inside out. `arith.addi` adds `%x` and `%y` and
names the result `%sum`. The next line returns it. The function `@add`
sits inside a module, a container for the program.

### Read the function into R

Parsing turns text into a structure you can inspect. A *context* keeps
track of the kinds of operations the parser understands.

A dialect groups related operations. The default context supports
built-in operations such as `module`. Register `func` for the function
and its return, and `arith` for the addition. Here `i32` means a 32-bit integer.

```r
library(mlir)
registry <- mlir_registry()
mlir_register(registry, c("arith", "func"))
ctx <- mlir_context(registry)

source <- "module {
  func.func @add(%x: i32, %y: i32) -> i32 {
    %sum = arith.addi %x, %y : i32
    return %sum : i32
  }
}"
m <- mlir_parse(source, context = ctx)
print(m)
```

`mlir_parse()` checks the function as it reads it. Each new context
copies the current registrations and loads dialects on demand.
Changes to the registry affect only contexts created afterward.

When you print the module, MLIR may rename `%x`, `%y` and `%sum` to
`%arg0`, `%arg1` and `%0`. The connections between operations stay the same.

### Read the operation table

`mlir_ops()` lists each operation before its children. The row number
identifies the operation. The depth counts how many operations enclose it.

```r
ops <- mlir_ops(m)
ops
#             name depth
# 1 builtin.module     0
# 2      func.func     1
# 3     arith.addi     2
# 4    func.return     2
```

Rows 3 and 4 are both inside the function. To see how they are connected,
follow the value `%sum` from the addition to the return.

### Follow the inputs

Each row of `mlir_uses()` describes one input (operand). Look up both
`consumer` and `source` in the operation table for the same module.

```r
uses <- mlir_uses(m)
uses
#   consumer operand source result block argument
# 1        3       1      2     NA     1        1
# 2        3       2      2     NA     1        2
# 3        4       1      3      1    NA       NA
```

Read the last row first. The return (operation 4) takes its first input
from result 1 of operation 3. You can look up that producer by name in R.

```r
returned <- uses[uses$consumer == 4L, ]
ops$name[returned$source]
# [1] "arith.addi"
```

The first two rows trace the addition back to `%x` and `%y`. These are
arguments 1 and 2 of the function's entry block, so `source` points to the
function (operation 2) and `result` is `NA`. An input used twice gets two
rows. Unused values get none.

### Try a change

What happens if the function adds `%x` to itself? Change just the inputs
of the addition, parse the new text and count how often each argument
appears. Use `tabulate()` with two bins so an unused argument shows up
as zero. It ignores the `NA` for the return.

```r
twice <- sub("addi %x, %y", "addi %x, %x", source, fixed = TRUE)
m2 <- mlir_parse(twice, context = ctx)
tabulate(uses$argument, nbins = 2)
# [1] 1 1
tabulate(mlir_uses(m2)$argument, nbins = 2)
# [1] 2 0
```

The function still declares two arguments. The first now supplies both
inputs to the addition, and the second goes unused. The operation names
alone wouldn't tell you that.

## Join definitions to uses

In static single assignment (SSA) form, each value has one definition
and zero or more uses. Join tables from the same unchanged module.

| Function | One row per | Key |
| --- | --- | --- |
| `mlir_ops()` | Operation | Original row number |
| `mlir_values()` | Operation result or block argument | `source`, `result`, `block`, `argument` |
| `mlir_uses()` | Input to an operation | `consumer` and `operand` |
| `mlir_attributes()` | Named attribute | `operation` and `name` |
| `mlir_types()` | Distinct type | `type` |

`consumer` identifies the operation that reads a value. For an operation
result, `source` identifies the producer. For a block argument, it identifies
the operation that owns the block. Both refer to original `mlir_ops()` rows.

Use `m2` from [Try a change](#try-a-change), where the addition reads `%x` twice.
The two arguments and the sum are three distinct definitions, even though
all three have the same type. The `type` column contains MLIR text. For
example, `i32` describes a 32-bit integer.

```r
ops <- mlir_ops(m2)
values <- mlir_values(m2)
uses <- mlir_uses(m2)
values
#   source result block argument type
# 1      2     NA     1        1  i32
# 2      2     NA     1        2  i32
# 3      3      1    NA       NA  i32
```

Which values go unused? Start with the definitions and use base R's
`merge()` with `all.x = TRUE` to keep every definition. Join on all four
columns. An operation result uses `source` and `result`. A block argument
uses `source`, `block` and `argument`. Base R matches the corresponding
`NA` entries in the remaining fields.

```r
key <- c("source", "result", "block", "argument")
joined <- merge(values, uses, by = key, all.x = TRUE)
joined$operation <- ops$name[joined$consumer]
joined <- joined[order(joined$source, joined$argument, joined$operand), ]
joined[c("source", "argument", "type", "operation", "operand")]
#   source argument type   operation operand
# 1      2        1  i32  arith.addi       1
# 2      2        1  i32  arith.addi       2
# 3      2        2  i32        <NA>      NA
# 4      3       NA  i32 func.return       1
```

The first argument supplies both inputs. The second has no consumer, so
the left join keeps it with missing input fields. The sum supplies the
return. To list only the unused definitions, keep rows with no consumer.

```r
joined[is.na(joined$consumer), c("source", "argument", "type")]
#   source argument type
# 3      2        2  i32
```

If you plan to sort or filter `ops`, save the original row numbers first
with `ops$op_id <- seq_len(nrow(ops))`. You can then match `source` and
`consumer` against `ops$op_id`.

### Look up attributes and types

An operand supplies an input. An attribute describes the operation itself.
For example, the function name is an attribute. Use the original operation
table to find its owner.

```r
attrs <- mlir_attributes(m2)
fun <- ops$name[attrs$operation] == "func.func"
cat(attrs$value[fun & attrs$name == "sym_name"], "\n")
# "add"
```

All three definitions share one type. Look up its width for each definition.

```r
types <- mlir_types(m2)
types$bit_width[match(values$type, types$type)]
# [1] 32 32 32
```

## Create and inspect a module

```r
library(mlir)

m <- mlir_module()
print(m)
# module {
# }

text <- as.character(m)
cat(text)
```

### Share a context

By default each module has a private context. To share MLIR resources
such as types and attributes across independent modules, pass the same
context to both constructors.

```r
ctx <- mlir_context()
a <- mlir_module(context = ctx)
b <- mlir_module(context = ctx)
rm(ctx)
print(b)  # Both modules retain the context.
```

Assigning `other <- m` shares an existing module. The context is released
when its own handle and all modules using it have been finalized.

Save the assembly string if you need to keep the representation across R
sessions. A restored module handle is invalid.

## Parse assembly

Use `mlir_parse()` for trusted MLIR text. Both constructors return an
`mlir_module` with the same printing and lifetime behavior.

```r
ctx <- mlir_context()
m <- mlir_parse("module @example {}", context = ctx)
print(m)
# module @example {
# }

copy <- mlir_parse(as.character(m))
identical(as.character(copy), as.character(m))
# [1] TRUE
```

Invalid assembly raises an R error. Reuse the same context after correcting
the source. MLIR may normalize whitespace and drop comments when printing.

## Handle errors

Catch `mlir_error_parse` to inspect the diagnostic without matching message text.
Catch `mlir_error` to also handle invalid source arguments.

```r
err <- tryCatch(mlir_parse("module {"), mlir_error_parse = identity)
err$line
# [1] 1
err$column
# [1] 7
err$diagnostic
# [1] "expected operation name in quotes"
```

Use `mlir_try()` for a value or a structured error. It catches only
`mlir_error` conditions, so unrelated errors still reach the caller.

```r
result <- mlir_try(mlir_parse("module @outer { module @a {} module @a {} }"))
err <- result$error
err$diagnostic
# [1] "redefinition of symbol named 'a'"
vapply(err$notes, function(note) note$column, integer(1))
# [1] 30 17
```

Here the second note locates the original definition. Each note has its
own message, severity, location and coordinates. Use `err$diagnostics`
for the complete sequence. For targeted recovery, use base R handlers.

```r
tryCatch(mlir_parse("module {}", context = 42),
         mlir_error_context = function(e) e$reason)
# [1] "invalid"
```
