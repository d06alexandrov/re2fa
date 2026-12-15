# Regular Expressions to Finite-state Automaton (RE2FA) #

[![codecov](https://codecov.io/github/d06alexandrov/re2fa/branch/master/graph/badge.svg?token=7T0YULZK6L)](https://codecov.io/github/d06alexandrov/re2fa)

## Overview ##

The RE2FA is a small library that can generate Deterministic Finite-state
Automata (DFA) from a set of Regular Expression.
It could be used for researches of the Exponential Blowup problem.

Doxygen documentation is hosted on
[GitHub Pages](https://d06alexandrov.github.io/re2fa).

Source code is available on
[GitHub](https://github.com/d06alexandrov/re2fa).

## Prerequisites ##

To build this library and corresponding tools you need the following software.

* [Bazel](https://bazel.build) (the version is pinned in `.bazelversion`;
  [Bazelisk](https://github.com/bazelbuild/bazelisk) will fetch it
  automatically).
* A C and C++ compiler.

Other dependencies (zlib for DFA file compression, GoogleTest and Google
Benchmark) are downloaded by Bazel.

To generate the documentation you also need Doxygen and Graphviz installed.

## Building ##

To build this library and corresponding application you have to execute
the following commands from the top directory of the project.

Build the library and the `re2fa` tool:
```
$ bazel build //lib/... //tools/...
```

The tool is available as `bazel-bin/tools/re2fa`.

Run the tests:
```
$ bazel test //test/...
```

Run the benchmarks:
```
$ bazel run -c opt //benchmark:dfa_bench
```

Build the Doxygen documentation (the result is in `bazel-bin/doxygen/html/`):
```
$ bazel build //:docs
```

## Running application re2fa ##

Some simple usage examples provided.

Generate minimal dfa from provided regular expression and print number of
states.

```
$ re2fa --input-type=regexp -v -m '/a.{4}c/is'
```

Generate minimal dfa from provided file with regular expressions
(regular expressions are written line by line) and save result to the file.

```
$ re2fa --input-type=regexp-file -v -m regexp.file -o result.dfa
```

Merge multiple DFA into one.

```
$ re2fa --input-type=dfa-file -v -m re1.dfa re2.dfa re3.dfa -o result.dfa
```

## Supported regular expressions ##

Currently library supports
[PCRE](https://www.pcre.org/original/doc/html/pcrepattern.html)-like
regular expressions with some limitations.

* Regular expression starts and ends with slash '/'.

* After the final slash 'm', 's' and 'i' modifiers can be appended.

* Square brackets '[' and ']' can be used only for character class definition.

* Syntax '(?...)' is not supported.

* Simple metacharacters such as '\\', '^', '$', '.', '[', ']', '|', '(', ')',
  '?', '*', '+', '{' and '}' are fully supported.
