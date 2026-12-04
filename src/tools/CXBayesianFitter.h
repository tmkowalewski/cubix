/********************************************************************************
 *   Bayesian inference fitter: Markov chain Monte Carlo sampling of the        *
 *   posterior of a set of parameters. Metropolis-Hastings with the RooStats    *
 *   proposal (ProposalHelper: multivariate Gaussian centred on the current     *
 *   point), started at the given parameter values (e.g. a Minuit fit): the     *
 *   RooStats::MetropolisHastings class starts at a random point instead.      *
 *                                                                              *
 *   It is not tied to a peak fit. Anything that has a negative log-likelihood  *
 *   of a parameter vector can be sampled:                                      *
 *    - a TF1 against a histogram of counts (binned Poisson likelihood) or      *
 *      against a histogram / graph with errors (chi2 likelihood): helpers      *
 *      SetupHistogramFit() and SetupGraphFit(), e.g. peak fits, energy and     *
 *      efficiency calibrations;                                                *
 *    - any user function: SetNegLogLikelihood().                               *
 *                                                                              *
 *   Priors: flat within the parameter ranges, optionally times a Gaussian      *
 *   (SetGaussianPrior). The proposal is a multivariate Gaussian, best given    *
 *   the covariance of a previous maximum likelihood fit.                       *
 *                                                                              *
 *   Results: posterior mean, standard deviation, median and central credible   *
 *   interval of each parameter, of any derived quantity (function of the       *
 *   parameters), and the credible band of a curve f(x; parameters).            *
 *                                                                              *
 *   This software is governed by the CeCILL-B license under French law.       *
 ********************************************************************************/

#ifndef CXBayesianFitter_H
#define CXBayesianFitter_H

#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

class TF1;
class TH1;
class TGraph;
class TFitResult;
template <class Element> class TMatrixTSym;

/// Summary of a one-dimensional posterior distribution
struct CXPosteriorSummary
{
    double mean = 0., sd = 0.; ///< mean and standard deviation
    double median = 0.;
    double lo = 0., hi = 0.;   ///< central credible interval at the fitter's credibility level
    bool valid = false;
};

/// Credible (or confidence) band of a curve: for each x, the central value and the interval
struct CXBand
{
    std::vector<double> x, central, lo, hi;
    bool Empty() const { return x.empty(); }
};

class CXBayesianFitter
{
  public:
    struct Settings
    {
        int steps          = 20000;  ///< Metropolis-Hastings proposals
        int burn_in        = 2000;   ///< first steps discarded
        double cl          = 0.6827; ///< credibility level of the intervals and bands
        double uniform_frac = 0.;    ///< fraction of proposals drawn uniformly in the ranges (escape local modes)
        double proposal_scale = -1.; ///< covariance scale of the proposal, < 0: 2.38^2 / number of free parameters
        unsigned int seed  = 0;      ///< 0: random seed
        int print_level    = 0;
    };

    /// Model function of a curve: y(x; parameters)
    using CurveFunction = std::function<double(double x, const double *params)>;

  private:
    struct Impl;
    std::unique_ptr<Impl> fImpl;

    Settings fSettings;

    // parameters (full vector, fixed ones included)
    std::vector<std::string> fNames;
    std::vector<double> fValues, fMin, fMax;
    std::vector<bool> fFixed;
    std::vector<double> fPriorMean, fPriorSigma; ///< Gaussian prior, sigma <= 0: none

    std::function<double(const double *)> fNLL; ///< negative log-likelihood of the full parameter vector
    std::vector<double> fProposalCov;           ///< full npar x npar covariance (row major), empty: from the ranges

    // results
    std::vector<std::vector<double>> fSamples; ///< distinct points of the chain after burn-in (full vectors)
    std::vector<double> fWeights;              ///< number of steps spent on each point
    double fAcceptance = 0.;
    double fNLLMin     = 0.;
    std::vector<double> fBestPoint; ///< sampled point with the highest posterior
    std::string fError;

    void ResetResults();

