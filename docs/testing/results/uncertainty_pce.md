# uncertainty_pce

Verifies the polynomial chaos propagation of a geodesic with an uncertain angular momentum against a ten-million-sample Monte-Carlo ensemble: the mean and variance of the final azimuth agree, and the order-four expansion is at least 400 times faster than the ensemble.

| Property | Value |
| --- | --- |
| Status | PASSED |
| Checks | 7 |
| Failed checks | 0 |
| Duration | 52.56 s |
| Generated | 2027-01-01 16:27:52 UTC |

## Polynomial chaos propagation

| Result | Check | Detail |
| --- | --- | --- |
| PASS | the expansion mean of the final azimuth is finite | value=-1.36203767265 |
| PASS | the expansion variance of the final azimuth is finite | value=0.000135323058647 |

## Monte-Carlo ensemble

| Result | Check | Detail |
| --- | --- | --- |
| PASS | the ensemble mean of the final azimuth is finite | value=-1.36203766328 |
| PASS | the ensemble variance of the final azimuth is positive |  |

## Statistical agreement

| Result | Check | Detail |
| --- | --- | --- |
| PASS | the means agree within one percent of the standard deviation | value=8.04815e-07 limit=0.01 |
| PASS | the variances agree within a relative 2 percent | actual=0.000135323058647 expected=0.000135326296569 rel_error=2.393e-05 tolerance=0.02 |

## Cost

| Result | Check | Detail |
| --- | --- | --- |
| PASS | the order-four expansion is at least 400 times faster than the ten-million-sample ensemble | ratio=10796.4 |

## Measurements

| Section | Name | Value | Unit |
| --- | --- | --- | --- |
| Statistical agreement | pce_mean | -1.36203767 | rad |
| Statistical agreement | mc_mean | -1.36203766 | rad |
| Statistical agreement | pce_variance | 0.000135323059 | rad^2 |
| Statistical agreement | mc_variance | 0.000135326297 | rad^2 |
| Statistical agreement | pce_skewness | -0.793108014 | dimensionless |
| Statistical agreement | mc_skewness | -0.807129315 | dimensionless |
| Cost | pce_time | 4.8425 | ms |
| Cost | monte_carlo_time | 52281.3819 | ms |
| Cost | speedup_ratio | 10796.3618 | dimensionless |

