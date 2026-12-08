# Double-single suite

Executable: `test_double_single` - Source: `tests/test_double_single.cpp` - Results: [double_single.md](../results/double_single.md)

## Purpose

Verifies the two-float extended precision type of [ARCHITECTURE.md](../../ARCHITECTURE.md#42-compensated-double-single-arithmetic-ds--fp32-fp32). Note that the renderer does not reference this type; it is validated as a standalone numerical component ([TECHNICAL_MANUAL.md](../../TECHNICAL_MANUAL.md#29-rendering-back-ends)).

## Checks

| Section | Check | Criterion |
| --- | --- | --- |
| Conversion | Round trip of two doubles | Absolute error below 1e-13 |
| Arithmetic | Addition, subtraction, multiplication, division | Relative error below 1e-13 against native double |
| Functions | Square root, cube root, sine, cosine, tangent, exponential, logarithm, power, hyperbolic tangent, atan2, acos, asin | Relative error below 1e-13 |
| Ordering and utilities | Comparison operators, absolute value, minimum, maximum, clamp, floor, finiteness | Exact ordering and IEEE-consistent predicates |

## Justification

The tolerance of 1e-13 reflects the roughly 48 mantissa bits of the representation.

## Acceptance

All checks pass.

## Recorded results

See [../results/double_single.md](../results/double_single.md).
