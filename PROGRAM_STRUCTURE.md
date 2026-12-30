# Program Structure

## Overview

This repository is a C project for solar-position calculations and data fitting.
It contains a shared solar-azimuth library, several command-line executables,
shell helpers, CMake build configuration, and CTest tests.

The project uses C11 and CMake. Build products are placed in `build/` by the
provided CMake presets.

## Repository Layout

```text
spa/
├── CMakeLists.txt          # Defines libraries, executables, and installation
├── CMakePresets.json       # Debug/release configure, build, and test workflows
├── README.md               # Build and user-facing usage information
├── PROGRAM_STRUCTURE.md    # This architecture and structure guide
├── inc/
│   ├── libmyazi.h          # Solar-position library API and shared constants
│   ├── cosine_fit.h        # Public cosine fitting library API
│   └── fit_point.h         # Shared x/y sample type
├── src/
│   ├── libmyazi.c          # Solar-position calculations
│   ├── parseutil.c         # Integer and double parsing
│   ├── parseutil.h         # Private numeric parsing header
│   ├── solar_cli.c         # Shared solar CLI option handling
│   ├── solar_cli.h         # Private solar CLI declarations
│   ├── cosine_fit_math.c   # Least-squares fitting, sorting, and period search
│   ├── fit_io.c            # Shared CLI input parsing and point storage
│   ├── fit_io.h            # Private fitter input declarations
│   ├── cosine_fit_internal.h # Private sorting and iteration helpers
│   ├── cosine_fit.c        # cosine_fit CLI orchestration and reporting
│   ├── function_fit.c      # General expression-fit CLI
│   ├── function_fit_expression.c # Private expression parser/evaluator and optimizer
│   ├── function_fit.h      # Private general-fit declarations
│   ├── azi.c               # azi executable
│   ├── sun.c               # sun executable
│   └── noon.c              # noon executable
├── tests/
│   ├── CMakeLists.txt      # CTest registrations and generated test inputs
│   └── expected_testnoon.txt
├── daglengte.sh            # Generates a sequence of epochs and runs noon
├── findnoon.sh             # Iteratively finds a target azimuth time
└── fit4cosines.sh          # gnuplot fitting example
```

`build/` contains CMake-generated files and compiled targets. It is generated
output and is not a source component.

## CMake Build Graph

```text
libmyazi (shared/static library)
├── src/libmyazi.c
└── inc/libmyazi.h
        ├── used by azi
        ├── used by sun
        └── used by noon

myparse (private static library)
├── src/parseutil.c
└── src/parseutil.h
        ├── used by azi
        ├── used by sun
        ├── used by noon
        ├── used by cosine_fit
        └── used by function_fit

cosinefit (shared/static library)
├── src/cosine_fit_math.c
└── inc/cosine_fit.h
        ├── used by cosine_fit executable
        └── usable by other fitting programs

executables
├── azi         src/azi.c + src/solar_cli.c + libmyazi + myparse + libm
├── sun         src/sun.c + src/solar_cli.c + libmyazi + myparse + libm
├── noon        src/noon.c        + libmyazi + myparse + libm
├── cosine_fit  src/cosine_fit.c + src/fit_io.c + cosinefit + myparse + libm
└── function_fit src/function_fit.c + src/function_fit_expression.c
                  + src/fit_io.c + myparse + libm
```

The public include directory is `inc/`. Shared-library behavior is controlled
by CMake's `BUILD_SHARED_LIBS` option, which is enabled by default.

## Shared Components

### Solar-position library: `libmyazi`

`src/libmyazi.c` and `inc/libmyazi.h` provide the main astronomical calculation
code.

Primary constants and defaults include:

- `mylng`, `mylat`: default longitude and latitude.
- `myPanAzi`, `myPanZen`: default panel azimuth and zenith.
- Time and angle conversion constants such as seconds-per-day and degrees-per-radian.
- `BUF_SIZE` and `DATE_BUF_SIZE`: reusable input and formatted-date buffer sizes.

The `azizen` structure carries all inputs and outputs for a solar calculation:

- `epoch`: Unix timestamp.
- `lng`, `lat`: geographic longitude and latitude.
- `secofday`: seconds into the UTC-derived day.
- `zenith`, `azimuth`: calculated solar angles.
- `cos`: cosine value between the panel and solar vectors.
- `panazi`, `panzen`: panel orientation angles.

Key functions are:

- `calcazi()`: calculates solar zenith, azimuth, and panel alignment.
- `normalize_vector()`: a private helper that normalizes vectors for `calcazi()`.

`noon.c` contains its own local timestamp formatter because that formatting
operation is specific to the `noon` command-line output.

### Parsing library: `myparse`

