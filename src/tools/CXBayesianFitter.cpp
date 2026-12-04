/********************************************************************************
 *   Bayesian inference fitter (Metropolis-Hastings, RooStats proposal)         *
 *                                                                              *
 *   This software is governed by the CeCILL-B license under French law.       *
 ********************************************************************************/

#include "CXBayesianFitter.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>

#include "Fit/BinData.h"
#include "Fit/Chi2FCN.h"
#include "Fit/DataOptions.h"
#include "Fit/DataRange.h"
#include "Fit/PoissonLikelihoodFCN.h"
#include "HFitInterface.h"
#include "Math/WrappedMultiTF1.h"
#include "TF1.h"
#include "TFitResult.h"
#include "TGraph.h"
#include "TH1.h"
#include "TMatrixDSym.h"

#include "cubix_config.h"

#ifdef HAS_ROOSTATS
#include "RooArgList.h"
#include "RooArgSet.h"
#include "RooMsgService.h"
#include "RooNumber.h"
#include "TDecompChol.h"
#include "RooRandom.h"
#include "RooRealVar.h"
#include "RooStats/ProposalFunction.h"
#include "TRandom.h"
#include "RooStats/ProposalHelper.h"
#endif

using namespace std;

/// Data and likelihood objects of the TF1 helpers (kept alive while the likelihood is used)
struct CXBayesianFitter::Impl
{
    std::shared_ptr<ROOT::Fit::BinData> data;
    std::shared_ptr<ROOT::Math::IParamMultiFunction> model;
    std::shared_ptr<ROOT::Math::IMultiGenFunction> fcn;
};

CXBayesianFitter::CXBayesianFitter() : fImpl(new Impl) {}

CXBayesianFitter::~CXBayesianFitter() = default;

bool CXBayesianFitter::IsAvailable()
{
#ifdef HAS_ROOSTATS
    return true;
#else
    return false;
#endif
}

void CXBayesianFitter::ResetResults()
{
    fSamples.clear();
    fWeights.clear();
    fBestPoint.clear();
    fAcceptance = 0.;
    fNLLMin     = 0.;
    fError.clear();
}

void CXBayesianFitter::SetNParameters(size_t n)
{
    ResetResults();
    fNames.assign(n, "");
    for (size_t i = 0; i < n; i++) fNames[i] = "p" + to_string(i);
    fValues.assign(n, 0.);
    fMin.assign(n, 0.);
    fMax.assign(n, 0.);
    fFixed.assign(n, false);
    fPriorMean.assign(n, 0.);
    fPriorSigma.assign(n, 0.);
    fProposalCov.clear();
}

void CXBayesianFitter::SetParameter(size_t i, const string &name, double value, double min, double max, bool fixed)
{
    if (i >= fValues.size()) return;
    if (!name.empty()) fNames[i] = name;
    fValues[i] = value;
    fMin[i]    = min;
    fMax[i]    = max;
    fFixed[i]  = fixed;
}

void CXBayesianFitter::FixParameter(size_t i, double value)
{
    if (i >= fValues.size()) return;
    fValues[i] = value;
    fFixed[i]  = true;
}

void CXBayesianFitter::SetGaussianPrior(size_t i, double mean, double sigma)
{
    if (i >= fValues.size()) return;
    fPriorMean[i]  = mean;
    fPriorSigma[i] = sigma;
}

void CXBayesianFitter::SetProposalCovariance(const TMatrixDSym &cov)
{
    size_t n = fValues.size();
    if ((size_t)cov.GetNrows() != n) return;
    fProposalCov.assign(n * n, 0.);
    for (size_t i = 0; i < n; i++)
        for (size_t j = 0; j < n; j++) fProposalCov[i * n + j] = cov(i, j);
}

