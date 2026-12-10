/********************************************************************************
 *   Bayesian inference fitter (Metropolis-Hastings, RooStats proposal)         *
 *                                                                              *
 *   This software is governed by the CeCILL-B license under French law.       *
 ********************************************************************************/

#include "CXBayesianFitter.h"

#include <algorithm>
#include <deque>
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
#include "TCanvas.h"
#include "TColor.h"
#include "TF1.h"
#include "TGaxis.h"
#include "THLimitsFinder.h"
#include "TLatex.h"
#include "TLine.h"
#include "TPad.h"
#include "TROOT.h"
#include "TStyle.h"
#include "TH1D.h"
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
    fTraceSteps.clear();
    fTracePoints.clear();
    fDerivedNames.clear();
    fDerivedValues.clear();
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
    fTraceSteps.push_back(0);
    fTracePoints.push_back(fBestPoint);
    for (int step = 0; step < fSettings.steps; step++)
    {
        if (fSettings.stop && fSettings.stop->load(std::memory_order_relaxed))
        {
            msg.setGlobalKillBelow(old_level);
            ResetResults();
            fError = "stopped";
            return false;
        }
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
            fTraceSteps.push_back(step);
            fTracePoints.push_back(full(cur));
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

CXPosteriorSummary CXBayesianFitter::AddDerivedQuantity(const string &name, const function<double(const double *)> &g)
{
    vector<double> values;
    values.reserve(fSamples.size());
    for (auto &p : fSamples) values.push_back(g(p.data()));
    size_t k = 0;
    // same order as the samples: the summary reads the stored values
    CXPosteriorSummary s = GetSummary([&values, &k](const double *) { return values[k++]; });
    if (s.valid)
    {
        fDerivedNames.push_back(name);
        fDerivedValues.push_back(std::move(values));
    }
    return s;
}

TCanvas *CXBayesianFitter::DrawDiagnostics(const char *name, const char *title) const
{
    return DrawDiagnostics(std::vector<const CXBayesianFitter *>{this}, name, title);
}

TCanvas *CXBayesianFitter::DrawDiagnostics(const std::vector<const CXBayesianFitter *> &fitters, const char *name,
                                           const char *title)
{
    // every free parameter and derived quantity of each fitter: trace (step graph) and posterior
    struct Quantity
    {
        string name;
        vector<double> steps, vals;      ///< trace, burn-in included for the parameters
        vector<pair<double, double>> vw; ///< posterior samples (value, weight)
        CXPosteriorSummary s;
        double cl = 0.6827;
    };
    struct Row
    {
        string title;
        vector<pair<const Quantity *, int>> members; ///< quantity and its position in the group
        double burn_in = 0.;
    };
    std::deque<Quantity> all; // stable addresses
    vector<Row> rows;
    double nsteps = 0.;
    size_t ncol   = 1; // posterior columns
    for (const CXBayesianFitter *f : fitters)
    {
        if (f == nullptr || !f->HasResult()) continue;
        const double fsteps = f->fSettings.steps;
        nsteps              = std::max(nsteps, fsteps);
        const size_t first  = all.size();
        for (size_t i = 0; i < f->fValues.size(); i++)
        {
            if (f->fFixed[i]) continue;
            Quantity q;
            q.name = f->fNames[i].empty() ? Form("p%zu", i) : f->fNames[i];
            for (size_t t = 0; t < f->fTracePoints.size(); t++)
            {
                double end = t + 1 < f->fTraceSteps.size() ? f->fTraceSteps[t + 1] : fsteps;
                q.steps.push_back(f->fTraceSteps[t]);
                q.vals.push_back(f->fTracePoints[t][i]);
                q.steps.push_back(end);
                q.vals.push_back(f->fTracePoints[t][i]);
            }
            for (size_t k = 0; k < f->fSamples.size(); k++) q.vw.emplace_back(f->fSamples[k][i], f->fWeights[k]);
            q.s  = f->GetSummary(i);
            q.cl = f->fSettings.cl;
            all.push_back(std::move(q));
        }
        for (size_t d = 0; d < f->fDerivedNames.size(); d++)
        {
            Quantity q;
            q.name      = f->fDerivedNames[d];
            double step = f->fSettings.burn_in;
            for (size_t k = 0; k < f->fSamples.size(); k++)
            {
                q.steps.push_back(step);
                q.vals.push_back(f->fDerivedValues[d][k]);
                step += f->fWeights[k];
                q.steps.push_back(step);
                q.vals.push_back(f->fDerivedValues[d][k]);
                q.vw.emplace_back(f->fDerivedValues[d][k], f->fWeights[k]);
            }
            size_t k         = 0;
            const auto &vals = f->fDerivedValues[d];
            q.s              = f->GetSummary([&vals, &k](const double *) { return vals[k++]; });
            q.cl             = f->fSettings.cl;
            all.push_back(std::move(q));
        }
        // rows: each member keeps its position in its group (colour, band and posterior column), so that the same
        // role has the same place in every row even when a quantity is missing (fixed parameter)
        if (f->fDiagGroups.empty())
            for (size_t k = first; k < all.size(); k++) rows.push_back({all[k].name, {{&all[k], 0}}, double(f->fSettings.burn_in)});
        else
            for (auto &g : f->fDiagGroups)
            {
                Row row{g.first, {}, double(f->fSettings.burn_in)};
                for (size_t j = 0; j < g.second.size(); j++)
                    for (size_t k = first; k < all.size(); k++)
                        if (all[k].name == g.second[j]) row.members.push_back({&all[k], int(j)});
                if (row.members.empty()) continue;
                ncol = std::max(ncol, g.second.size());
                rows.push_back(std::move(row));
            }
    }
    if (rows.empty()) return nullptr;

    // colours of the quantities of a row: dark (trace, axis, histogram line) and light (burn-in, histogram fill)
    const vector<pair<int, int>> colors = {{TColor::GetColor("#1f5fbf"), TColor::GetColor("#b9d3f0")},
                                           {TColor::GetColor("#d9480f"), TColor::GetColor("#f8c9a8")},
                                           {TColor::GetColor("#2b8a3e"), TColor::GetColor("#b7e0c0")},
                                           {TColor::GetColor("#862e9c"), TColor::GetColor("#dcc2e6")},
                                           {TColor::GetColor("#8a6d00"), TColor::GetColor("#e8dca0")}};
    // value and error with the precision of the error
    auto fmt = [](double v, double sd) -> string {
        int dec = sd > 0. ? std::max(0, 1 - int(std::floor(std::log10(sd)))) : 4;
        return Form("%.*f #pm %.*f", dec, v, dec, sd);
    };
    auto fmt1 = [](double v, double sd) -> string {
        int dec = sd > 0. ? std::max(0, 1 - int(std::floor(std::log10(sd)))) : 4;
        return Form("%.*f", dec, v);
    };

    if (auto *old = gROOT->GetListOfCanvases()->FindObject(name)) delete old;
    const int nrows   = rows.size();
    // traces ~756 px wide, at least ~200 px per posterior column (more columns: a wider window)
    const int width   = std::max(1350, 756 + 200 * int(ncol));
    const int height  = std::min(std::max(190 * nrows + 30, 420), 1000);
    auto *c           = new TCanvas(name, title, width, height);
    const double rowh = (1. - 30. / height) / nrows; // fraction of the canvas per row, 30 px more for the step axis
    const double xsplit = 756. / width;              // traces | posteriors
    const double axis_px = 58.;                      // width taken by one vertical axis

    for (int k = 0; k < nrows; k++)
    {
        const auto &members = rows[k].members;
        const double burn_in = rows[k].burn_in;
        const bool last     = (k == nrows - 1);
        double y1 = last ? 0. : 1. - (k + 1) * rowh, y2 = 1. - k * rowh;
        double padpx   = (y2 - y1) * height;
        double tmargin = 22. / padpx, bmargin = last ? 35. / padpx : 6. / padpx;
        double tsize   = 12. / padpx; // text size: ~12 px whatever the number of rows

        // ---- traces: one frame in [0, 1], each quantity mapped on it with its own axis (left, right, left, ...)
        c->cd();
        auto *pt = new TPad(Form("%s_trace%d", name, k), "", 0., y1, xsplit, y2);
        double padw  = xsplit * width;
        // all the axes on the left, on one line: each spans its own band (same frame in every row: the steps line up)
        double lmarg = (axis_px + 6.) / padw, rmarg = 30. / padw;
        pt->SetLeftMargin(lmarg);
        pt->SetRightMargin(rmarg);
        pt->SetTopMargin(tmargin);
        pt->SetBottomMargin(bmargin);
        pt->Draw();
        pt->cd();
        TH1F *frame = pt->DrawFrame(0., 0., nsteps, 1.);
        frame->GetXaxis()->SetTitle(last ? "MCMC step" : "");
        frame->GetXaxis()->SetLabelSize(last ? tsize : 0.);
        frame->GetXaxis()->SetTitleSize(tsize);
        frame->GetYaxis()->SetLabelSize(0.);
        frame->GetYaxis()->SetTickLength(0.);

        // user x of a pad NDC x (for the axes outside the frame)
        auto xuser = [&](double xndc) { return (xndc - lmarg) / (1. - lmarg - rmarg) * nsteps; };
        for (auto &mem : members)
        {
            const Quantity &q = *mem.first;
            const int m       = mem.second;
            int dark = colors[m % colors.size()].first, light = colors[m % colors.size()].second;
            double lo = *std::min_element(q.vals.begin(), q.vals.end());
            double hi = *std::max_element(q.vals.begin(), q.vals.end());
            double d  = hi - lo;
            if (d <= 0.) d = std::max(std::fabs(lo) * 1e-3, 1e-9);
            lo -= 0.05 * d;
            hi += 0.05 * d;
            // own band of the frame (role order from the top), slightly overlapping the next one
            const double band_h = 1. / ncol, gap = 0.08 * band_h;
            const double b_hi = 1. - m * band_h, b_lo = b_hi - band_h + gap;
            vector<double> y(q.vals.size());
            for (size_t t = 0; t < y.size(); t++) y[t] = b_lo + (b_hi - b_lo) * (q.vals[t] - lo) / (hi - lo);

            // burn-in (light) and kept chain (dark)
            long split = std::lower_bound(q.steps.begin(), q.steps.end(), burn_in) - q.steps.begin();
            if (split > 0)
            {
                int nb   = std::min<long>(split + 1, q.steps.size()); // joins the kept chain
                auto *gb = new TGraph(nb, q.steps.data(), y.data());
                gb->SetLineColor(light);
                gb->SetBit(kCanDelete);
                gb->Draw("L");
            }
            if (split < (long)q.steps.size())
            {
                auto *gp = new TGraph(q.steps.size() - split, q.steps.data() + split, y.data() + split);
                gp->SetLineColor(dark);
                gp->SetBit(kCanDelete);
                gp->Draw("L");
            }

            // axis on the left edge of the frame, over the quantity's band only
            const bool left = true;
            double xn       = lmarg;
            double xa  = xuser(xn);
            // round tick values (TGaxis does not find them when the range is small compared with the values):
            // axis drawn from the first to the last round value inside [lo, hi], without optimisation
            double bl = 0., bh = 0., bw = 0.;
            int nb    = 0;
            THLimitsFinder::Optimize(lo, hi, ncol > 1 ? 4 : 5, bl, bh, nb, bw, "");
            TGaxis *axis = nullptr;
            if (bw > 0.)
            {
                double first = std::ceil(lo / bw - 1e-9) * bw, last = std::floor(hi / bw + 1e-9) * bw;
                int nt       = int(std::lround((last - first) / bw));
                if (nt >= 1)
                {
                    auto ymap = [&](double v) { return b_lo + (b_hi - b_lo) * (v - lo) / (hi - lo); };
                    axis = new TGaxis(xa, ymap(first), xa, ymap(last), first, last, nt + 500, left ? "N" : "+LN");
                }
            }
            if (axis == nullptr) axis = new TGaxis(xa, b_lo, xa, b_hi, lo, hi, 504, left ? "" : "+L");
            axis->SetLineColor(dark);
            axis->SetLabelColor(dark);
            axis->SetLabelSize(tsize);
            axis->SetLabelFont(42);
            axis->SetLabelOffset(0.008);
            axis->SetTickSize(0.015);
            axis->SetMaxDigits(6);
            axis->SetBit(kCanDelete);
            axis->Draw();
        }
        if (burn_in > 0.)
        {
            auto *l = new TLine(burn_in, 0., burn_in, 1.);
            l->SetLineStyle(2);
            l->SetLineColor(kGray + 2);
            l->SetBit(kCanDelete);
            l->Draw();
        }
        // title and colour legend above the frame
        string head = "#bf{" + rows[k].title + "}";
        for (auto &mem : members)
            head += Form("   #color[%d]{%s}", colors[mem.second % colors.size()].first, mem.first->name.c_str());
        auto *lab = new TLatex(lmarg, 1. - 0.75 * tmargin, head.c_str());
        lab->SetNDC();
        lab->SetTextSize(tsize * 1.05);
        lab->SetTextFont(42);
        lab->SetBit(kCanDelete);
        lab->Draw();

        // ---- posteriors, one column per quantity
        double colw = (1. - xsplit) / ncol;
        for (auto &mem : members)
        {
            const Quantity &q = *mem.first;
            const int m       = mem.second;
            int dark = colors[m % colors.size()].first, light = colors[m % colors.size()].second;
            // histogram range: 0.5% - 99.5% quantiles (a few outliers would squeeze it)
            auto vw     = q.vw;
            double pmin = Quantile(vw, 0.005), pmax = Quantile(vw, 0.995);
            double d = pmax - pmin;
            if (d <= 0.) d = std::max(std::fabs(pmin) * 1e-3, 1e-9);
            pmin -= 0.05 * d;
            pmax += 0.05 * d;

            c->cd();
            auto *ph = new TPad(Form("%s_post%d_%d", name, k, m), "", xsplit + m * colw, y1, xsplit + (m + 1) * colw, y2);
            double ptop  = 34. / padpx; // two lines of text
            double psize = 12. / std::min(padpx, colw * width); // ROOT text sizes are fractions of the smaller side
            ph->SetTopMargin(ptop);
            ph->SetBottomMargin(std::max(bmargin, 24. / padpx)); // every posterior shows its axis
            ph->SetLeftMargin(0.13);  // room for the first label
            ph->SetRightMargin(0.11); // room for the last label and the x10^n of the axis
            ph->Draw();
            ph->cd();
            auto *h = new TH1D(Form("%s_h%d_%d", name, k, m), "", 50, pmin, pmax);
            h->SetDirectory(nullptr);
            h->SetStats(false);
            for (auto &p : q.vw) h->Fill(p.first, p.second);
            h->SetLineColor(dark);
            h->SetFillColor(light);
            h->SetFillStyle(1001);
            h->GetXaxis()->SetLabelSize(psize);
            h->GetXaxis()->SetLabelColor(dark);
            h->GetXaxis()->SetAxisColor(dark);
            h->GetXaxis()->SetNdivisions(503); // long values (e.g. 1173.3385) need the room
            h->GetXaxis()->SetLabelOffset(0.01);
            h->GetYaxis()->SetLabelSize(0.);
            h->GetYaxis()->SetTickLength(0.);
            h->SetBit(kCanDelete);
            // round tick values chosen here: with 3 divisions TGaxis often finds none and labels the raw
            // range ends (e.g. -210310.2); at most 4 labels so long values fit
            double xbl = 0., xbh = 0., xbw = 0.;
            int xnb    = 0;
            THLimitsFinder::Optimize(pmin, pmax, 4, xbl, xbh, xnb, xbw, "");
            double xfirst = 0., xlast = 0.;
            int xnt       = 0;
            if (xbw > 0.)
            {
                for (int tries = 0; tries < 3; ++tries)
                {
                    xfirst = std::ceil(pmin / xbw - 1e-9) * xbw;
                    xlast  = std::floor(pmax / xbw + 1e-9) * xbw;
                    xnt    = int(std::lround((xlast - xfirst) / xbw));
                    if (xnt <= 3) break;
                    xbw *= 2.;
                }
            }
            const bool own_xaxis = xbw > 0. && xnt >= 1 && xnt <= 3;
            if (own_xaxis)
            {
                h->GetXaxis()->SetLabelSize(0.);
                h->GetXaxis()->SetTickLength(0.);
            }
            h->Draw("hist");
            if (own_xaxis)
            {
                auto *xaxis = new TGaxis(xfirst, 0., xlast, 0., xfirst, xlast, xnt + 500, "N");
                xaxis->SetLineColor(dark);
                xaxis->SetLabelColor(dark);
                xaxis->SetLabelSize(psize);
                xaxis->SetLabelFont(42);
                xaxis->SetLabelOffset(0.01);
                xaxis->SetTickSize(0.03);
                xaxis->SetBit(kCanDelete);
                xaxis->Draw();
            }
            double ymax = h->GetMaximum();
            auto vline  = [&](double x, int style) {
                auto *l = new TLine(x, 0., x, ymax);
                l->SetLineColor(kBlack);
                l->SetLineStyle(style);
                l->SetLineWidth(2);
                l->SetBit(kCanDelete);
                l->Draw();
            };
            vline(q.s.mean, 1);
            vline(q.s.lo, 2);
            vline(q.s.hi, 2);
            auto *t1 = new TLatex(0.13, 1. - 0.42 * ptop, Form("#color[%d]{#bf{%s}}  %s", dark, q.name.c_str(),
                                                               fmt(q.s.mean, q.s.sd).c_str()));
            auto *t2 = new TLatex(0.13, 1. - 0.88 * ptop, Form("[%s, %s] (%.4g%%)", fmt1(q.s.lo, q.s.sd).c_str(),
                                                               fmt1(q.s.hi, q.s.sd).c_str(), 100. * q.cl));
            for (auto *t : {t1, t2})
            {
                t->SetNDC();
                t->SetTextSize(psize);
                t->SetTextFont(42);
                t->SetBit(kCanDelete);
                t->Draw();
            }
        }
    }
    c->cd();
    c->Update();
    return c;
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
