# Bayesian fitting in cubix

The peak fit and the background fit of the **Peak Fitter** tab (Tools → Peak fitter) can sample the posterior distribution of their parameters with a Markov chain Monte Carlo (MCMC), on top of the usual minimizer fit. Both fits can also draw a confidence band around the fitted curve.

The sampler, `CXBayesianFitter` (`src/tools`), is not tied to spectrum fits. It is meant to be reused, for example to get honest uncertainties on energy and efficiency calibration functions.

---

## 1. Using it in the Peak Fitter

The **Fitting Method** section (formerly *Minimizer*) holds:

| Control | Meaning |
|---|---|
| **Method** | *Frequentist (minimizer)*: the usual fit. *Bayesian (minimizer + MCMC)*: the minimizer fit, then MCMC sampling of the posterior started from it. Only offered when cubix was built with RooStats. |
| Minimizer, Algorithm, Tolerance, Print level, Fit options | As before. With the Bayesian method the minimizer still runs first: it gives the starting point and the proposal covariance. |
| **MCMC steps** | Number of Metropolis-Hastings steps (default 20000). Enabled with the Bayesian method. |
| **Burn-in** | First steps discarded (default 2000). |
| **Confidence band** | Draws the band of the fitted curve (stippled red). |
| **Level (%)** | Level of the band, and of the Bayesian credible intervals (default 68.27 %). |

### Running a fit

Peak and background fits run in a background thread, so the window stays usable while a long (Bayesian) fit runs. The results are printed in the terminal and the curves are drawn when the fit ends; the Peak Fitter has no results box any more.
- **Stop** (between *Fit* and *Clear*, in both the Background Fit and Peak Fit groups) stops the running fit and the queued ones. A stopped fit gives no result. Stop is greyed out when nothing runs.
- Fits run one at a time: fitting several fits of a pad, or a peak fit and a background fit, queues them.
- The fit uses the settings at the moment *Fit* was pressed; changing the panel meanwhile affects the next fit only. Arrows moved during the fit are taken into account when it ends.
- *Clear* during a fit stops it first.
- Refits from the analysis suite run synchronously, as before.

### Peak fit

- **Likelihood:** the same as the minimizer's. With the `L` fit option (the default `ILME` has it) it is the binned Poisson likelihood; without it, χ² with the bin errors. With `I`, the model is integrated over each bin.
- **Priors:** flat within the parameter limits of the fit (FWHM, tails, position ± FWHM, height between 0 and twice its start value, …). Fixed and linked parameters stay fixed.
- **Results**, printed in the terminal:
  - Each parameter is the posterior mean, with the posterior standard deviation as its error.
  - **Mean** and **Area** also show the central credible interval at the chosen level: `Mean : 1039.658 (0.054) [1039.603, 1039.711]`.
  - The **area** is computed for every posterior sample, so the correlations between height, FWHM and tails are included. The frequentist area error combines the height and FWHM errors as if they were independent, which overestimates it when they are anti-correlated (the usual case).
  - χ², ndf and p-value are those of the minimizer fit (the best fit).
- **Band:** the central credible interval of the posterior curves at each energy.
- A line in the terminal gives the number of steps, the acceptance rate and the time, e.g. `Bayesian fit: 20000 MCMC steps (2000 burn-in), acceptance 28%, 5.9 s (Poisson likelihood)`. An acceptance between about 15 % and 50 % is healthy.

### MCMC plots

**Show MCMC plots** (Fit results section, below *Save fit result*) opens a window with the chain of the last fit, when it was Bayesian; the button is greyed out otherwise. It has one row per peak, then a row for the background. A background fit has a single row with the background area.
- **Peak rows:** the centroid (`Position_i`, blue), the width (`FWHM_i`, orange), the tails switched on in the fitter (`LeftTail_i`, `RightTail_i`), then the area. Colours follow that order: blue, orange, green, purple, olive.
- **Background row:** `BkgConst`, `BkgSlope` and `BkgExp`.
- A fixed parameter is not shown, but its column is kept. With **Linked** FWHM or tails only peak 0's value is sampled, so the other peaks leave that column empty.
- Not shown, although they are sampled and enter the results: the heights and the step amplitudes (`AmplitudeStep_i`). Developers choose the rows with `SetDiagnosticsGroups`.