void CXBayesianFitter::SetParametersFromTF1(TF1 *f, const TFitResult *result)
{
    if (f == nullptr) return;
    size_t n = f->GetNpar();
    SetNParameters(n);
    for (size_t i = 0; i < n; i++)
    {
        double lo = 0., hi = 0.;
        f->GetParLimits(i, lo, hi);
        double v     = result ? result->Parameter(i) : f->GetParameter(i);
        double err   = result ? result->ParError(i) : f->GetParError(i);
        // ROOT convention (HFitImpl): fixed when lo*hi != 0 and lo >= hi (FixParameter(i, 0) stores the limits 1, 1)
        bool fixed   = (lo * hi != 0. && lo >= hi) || (result && result->IsParameterFixed(i));
        if (fixed) lo = hi = v;
        if (!fixed && lo >= hi)
        {
            // no limits: flat prior over value +- 100 errors
            if (!(err > 0.)) err = std::max(fabs(v) * 0.1, 1e-3);
            lo = v - 100. * err;
            hi = v + 100. * err;
        }
        SetParameter(i, f->GetParName(i), v, lo, hi, fixed);
    }
    if (result)
    {
        TMatrixDSym cov = result->GetCovarianceMatrix();
        if ((size_t)cov.GetNrows() == n) SetProposalCovariance(cov);
    }
}

bool CXBayesianFitter::SetupHistogramFit(TH1 *h, TF1 *f, const vector<pair<double, double>> &ranges, bool poisson, bool integral,
                                         const TFitResult *result)
{
    ResetResults();
    if (h == nullptr || f == nullptr) return false;
    SetParametersFromTF1(f, result);

    ROOT::Fit::DataOptions opt;
    opt.fIntegral = integral;
    opt.fUseEmpty = poisson; // a Poisson likelihood needs the empty bins
    vector<pair<double, double>> windows = ranges;
    if (windows.empty())
    {
        double xmin = 0., xmax = 0.;
        f->GetRange(xmin, xmax);
        windows.emplace_back(xmin, xmax);
    }
    double span_min = windows.front().first, span_max = windows.front().second;
    for (auto &w : windows) span_min = std::min(span_min, w.first), span_max = std::max(span_max, w.second);

    // FillData of a TH1 supports a single x range (it uses the first one only): fill the whole span, then keep
    // the bins whose centre is inside one of the windows.
    // FillData also only reads the bins of the current axis range (zoom): use the whole axis, then restore the zoom
    ROOT::Fit::DataRange span(span_min, span_max);
    ROOT::Fit::BinData all(opt, span);
    int first = h->GetXaxis()->GetFirst(), last = h->GetXaxis()->GetLast();
    bool zoomed = h->GetXaxis()->TestBit(TAxis::kAxisRange);
    h->GetXaxis()->SetRange(0, 0);
    ROOT::Fit::FillData(all, h, f);
    if (zoomed) h->GetXaxis()->SetRange(first, last);

    if (windows.size() == 1)
        fImpl->data = std::make_shared<ROOT::Fit::BinData>(std::move(all));
    else
    {
        ROOT::Fit::DataRange range;
        for (auto &w : windows) range.AddRange(w.first, w.second);
        auto type   = all.GetErrorType();
        fImpl->data = std::make_shared<ROOT::Fit::BinData>(opt, range, all.Size(), 1, type);
        for (unsigned int i = 0; i < all.Size(); i++)
        {
            double x = *all.Coords(i);
            bool in  = false;
            for (auto &w : windows) in = in || (x >= w.first && x <= w.second);
            if (!in) continue;
            double y = all.Value(i);
            if (type == ROOT::Fit::BinData::kNoError)
                fImpl->data->Add(x, y);
            else if (type == ROOT::Fit::BinData::kValueError)
                fImpl->data->Add(x, y, all.Error(i));
            else
                fImpl->data->Add(x, y, all.GetCoordErrorComponent(i, 0), all.Error(i)); // ex, ey
            if (all.HasBinEdges()) fImpl->data->AddBinUpEdge(all.BinUpEdge(i));
        }
    }
    if (fImpl->data->Size() == 0)
    {
        fError = "no data point in the fit range";
        return false;
    }
    fImpl->model = std::make_shared<ROOT::Math::WrappedMultiTF1>(*f, 1);
    if (poisson)
    {
        auto fcn   = std::make_shared<ROOT::Fit::PoissonLLFunction>(fImpl->data, fImpl->model, 0, true);
        fImpl->fcn = fcn;
        fNLL       = [fcn](const double *p) { return (*fcn)(p); };
    } else
    {
        auto fcn   = std::make_shared<ROOT::Fit::Chi2Function>(fImpl->data, fImpl->model);
        fImpl->fcn = fcn;
        fNLL       = [fcn](const double *p) { return 0.5 * (*fcn)(p); };
    }
    return true;
}