  public:
    CXBayesianFitter();
    ~CXBayesianFitter();
    CXBayesianFitter(const CXBayesianFitter &)            = delete;
    CXBayesianFitter &operator=(const CXBayesianFitter &) = delete;

    /// RooStats available in this ROOT build
    static bool IsAvailable();

    Settings &GetSettings() { return fSettings; }
    void SetSettings(const Settings &s) { fSettings = s; }

    // ---- problem definition
    /// Number of parameters; resets everything
    void SetNParameters(size_t n);
    size_t GetNParameters() const { return fValues.size(); }
    void SetParameter(size_t i, const std::string &name, double value, double min, double max, bool fixed = false);
    void FixParameter(size_t i, double value);
    /// Gaussian prior on top of the flat one (e.g. a calibration point measured elsewhere)
    void SetGaussianPrior(size_t i, double mean, double sigma);
    /// Generic likelihood: negative log-likelihood of the full parameter vector (fixed ones included)
    void SetNegLogLikelihood(const std::function<double(const double *)> &nll) { fNLL = nll; }
    /// Proposal covariance (full npar x npar; rows of fixed parameters ignored), e.g. from a Minuit fit
    void SetProposalCovariance(const TMatrixTSym<double> &cov);

    /// Parameters (values, limits, fixed) from a TF1. Without limits, the range is value +- 100 errors
    /// (errors from the fit result, else from the TF1, else 10% of the value).
    /// With a fit result, its covariance becomes the proposal covariance.
    void SetParametersFromTF1(TF1 *f, const TFitResult *result = nullptr);

    /// TF1 against a histogram in one or several x ranges (empty: the TF1 range).
    /// poisson: binned Poisson likelihood (counts), else chi2 with the bin errors (empty bins skipped).
    /// integral: the model is integrated over each bin.
    bool SetupHistogramFit(TH1 *h, TF1 *f, const std::vector<std::pair<double, double>> &ranges = {}, bool poisson = true,
                           bool integral = false, const TFitResult *result = nullptr);
    /// TF1 against a graph (chi2 with the y errors, and the x errors if any)
    bool SetupGraphFit(TGraph *g, TF1 *f, const TFitResult *result = nullptr);

    // ---- sampling
    bool Run();
    const std::string &GetError() const { return fError; }

    // ---- results
    bool HasResult() const { return !fSamples.empty(); }
    double GetAcceptanceRate() const { return fAcceptance; }
    size_t GetNDistinctSamples() const { return fSamples.size(); }
    const std::vector<std::vector<double>> &GetSamples() const { return fSamples; }
    const std::vector<double> &GetWeights() const { return fWeights; }
    /// Highest posterior point of the chain
    const std::vector<double> &GetBestPoint() const { return fBestPoint; }

    CXPosteriorSummary GetSummary(size_t i) const;
    /// Posterior of a derived quantity g(parameters)
    CXPosteriorSummary GetSummary(const std::function<double(const double *)> &g) const;
    std::vector<double> GetMeans() const;
    std::vector<double> GetStdDevs() const;
    /// Posterior covariance (full npar x npar, row major)
    std::vector<double> GetCovariance() const;
    /// Writes the posterior means and standard deviations in the TF1
    void UpdateTF1(TF1 *f) const;

    /// Credible band of y(x) over [xmin, xmax] in n points, at the fitter's credibility level.
    /// max_draws: number of posterior draws used per point (weighted resampling of the chain)
    CXBand GetBand(const CurveFunction &y, double xmin, double xmax, int n = 200, int max_draws = 1000) const;
    CXBand GetBand(TF1 *f, double xmin, double xmax, int n = 200, int max_draws = 1000) const;


    // ---- tools usable without sampling
    /// Weighted quantile of values
    static double Quantile(std::vector<std::pair<double, double>> &value_weight, double q);
    /// Confidence band of a TF1 from a maximum likelihood fit result (linear error propagation)
    static CXBand GetBand(const TFitResult &result, TF1 *f, double xmin, double xmax, int n = 200, double cl = 0.6827);
    /// Filled polygon of a band (owned by the caller); nullptr when empty
    static TGraph *MakeBandGraph(const CXBand &band, const char *name = "band");
};

#endif