Each row has:
- **Left, trace (caterpillar) plots:** the value at each MCMC step of the row's quantities, on one graph, each in its own horizontal band, in the order of the row (centroid on top, area at the bottom). Each quantity has its own vertical axis in its colour, spanning its band. All the axes are on the left edge of the graph, one above the other. The title above the graph doubles as the colour legend. The burn-in is drawn in a light shade, left of the dashed line; the step axis is the same in every row. The area trace starts at the dashed line: derived quantities are computed from the kept samples only, so the burn-in has no area. A healthy chain looks like stationary noise around a constant level, with no drift and no long flat stretches.
- **Right, one posterior histogram per quantity**, in its colour (the window gets wider when a row has more than three quantities): solid black line at the mean, dashed lines at the interval bounds. Above it: mean ± sd and the credible interval. The histogram spans the 0.5 % to 99.5 % quantiles, so that a few outliers do not squeeze it.

Signs of trouble:
- A trace stuck against one value, or wandering slowly instead of looking like noise. Example: a seed with no peak behind it, whose centroid ends at the edge of its range (± FWHM around the seed) and whose area is negative.
- A flat posterior filling the whole allowed range: the data do not constrain that quantity, and the result is just the range.

The window shows the last fit only; a new fit (of either method) replaces it.

### Linked parameters

With **Linked** FWHM (or left / right tail), the peak function uses peak 0's value for every peak, and the parameters of the other peaks are fixed copies. The MCMC therefore samples a single width, as the minimizer fits a single width. After the fit, with either method, the copies get the value and the error (the posterior mean and standard deviation in a Bayesian fit) of peak 0's parameter. Every peak then shows the shared width and its uncertainty, and the frequentist area error of every peak includes the width error. Before, the copies had an error of 0. The areas use the shared width sample by sample.

### Background fit

The Bayesian background fit uses the counts of the background windows only, with a binned Poisson likelihood.
- **Bgd Area** is the posterior of the background integral under the peak region, shown with its interval.
- **Peak Area** error combines the counting error of the peak region and the posterior spread of the background: sqrt(N + σ_bgd²).

### Frequentist band