bool CXBayesianFitter::SetupGraphFit(TGraph *g, TF1 *f, const TFitResult *result)
{
    ResetResults();
    if (g == nullptr || f == nullptr) return false;
    SetParametersFromTF1(f, result);

    bool xerrors = false;
    if (g->GetEX())
        for (int i = 0; i < g->GetN(); i++)
            if (g->GetErrorX(i) > 0.) xerrors = true;
    ROOT::Fit::DataOptions opt;
    ROOT::Fit::DataRange range;
    double xmin = 0., xmax = 0.;
    f->GetRange(xmin, xmax);
    range.AddRange(xmin, xmax);
    fImpl->data = std::make_shared<ROOT::Fit::BinData>(opt, range, 0, 1,
                                                       xerrors ? ROOT::Fit::BinData::kCoordError : ROOT::Fit::BinData::kValueError);
    ROOT::Fit::FillData(*fImpl->data, g, f);
    if (fImpl->data->Size() == 0)
    {
        fError = "no data point in the fit range";
        return false;
    }
    fImpl->model = std::make_shared<ROOT::Math::WrappedMultiTF1>(*f, 1);
    auto fcn     = std::make_shared<ROOT::Fit::Chi2Function>(fImpl->data, fImpl->model);
    fImpl->fcn   = fcn;
    fNLL         = [fcn](const double *p) { return 0.5 * (*fcn)(p); };
    return true;
}