`src/parseutil.c` supplies strict conversion helpers:

- `parse_int10()` parses a complete base-10 integer string.
- `parse_double()` parses a complete double-precision number.
- `skip_white()` advances over leading whitespace.

These functions reject empty conversions, trailing non-whitespace characters,
and integer range overflow.

## Executables

### `azi`

`src/azi.c` reads Unix epochs from standard input and prints four values per
line:

1. Seconds of day adjusted by a GMT offset.
2. Solar zenith.
3. Solar azimuth.
4. Alignment cosine for a configured panel.

It supports longitude (`-e`), latitude (`-n`), GMT offset (`-t`), and help
(`-h`). Panel defaults come from `libmyazi.h`.

Main flow:

```text
stdin epochs
  -> parse_double()
  -> construct azizen
  -> calcazi()
  -> print four calculated fields
```

### `sun`

`src/sun.c` is similar to `azi`, but does not model panel alignment. It reads
Unix epochs from standard input and prints:

1. Seconds of day adjusted by a GMT offset.
2. Solar zenith.
3. Solar azimuth.

It supports the same location, GMT-offset, and help options as `azi`.

### `noon`

`src/noon.c` estimates a local solar-noon time for every epoch supplied on
standard input.

For each epoch it:

1. Parses the input timestamp.
2. Initializes a solar calculation for the target longitude and latitude.
3. Iteratively changes the epoch until the azimuth approaches 180 degrees.
4. Formats the result as a local ISO 8601 timestamp.
5. Prints the timestamp, epoch, seconds of day, interval since the previous
   result, and azimuth.

The default target azimuth is 180 degrees.

### `cosine_fit`

`src/cosine_fit.c` fits:

```text
y = offset + amplitude * cos(2*pi*(x - x_origin)/period + phase)
```

to whitespace-separated `x y` pairs read from standard input.

Internal structures:

- `Point`: stores `x`, `y`, and original input position.
- `Fit`: stores offset, cosine coefficient, sine coefficient, and MSE.

Processing flow:

```text
stdin x/y pairs
  -> read_points()
  -> sort by x
  -> optionally search for the best period
  -> solve offset/cosine/sine least-squares system
  -> print fit summary to stderr
  -> restore input order
  -> print residuals to stdout
```

If `-p period` is supplied, the period is fixed. Otherwise, the program:

1. Derives period bounds from median distinct-x spacing and the full x range.
2. Samples the cycle range.
3. Uses least-squares fitting for each candidate period.
4. Refines the best candidate with golden-section search.

The normal equations use a 3-term basis:

```text
[1, cos(2*pi*(x-x_origin)/period), sin(2*pi*(x-x_origin)/period)]
```

They are solved with pivoted Gauss-Jordan elimination. stdout contains
`x residual` pairs in original input order; stderr contains the model summary,
offset, amplitude, period, phase, and RMSE.

## Shell Helpers

- `daglengte.sh` generates daily Unix epochs for a fixed date range and pipes
  them through `build/noon`.
- `findnoon.sh` iteratively adjusts an epoch until azimuth convergence is
  reached.
- `fit4cosines.sh` is a gnuplot example for fitting a sum of cosine components
  to `tuut`.

## Tests

CTest is enabled by the root `CMakeLists.txt`, and test definitions are in
`tests/CMakeLists.txt`.

Current tests:

- `cosine_fit_auto`: verifies automatic period fitting on a known 8-unit
  cosine.
- `cosine_fit_fixed_period`: verifies that `-p 5` does not replace the supplied
  period with a fitted value.
- `testnoon`: generates noon input, runs `noon`, and compares output byte-for-
  byte with `tests/expected_testnoon.txt`.

The test configuration generates test input files in the CMake binary directory
under `build/tests/`.

## Build and Test Commands

Debug configure, build, Doxygen generation, and test:

```bash
cmake --workflow --preset debug
```

Release configure, build, and test:

```bash
cmake --workflow --preset release
```

Run a cosine fit with an automatic or fixed period:

```bash
./build/cosine_fit < data.txt > residuals.txt
./build/cosine_fit -p 365 < data.txt > residuals.txt
```

Run static analysis with clang-tidy:

```bash
cmake --preset debug
cmake --build build --target clang-tidy
```

Or use the dedicated presets:

```bash
cmake --build --preset clang-tidy
cmake --workflow --preset clang-tidy
```

Generate API documentation with Doxygen:

```bash
cmake --build build --target doxygen
```

The target also generates the CMake target dependency graph and embeds it in
the main page. HTML documentation is written to `build/docs/html/`.

Install the libraries, executables, and public headers:

```bash
cmake --install build
cmake --install build --prefix "$HOME/.local"
```