With the frequentist method, the band is the linear propagation of the parameter covariance of the minimizer fit (ROOT's `TFitResult::GetConfidenceIntervals`) at the chosen level.

### Analysis suite

The saved fit settings now include the method, the MCMC steps and burn-in, the level and the band switch, so **Refit** repeats a Bayesian fit as a Bayesian fit. For Bayesian fits, each saved peak also stores the credible intervals of its centroid and area (`centroid_interval`, `area_interval` in `suite.json`).

### Flux calibration

The analysis suite's flux calibration (gammas per beam-monitor count against beam energy, one polynomial per energy segment) uses the same sampler: weighted least squares first, then MCMC with flat priors, through `CXBayesianFitter::SetupGraphFit`. Its dialog has the same Fitting Method settings and a **Show MCMC plots** button: one window, one row per segment, laid out like the peak rows above. See §12 of [AnalysisSuite.md](AnalysisSuite.md).

### Timing

A single peak with the `I` option takes a few seconds (20000 steps, each evaluating the likelihood over the fit range). Without `I`, or for a background fit, it takes under a second. Fewer steps are faster; more steps give smoother intervals and bands.

---

## 2. The sampler for developers: `CXBayesianFitter`

`#include "CXBayesianFitter.h"` (library CubixTools). It is built only when ROOT has RooStats (`HAS_ROOSTATS` in `cubix_config.h`); `CXBayesianFitter::IsAvailable()` tells at run time.

### Algorithm

The sampler is Metropolis-Hastings with the RooStats proposal: `RooStats::ProposalHelper` builds a multivariate Gaussian centred on the current point.
- **Covariance:** the one given, normally that of a Minuit fit, scaled by 2.38²/d for d free parameters. Each proposal width is capped at a fifth of the parameter's range; correlations are kept. A singular covariance (from a fit with parameters at their limits) is replaced by its diagonal.
- **Limits:** the RooFit variables are unbounded and the posterior is zero outside the ranges, so a proposal outside is rejected. Bounded variables would make RooFit redraw the Gaussian until it lands inside every range, which never ends when a parameter sits at its limit.
- **Failure:** a chain that hardly moves (acceptance under 0.5 %) is a failure: the fit keeps the minimizer result.

The chain starts at the given parameter values. `RooStats::MetropolisHastings` itself starts at a random point of the parameter ranges, which never reaches narrow peaks in a reasonable number of steps, so the accept/reject loop is in `CXBayesianFitter::Run()`.

The posterior is −log L plus optional Gaussian priors, and is zero outside the parameter ranges.

### Defining a problem

Pick one of three ways:

```cpp
CXBayesianFitter b;
b.GetSettings().steps = 20000;  b.GetSettings().burn_in = 2000;  b.GetSettings().cl = 0.6827;

// 1. TF1 against a histogram of counts (Poisson) or with errors (chi2), in one or several x ranges
TFitResultPtr r = h->Fit(f, "SLRN0");
b.SetupHistogramFit(h, f, {{xmin, xmax}}, /*poisson*/ true, /*integral*/ false, r.Get());

// 2. TF1 against a graph with errors (chi2; x errors included when present): calibrations
TFitResultPtr rg = g->Fit(f, "SN0");
b.SetupGraphFit(g, f, rg.Get());

// 3. Any negative log-likelihood of the full parameter vector
b.SetNParameters(3);
b.SetParameter(0, "a", a0, amin, amax);   // flat prior in [amin, amax]
b.SetParameter(1, "b", b0, bmin, bmax);
b.SetParameter(2, "c", c0, 0, 0, true);   // fixed
b.SetNegLogLikelihood([&](const double *p) { return my_nll(p); });
b.SetProposalCovariance(cov);             // optional, full npar x npar
```

Further options:
- `SetGaussianPrior(i, mean, sigma)` adds a Gaussian prior, e.g. a calibration point measured elsewhere.
- `SetParametersFromTF1(f, result)` takes the values, limits and fixed flags from a TF1, and the covariance from a fit result. A parameter without limits gets a flat prior over value ± 100 errors.

### Results

```cpp
if (!b.Run()) cerr << b.GetError();
CXPosteriorSummary s = b.GetSummary(i);   // mean, sd, median, [lo, hi] at settings.cl
auto area = b.GetSummary([](const double *p) { return p[1] * p[3] * sqrt(2 * M_PI); }); // any derived quantity
std::vector<double> cov = b.GetCovariance();   // posterior covariance
b.UpdateTF1(f);                                // posterior means and sd into the TF1
CXBand band = b.GetBand(f, xmin, xmax, 300);   // credible band of the curve (or of any y(x; p) function)
TGraph *poly = CXBayesianFitter::MakeBandGraph(band);   // filled polygon to draw with "F"
```

- `AddDerivedQuantity(name, g)` is `GetSummary(g)` that also keeps the values of `g` for the diagnostics.
- `DrawDiagnostics(name, title)` draws the traces and posteriors in a new `TCanvas`. `SetDiagnosticsGroups({{"Peak 0", {"Position_0", "FWHM_0", "Area (peak 0)"}}, ...})` puts quantities on one row (one graph, one axis per quantity). Without groups, each free parameter and derived quantity gets its own row.
- `GetSamples()` and `GetWeights()` give the chain after burn-in. Each distinct point comes with the number of steps the chain stayed on it.
- `GetBestPoint()` is the highest-posterior point visited.
- `CXBayesianFitter::GetBand(const TFitResult&, TF1*, ...)` gives the frequentist band of a minimizer fit in the same `CXBand` form.

### Checks

These were run when the class was written:
- On a simulated Gaussian peak on a flat background, the posterior means and standard deviations match Minuit within a few percent, and the posterior of the area covers the true value.
- On a linear calibration graph, slope and offset errors match Minuit.
- With several background windows, the posterior of a flat background matches the mean of the window bins (16075 counts per bin around ⁴⁰K in the ⁷⁰Ge 6.77 MeV run). ROOT's `FillData` takes only the first x range of a TH1, so `SetupHistogramFit` fills the whole span and keeps the bins inside the windows.
- On the ⁷⁰Ge 1039.5 keV peak, the centroid is 1039.658(54) against Minuit's 1039.659(53). The result is the same for different random seeds.