bool CXBayesianFitter::Run()
{
    ResetResults();
#ifndef HAS_ROOSTATS
    fError = "cubix was built without RooStats";
    return false;
#else
    const size_t n = fValues.size();
    if (n == 0 || !fNLL)
    {
        fError = "no parameter or no likelihood";
        return false;
    }
    vector<size_t> free;
    for (size_t i = 0; i < n; i++)
        if (!fFixed[i])
        {
            if (!(fMax[i] > fMin[i]))
            {
                fError = "parameter " + fNames[i] + ": empty range";
                return false;
            }
            fValues[i] = std::min(std::max(fValues[i], fMin[i]), fMax[i]);
            free.push_back(i);
        }
    const size_t nfree = free.size();
    if (nfree == 0)
    {
        fError = "all parameters are fixed";
        return false;
    }

    // negative log posterior of the free parameters: -log L - log prior (flat in the ranges, optional Gaussians)
    const double kHuge = 1e30;
    auto neglogpost    = [this, &free, kHuge](const double *xfree) -> double {
        vector<double> p = fValues;
        for (size_t k = 0; k < free.size(); k++)
        {
            size_t i = free[k];
            if (xfree[k] < fMin[i] || xfree[k] > fMax[i]) return kHuge;
            p[i] = xfree[k];
        }
        double v = fNLL(p.data());
        for (size_t i = 0; i < p.size(); i++)
            if (fPriorSigma[i] > 0.)
            {
                double u = (p[i] - fPriorMean[i]) / fPriorSigma[i];
                v += 0.5 * u * u;
            }
        return std::isfinite(v) ? v : kHuge;
    };

    // silence the RooFit progress messages
    auto &msg                  = RooMsgService::instance();
    RooFit::MsgLevel old_level = msg.globalKillBelow();
    if (fSettings.print_level <= 0) msg.setGlobalKillBelow(RooFit::WARNING);
    RooRandom::randomGenerator()->SetSeed(fSettings.seed);

    RooArgList vars;
    vector<std::unique_ptr<RooRealVar>> owned;
    for (size_t k = 0; k < nfree; k++)
    {
        size_t i = free[k];
        // unbounded: RooMultiVarGaussian::generateEvent redraws until the point is inside the ranges of the variables,
        // which never ends with a parameter at its limit and a wide proposal. The limits are applied by the posterior
        // (zero outside), so a proposal outside is simply rejected
        owned.emplace_back(new RooRealVar(Form("cx_par%zu", i), fNames[i].c_str(), fValues[i], -RooNumber::infinity(),
                                          RooNumber::infinity()));
        vars.add(*owned.back());
    }
    // proposal: multivariate Gaussian around the current point, covariance of the free parameters scaled by 2.38^2/d
    TMatrixDSym cov(nfree);
    bool has_cov = !fProposalCov.empty();
    for (size_t a = 0; a < nfree && has_cov; a++)
        if (!(fProposalCov[free[a] * n + free[a]] > 0.)) has_cov = false;
    for (size_t a = 0; a < nfree; a++)
        for (size_t b = 0; b < nfree; b++)
        {
            if (has_cov)
                cov(a, b) = fProposalCov[free[a] * n + free[b]];
            else if (a == b)
                cov(a, b) = pow((fMax[free[a]] - fMin[free[a]]) / 100., 2);
        }
    // a covariance from a fit with parameters at their limits can be singular: keep its diagonal then
    {
        TMatrixDSym test(cov);
        TDecompChol chol(test);
        if (!chol.Decompose())
        {
            for (size_t a = 0; a < nfree; a++)
                for (size_t b = 0; b < nfree; b++)
                    if (a != b) cov(a, b) = 0.;
            for (size_t a = 0; a < nfree; a++)
                if (!(cov(a, a) > 0.)) cov(a, a) = pow((fMax[free[a]] - fMin[free[a]]) / 100., 2);
        }
    }
    double scale = fSettings.proposal_scale > 0. ? fSettings.proposal_scale : 2.38 * 2.38 / nfree;
    cov *= scale;
    // a step wider than the range of a parameter (one the data hardly constrain, e.g. a tail) is almost always
    // rejected: limit each proposal width to a fifth of the range, keeping the correlations
    {
        vector<double> f(nfree, 1.);
        for (size_t a = 0; a < nfree; a++)
        {
            double sd = sqrt(cov(a, a)), cap = (fMax[free[a]] - fMin[free[a]]) / 5.;
            if (sd > cap) f[a] = cap / sd;
        }
        for (size_t a = 0; a < nfree; a++)
            for (size_t b = 0; b < nfree; b++) cov(a, b) *= f[a] * f[b];
    }

    RooStats::ProposalHelper helper;
    helper.SetVariables(vars);
    helper.SetCovMatrix(cov);
    helper.SetUniformFraction(0.); // uniform proposals drawn below, within the ranges (the variables are unbounded)
    helper.SetUpdateProposalParameters(true);
    helper.SetCacheSize(100);
    std::unique_ptr<RooStats::ProposalFunction> proposal(helper.GetProposalFunction());

    // Metropolis-Hastings with the RooStats proposal. The loop is ours: RooStats::MetropolisHastings starts the
    // chain at a random point of the ranges, far from the posterior with narrow peaks; here it starts at the
    // given parameter values (e.g. the maximum likelihood fit), so the burn-in only has to forget that point.
    std::unique_ptr<RooArgSet> xcur(static_cast<RooArgSet *>(RooArgSet(vars).snapshot()));
    std::unique_ptr<RooArgSet> xprop(static_cast<RooArgSet *>(RooArgSet(vars).snapshot()));
    vector<RooRealVar *> vcur(nfree), vprop(nfree);
    for (size_t k = 0; k < nfree; k++)
    {
        vcur[k]  = static_cast<RooRealVar *>(xcur->find(Form("cx_par%zu", free[k])));
        vprop[k] = static_cast<RooRealVar *>(xprop->find(Form("cx_par%zu", free[k])));
    }
    vector<double> cur(nfree), prop(nfree);
    for (size_t k = 0; k < nfree; k++) cur[k] = fValues[free[k]];
    double nll_cur = neglogpost(cur.data());
    if (nll_cur >= kHuge)
    {
        msg.setGlobalKillBelow(old_level);
        fError = "the likelihood cannot be evaluated at the starting point";
        return false;
    }

    auto full = [&](const vector<double> &xf) {
        vector<double> p = fValues;
        for (size_t k = 0; k < nfree; k++) p[free[k]] = xf[k];
        return p;
    };
    TRandom *rnd   = RooRandom::randomGenerator();
    long accepted  = 0;
    fNLLMin        = nll_cur;
    fBestPoint     = full(cur);
    bool new_point = true; // the current point is not stored yet
    for (int step = 0; step < fSettings.steps; step++)
    {
        // mixture of the Gaussian (symmetric) and of a uniform draw in the ranges (independent of the current point,
        // same density both ways inside the ranges): symmetric
        bool uniform = fSettings.uniform_frac > 0. && rnd->Rndm() < fSettings.uniform_frac;
        if (uniform)
            for (size_t k = 0; k < nfree; k++)
            {
                prop[k] = fMin[free[k]] + rnd->Rndm() * (fMax[free[k]] - fMin[free[k]]);
                vprop[k]->setVal(prop[k]);
            }
        else
        {
            proposal->Propose(*xprop, *xcur);
            for (size_t k = 0; k < nfree; k++) prop[k] = vprop[k]->getVal();
        }
        double nll_prop = neglogpost(prop.data());
        double log_a    = nll_cur - nll_prop;
        if (!uniform && !proposal->IsSymmetric(*xprop, *xcur))
            log_a += log(proposal->GetProposalDensity(*xcur, *xprop)) - log(proposal->GetProposalDensity(*xprop, *xcur));
        if (nll_prop < kHuge && (log_a >= 0. || log(rnd->Rndm()) < log_a))
        {
            cur     = prop;
            nll_cur = nll_prop;
            for (size_t k = 0; k < nfree; k++) vcur[k]->setVal(cur[k]);
            accepted++;
            new_point = true;
            if (nll_cur < fNLLMin)
            {
                fNLLMin    = nll_cur;
                fBestPoint = full(cur);
            }
        }
        if (step < fSettings.burn_in) continue;
        if (new_point)
        {
            fSamples.push_back(full(cur));
            fWeights.push_back(1.);
            new_point = false;
        } else
            fWeights.back() += 1.;
    }
    msg.setGlobalKillBelow(old_level);
    fAcceptance = fSettings.steps > 0 ? double(accepted) / fSettings.steps : 0.;
    if (fAcceptance < 0.005)
    {
        fError = Form("the chain hardly moved (acceptance %.2f%%): the fit is badly constrained, "
                      "check the parameters at their limits",
                      100. * fAcceptance);
        fSamples.clear();
        fWeights.clear();
        return false;
    }
    if (fSamples.empty())
    {
        fError = "no step left after the burn-in";
        return false;
    }
    return true;
#endif
}

