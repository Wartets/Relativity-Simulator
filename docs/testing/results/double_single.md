# double_single

Verifies the compensated double-single arithmetic that emulates extended precision with two single-precision floats: conversion round trip, the four arithmetic operations, square root and sine, each against native double precision.

| Property | Value |
| --- | --- |
| Status | PASSED |
| Checks | 24 |
| Failed checks | 0 |
| Duration | 0.002727 s |
| Generated | 2026-12-08 18:19:08 UTC |

## Conversion

| Result | Check | Detail |
| --- | --- | --- |
| PASS | a double survives the split and recombination | actual=1.23456789012 expected=1.23456789012 abs_error=2.22e-16 tolerance=1e-13 |
| PASS | a second double survives the split and recombination | actual=9.87654321099 expected=9.87654321099 abs_error=1.776e-15 tolerance=1e-13 |

## Arithmetic

| Result | Check | Detail |
| --- | --- | --- |
| PASS | addition matches native double precision | actual=11.1111111011 expected=11.1111111011 rel_error=2.078e-15 tolerance=1e-13 |
| PASS | subtraction matches native double precision | actual=8.64197532086 expected=8.64197532086 rel_error=2.055e-16 tolerance=1e-13 |
| PASS | multiplication matches native double precision | actual=12.1932631137 expected=12.1932631137 rel_error=4.371e-16 tolerance=1e-13 |
| PASS | division matches native double precision | actual=8.0000000729 expected=8.0000000729 rel_error=2.22e-16 tolerance=1e-13 |

## Functions

| Result | Check | Detail |
| --- | --- | --- |
| PASS | square root matches native double precision | actual=11.7062376144 expected=11.7062376144 rel_error=7.587e-16 tolerance=1e-13 |
| PASS | cube root matches native double precision | actual=5.15558822927 expected=5.15558822927 rel_error=6.891e-16 tolerance=1e-13 |
| PASS | sine matches native double precision | actual=0.944005725045 expected=0.944005725045 rel_error=5.88e-16 tolerance=1e-13 |
| PASS | cosine matches native double precision | actual=0.329929069774 expected=0.329929069774 rel_error=7.067e-15 tolerance=1e-13 |
| PASS | tangent matches native double precision | actual=2.86123840404 expected=2.86123840404 rel_error=7.295e-15 tolerance=1e-13 |
| PASS | exponential matches native double precision | actual=3.43689308435 expected=3.43689308435 rel_error=2.843e-15 tolerance=1e-13 |
| PASS | natural logarithm matches native double precision | actual=4.92024365835 expected=4.92024365835 rel_error=0 tolerance=1e-13 |
| PASS | power matches native double precision | actual=1.69350874274 expected=1.69350874274 rel_error=3.671e-15 tolerance=1e-13 |
| PASS | hyperbolic tangent matches native double precision | actual=0.843899199112 expected=0.843899199112 rel_error=1.184e-15 tolerance=1e-13 |
| PASS | two-argument arctangent matches native double precision | actual=0.124354993425 expected=0.124354993425 rel_error=2.232e-16 tolerance=1e-13 |
| PASS | arccosine matches native double precision | actual=1.21322522315 expected=1.21322522315 rel_error=1.647e-15 tolerance=1e-13 |
| PASS | arcsine matches native double precision | actual=0.357571103646 expected=0.357571103646 rel_error=1.863e-15 tolerance=1e-13 |

## Ordering and utilities

| Result | Check | Detail |
| --- | --- | --- |
| PASS | comparison operators order values consistently |  |
| PASS | the absolute value removes the sign |  |
| PASS | minimum and maximum select the expected operands |  |
| PASS | clamp bounds values to the interval |  |
| PASS | floor rounds negative values toward negative infinity |  |
| PASS | finite values pass the finiteness predicate |  |