double CXBayesianFitter::Quantile(vector<pair<double, double>> &vw, double q)
{
    if (vw.empty()) return 0.;
    sort(vw.begin(), vw.end());
    double total = 0.;
    for (auto &x : vw) total += x.second;
    double target = q * total, cum = 0.;
    for (auto &x : vw)
    {
        cum += x.second;
        if (cum >= target) return x.first;
    }
    return vw.back().first;
}

CXPosteriorSummary CXBayesianFitter::GetSummary(const function<double(const double *)> &g) const
{
    CXPosteriorSummary s;
    if (fSamples.empty()) return s;
    vector<pair<double, double>> vw;
    vw.reserve(fSamples.size());
    double sw = 0., sx = 0., sxx = 0.;
    for (size_t k = 0; k < fSamples.size(); k++)
    {
        double v = g(fSamples[k].data()), w = fWeights[k];
        vw.emplace_back(v, w);
        sw += w;
        sx += w * v;
        sxx += w * v * v;
    }
    s.mean   = sx / sw;
    s.sd     = sqrt(std::max(0., sxx / sw - s.mean * s.mean));
    s.median = Quantile(vw, 0.5);
    s.lo     = Quantile(vw, 0.5 * (1. - fSettings.cl));
    s.hi     = Quantile(vw, 0.5 * (1. + fSettings.cl));
    s.valid  = true;
    return s;
}

CXPosteriorSummary CXBayesianFitter::GetSummary(size_t i) const
{
    return GetSummary([i](const double *p) { return p[i]; });
}

vector<double> CXBayesianFitter::GetMeans() const
{
    vector<double> m(fValues.size(), 0.);
    for (size_t i = 0; i < m.size(); i++) m[i] = fFixed[i] ? fValues[i] : GetSummary(i).mean;
    return m;
}

vector<double> CXBayesianFitter::GetStdDevs() const
{
    vector<double> s(fValues.size(), 0.);
    for (size_t i = 0; i < s.size(); i++) s[i] = fFixed[i] ? 0. : GetSummary(i).sd;
    return s;
}

vector<double> CXBayesianFitter::GetCovariance() const
{
    size_t n = fValues.size();
    vector<double> cov(n * n, 0.);
    if (fSamples.empty()) return cov;
    vector<double> m = GetMeans();
    double sw        = 0.;
    for (size_t k = 0; k < fSamples.size(); k++)
    {
        double w = fWeights[k];
        sw += w;
        for (size_t i = 0; i < n; i++)
            for (size_t j = 0; j < n; j++) cov[i * n + j] += w * (fSamples[k][i] - m[i]) * (fSamples[k][j] - m[j]);
    }
    for (auto &c : cov) c /= sw;
    return cov;
}

void CXBayesianFitter::UpdateTF1(TF1 *f) const
{
    if (f == nullptr || fSamples.empty() || (size_t)f->GetNpar() != fValues.size()) return;
    vector<double> m = GetMeans(), s = GetStdDevs();
    f->SetParameters(m.data());
    f->SetParErrors(s.data());
}

CXBand CXBayesianFitter::GetBand(const CurveFunction &y, double xmin, double xmax, int n, int max_draws) const
{
    CXBand band;
    if (fSamples.empty() || n < 2 || !(xmax > xmin)) return band;

    // draws: systematic resampling of the weighted chain points
    vector<size_t> draws;
    double total = accumulate(fWeights.begin(), fWeights.end(), 0.);
    int ndraws   = std::max(1, max_draws);
    double step  = total / ndraws, next = 0.5 * step, cum = 0.;
    for (size_t k = 0; k < fSamples.size() && (int)draws.size() < ndraws; k++)
    {
        cum += fWeights[k];
        while (next < cum && (int)draws.size() < ndraws)
        {
            draws.push_back(k);
            next += step;
        }
    }

    vector<double> ys(draws.size());
    for (int i = 0; i < n; i++)
    {
        double x = xmin + (xmax - xmin) * i / (n - 1.);
        for (size_t d = 0; d < draws.size(); d++) ys[d] = y(x, fSamples[draws[d]].data());
        sort(ys.begin(), ys.end());
        auto q = [&](double p) { return ys[std::min(ys.size() - 1, (size_t)(p * (ys.size() - 1) + 0.5))]; };
        band.x.push_back(x);
        band.central.push_back(q(0.5));
        band.lo.push_back(q(0.5 * (1. - fSettings.cl)));
        band.hi.push_back(q(0.5 * (1. + fSettings.cl)));
    }
    return band;
}

CXBand CXBayesianFitter::GetBand(TF1 *f, double xmin, double xmax, int n, int max_draws) const
{
    if (f == nullptr) return {};
    return GetBand([f](double x, const double *p) { return f->EvalPar(&x, p); }, xmin, xmax, n, max_draws);
}

CXBand CXBayesianFitter::GetBand(const TFitResult &result, TF1 *f, double xmin, double xmax, int n, double cl)
{
    CXBand band;
    if (f == nullptr || n < 2 || !(xmax > xmin) || result.GetCovarianceMatrix().GetNrows() == 0) return band;
    vector<double> xs(n), ci(n);
    for (int i = 0; i < n; i++) xs[i] = xmin + (xmax - xmin) * i / (n - 1.);
    result.GetConfidenceIntervals(n, 1, 1, xs.data(), ci.data(), cl, false);
    const double *p = result.GetParams();
    for (int i = 0; i < n; i++)
    {
        double y = f->EvalPar(&xs[i], p);
        band.x.push_back(xs[i]);
        band.central.push_back(y);
        band.lo.push_back(y - ci[i]);
        band.hi.push_back(y + ci[i]);
    }
    return band;
}

TGraph *CXBayesianFitter::MakeBandGraph(const CXBand &band, const char *name)
{
    if (band.Empty()) return nullptr;
    size_t n = band.x.size();
    auto *g  = new TGraph(2 * n);
    g->SetName(name);
    for (size_t i = 0; i < n; i++)
    {
        g->SetPoint(i, band.x[i], band.hi[i]);
        g->SetPoint(2 * n - 1 - i, band.x[i], band.lo[i]);
    }
    return g;
}
