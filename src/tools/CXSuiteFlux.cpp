/********************************************************************************
 *   Beam flux of the runs of an analysis suite (see CXSuiteFlux.h)             *
 *                                                                              *
 *   This software is governed by the CeCILL-B license under French law.       *
 ********************************************************************************/

#include "CXSuiteFlux.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <memory>
#include <sstream>

#include "Math/ProbFuncMathCore.h"
#include "Math/QuantFuncMathCore.h"
#include "TCanvas.h"
#include "TF1.h"
#include "TFitResult.h"
#include "TMatrixDSym.h"
#include "TDirectory.h"
#include "TGraph.h"
#include "TGraphErrors.h"
#include "TH1F.h"
#include "TLatex.h"
#include "TLegend.h"
#include "TLine.h"
#include "TROOT.h"
#include "TColor.h"
#include "TFile.h"
#include "TH1D.h"
#include "TH2.h"
#include "TMatrixD.h"
#include "TParameter.h"
#include "TRandom3.h"
#include "TSystem.h"

#include "CXBayesianFitter.h"

using namespace std;

const char *CXFlux::kDirectory   = "flux";
const char *CXFlux::kBeamShape   = "beam_shape";
const char *CXFlux::kBeamShapeFit  = "beam_shape_fit";
const char *CXFlux::kBeamShapeUsed = "beam_shape_used";
const char *CXFlux::kGammaPerKeV = "gamma_per_keV";
const char *CXFlux::kGammaPerKeVs = "gamma_per_keV_s";

// ====================================================================== corrections

bool CXFluxAbsorber::Length(double e, double &length, double &err, bool *out_of_range) const
{
    if (out_of_range) *out_of_range = false;
    vector<CXFluxAttenuationLength> t;
    for (auto &l : lengths)
        if (l.length > 0. && l.energy >= 0.) t.push_back(l);
    if (t.empty()) return false;
    sort(t.begin(), t.end(), [](const CXFluxAttenuationLength &a, const CXFluxAttenuationLength &b) { return a.energy < b.energy; });
    auto rel = [](const CXFluxAttenuationLength &l) { return l.error / l.length; };
    if (t.size() == 1 || e <= t.front().energy || e >= t.back().energy)
    {
        const auto &l = (t.size() == 1 || e <= t.front().energy) ? t.front() : t.back();
        if (out_of_range && t.size() > 1 && (e < t.front().energy || e > t.back().energy)) *out_of_range = true;
        length = l.length;
        err    = l.error;
        return true;
    }
    size_t i = 1;
    while (t[i].energy < e) i++;
    const auto &a = t[i - 1], &b = t[i];
    // log-log interpolation (attenuation varies as a power of the energy), linear when an energy is 0
    double f = (a.energy > 0.) ? log(e / a.energy) / log(b.energy / a.energy) : (e - a.energy) / (b.energy - a.energy);
    length   = (a.energy > 0.) ? exp(log(a.length) + f * (log(b.length) - log(a.length))) : a.length + f * (b.length - a.length);
    err      = length * (rel(a) + f * (rel(b) - rel(a)));
    return true;
}

bool CXFluxCalibration::Efficiency(double e, double &eff, double &err, bool *out_of_range) const
{
    if (out_of_range) *out_of_range = false;
    if (efficiency.empty()) return false;
    vector<CXFluxEfficiencyPoint> t = efficiency;
    sort(t.begin(), t.end(), [](const CXFluxEfficiencyPoint &a, const CXFluxEfficiencyPoint &b) { return a.energy < b.energy; });
    if (t.size() == 1 || e <= t.front().energy || e >= t.back().energy)
    {
        const auto &p = (t.size() == 1 || e <= t.front().energy) ? t.front() : t.back();
        if (out_of_range && t.size() > 1 && (e < t.front().energy || e > t.back().energy)) *out_of_range = true;
        eff = p.value;
        err = p.error;
        return true;
    }
    size_t i = 1;
    while (t[i].energy < e) i++;
    const auto &a = t[i - 1], &b = t[i];
    double f      = (e - a.energy) / (b.energy - a.energy);
    eff           = a.value + f * (b.value - a.value);
    err           = a.error + f * (b.error - a.error);
    return true;
}

double CXFluxCalibration::Transmission(double e, double *rel_err, string *warning) const
{
    double mu = 0., var = 0.; // sum x / lambda and its variance
    for (auto &a : absorbers)
    {
        double l = 0., le = 0.;
        bool out = false;
        if (!a.Length(e, l, le, &out))
        {
            if (warning) *warning += Form("%s has no attenuation length: ignored\n", a.name.c_str());
            continue;
        }
        if (out && warning)
            *warning += Form("%s: %.1f keV is outside its attenuation-length table, the nearest value is used\n",
                             a.name.c_str(), e);
        double r = a.thickness / l;
        mu += r;
        double rx = a.thickness > 0. ? a.thickness_err / a.thickness : 0., rl = le / l;
        var += r * r * (rx * rx + rl * rl);
    }
    if (rel_err) *rel_err = sqrt(var); // d(ln T) = d(mu)
    return exp(-mu);
}

CXPosterior CXPosterior::Of(vector<double> &v, double cl)
{
    CXPosterior p;
    p.cl      = cl;
    p.samples = (int)v.size();
    if (v.empty()) return p;
    double s = 0., s2 = 0.;
    for (double x : v) s += x;
    p.mean = s / v.size();
    for (double x : v) s2 += (x - p.mean) * (x - p.mean);
    p.sd = v.size() > 1 ? sqrt(s2 / (v.size() - 1)) : 0.;
    auto q = [&](double f) {
        size_t k = min(v.size() - 1, (size_t)(f * (v.size() - 1) + 0.5));
        nth_element(v.begin(), v.begin() + k, v.end());
        return v[k];
    };
    p.median = q(0.5);
    p.lo     = q(0.5 * (1. - cl));
    p.hi     = q(0.5 * (1. + cl));
    return p;
}

namespace
{
//! Draw of a positive quantity: Gaussian likelihood x +- s times a flat prior on x > 0 (exact when s = 0)
double PositiveDraw(TRandom3 &rng, double x, double s)
{
    if (!(s > 0.)) return x;
    for (int i = 0; i < 100000; i++)
    {
        double v = rng.Gaus(x, s);
        if (v > 0.) return v;
    }
    return fabs(rng.Gaus(0., s)); // x far below 0 (not reached with valid inputs)
}

//! Draw of a fraction: Gaussian likelihood x +- s times a flat prior on 0 < x <= 1 (exact when s = 0)
double FractionDraw(TRandom3 &rng, double x, double s)
{
    if (!(s > 0.)) return x;
    for (int i = 0; i < 100000; i++)
    {
        double v = rng.Gaus(x, s);
        if (v > 0. && v <= 1.) return v;
    }
    return min(1., max(x, 1e-12));
}

//! Interpolation of a table at fixed energies: the two entries around each energy and the fraction between them
//! (only the table values are drawn). Outside the table: the nearest entry
struct Interp
{
    size_t a = 0, b = 0;
    double f    = 0.;
    bool loglog = false;
};
template <class P> vector<Interp> MakeInterp(const vector<P> &t, const vector<double> &energies, bool loglog)
{
    vector<Interp> out;
    for (double e : energies)
    {
        Interp I;
        if (t.size() == 1 || e <= t.front().energy)
            I.a = I.b = 0;
        else if (e >= t.back().energy)
            I.a = I.b = t.size() - 1;
        else
        {
            size_t i = 1;
            while (t[i].energy < e) i++;
            I.a      = i - 1;
            I.b      = i;
            I.loglog = loglog && t[I.a].energy > 0.;
            I.f      = I.loglog ? log(e / t[I.a].energy) / log(t[I.b].energy / t[I.a].energy)
                                : (e - t[I.a].energy) / (t[I.b].energy - t[I.a].energy);
        }
        out.push_back(I);
    }
    return out;
}

//! Posterior draws of the transmission at fixed energies (see CXSuiteFlux.h): thicknesses independent, the
//! attenuation-length table of an absorber shifted as a whole (systematic errors), log-log interpolation
class TransmissionModel
{
    struct Abs
    {
        double x = 0., xe = 0.;
        vector<CXFluxAttenuationLength> t;
        vector<Interp> at;
    };
    vector<Abs> fAbs;
    size_t fN = 0;
    vector<double> fMu, fLam, fLog;

  public:
    TransmissionModel(const CXFluxCalibration &cal, const vector<double> &energies) : fN(energies.size())
    {
        for (auto &a : cal.absorbers)
        {
            Abs A;
            A.x  = a.thickness;
            A.xe = a.thickness_err;
            for (auto &l : a.lengths)
                if (l.length > 0. && l.energy >= 0.) A.t.push_back(l);
            if (A.t.empty()) continue; // no attenuation length: ignored (as Transmission)
            sort(A.t.begin(), A.t.end(),
                 [](const CXFluxAttenuationLength &p, const CXFluxAttenuationLength &q) { return p.energy < q.energy; });
            A.at = MakeInterp(A.t, energies, true);
            fAbs.push_back(std::move(A));
        }
        fMu.resize(fN);
    }
    bool Empty() const { return fAbs.empty(); }
    void Draw(TRandom3 &rng, vector<double> &T)
    {
        T.resize(fN);
        fill(fMu.begin(), fMu.end(), 0.);
        for (auto &A : fAbs)
        {
            double x = PositiveDraw(rng, A.x, A.xe);
            // one standard-normal shift z for the whole table, truncated so that every length stays positive
            double z = 0.;
            for (int tries = 0; tries < 100000; tries++)
            {
                z       = rng.Gaus(0., 1.);
                bool ok = true;
                for (auto &l : A.t)
                    if (!(l.length + z * l.error > 0.)) ok = false;
                if (ok) break;
            }
            fLam.resize(A.t.size());
            fLog.resize(A.t.size());
            for (size_t j = 0; j < A.t.size(); j++)
            {
                fLam[j] = max(A.t[j].length + z * A.t[j].error, 1e-300);
                fLog[j] = log(fLam[j]);
            }
            for (size_t i = 0; i < fN; i++)
            {
                const auto &I = A.at[i];
                double l      = I.a == I.b ? fLam[I.a]
                                : I.loglog ? exp(fLog[I.a] + I.f * (fLog[I.b] - fLog[I.a]))
                                           : fLam[I.a] + I.f * (fLam[I.b] - fLam[I.a]);
                fMu[i] += x / l;
            }
        }
        for (size_t i = 0; i < fN; i++) T[i] = exp(-fMu[i]);
    }
};

//! Posterior draws of the efficiency of the reference detector at fixed energies: each point of the table drawn
//! independently (Gaussian likelihood, flat prior on ]0, 1]), then the linear interpolation of the drawn points.
//! Without a table: 1
class EfficiencyModel
{
    vector<CXFluxEfficiencyPoint> fT;
    vector<Interp> fAt;
    size_t fN = 0;
    vector<double> fV;

  public:
    EfficiencyModel(const CXFluxCalibration &cal, const vector<double> &energies) : fN(energies.size())
    {
        fT = cal.efficiency;
        sort(fT.begin(), fT.end(), [](const CXFluxEfficiencyPoint &p, const CXFluxEfficiencyPoint &q) { return p.energy < q.energy; });
        if (!fT.empty()) fAt = MakeInterp(fT, energies, false);
    }
    bool Empty() const { return fT.empty(); }
    void Draw(TRandom3 &rng, vector<double> &eff)
    {
        eff.assign(fN, 1.);
        if (fT.empty()) return;
        fV.resize(fT.size());
        for (size_t j = 0; j < fT.size(); j++) fV[j] = FractionDraw(rng, fT[j].value, fT[j].error);
        for (size_t i = 0; i < fN; i++)
        {
            const auto &I = fAt[i];
            eff[i]        = I.a == I.b ? fV[I.a] : fV[I.a] + I.f * (fV[I.b] - fV[I.a]);
        }
    }
};
} // namespace

void CXFluxCalibration::SampleTransmission(const vector<double> &energies, int n,
                                           const function<void(const vector<double> &)> &per_draw, unsigned seed) const
{
    TransmissionModel model(*this, energies);
    TRandom3 rng(seed);
    vector<double> T;
    for (int k = 0; k < n; k++)
    {
        model.Draw(rng, T);
        per_draw(T);
    }
}

CXPosterior CXFluxCalibration::TransmissionPosterior(double e, int n, double cl) const
{
    vector<double> draws;
    draws.reserve(n);
    SampleTransmission({e}, n, [&](const vector<double> &T) { draws.push_back(T[0]); });
    return CXPosterior::Of(draws, cl);
}

void CXFluxCalibration::SampleEfficiency(const vector<double> &energies, int n,
                                         const function<void(const vector<double> &)> &per_draw, unsigned seed) const
{
    EfficiencyModel model(*this, energies);
    TRandom3 rng(seed);
    vector<double> eff;
    for (int k = 0; k < n; k++)
    {
        model.Draw(rng, eff);
        per_draw(eff);
    }
}

CXPosterior CXFluxCalibration::EfficiencyPosterior(double e, int n, double cl) const
{
    vector<double> draws;
    draws.reserve(n);
    SampleEfficiency({e}, n, [&](const vector<double> &v) { draws.push_back(v[0]); });
    return CXPosterior::Of(draws, cl);
}

// ====================================================================== calibration

int CXFluxCalibration::SegmentOf(double e) const
{
    for (size_t i = 0; i < segments.size(); i++)
    {
        const auto &s = segments[i];
        bool last     = (i + 1 == segments.size());
        if (e >= s.emin && (e < s.emax || (last && e <= s.emax))) return (int)i;
    }
    // the upper edge of a segment also belongs to it when no other segment starts there
    for (size_t i = 0; i < segments.size(); i++)
        if (e >= segments[i].emin && e <= segments[i].emax) return (int)i;
    return -1;
}

bool CXFluxCalibration::Fit(string &messages, vector<shared_ptr<CXBayesianFitter>> *samplers)
{
    ostringstream msg;
    bool ok = true;
    if (samplers) samplers->assign(segments.size(), nullptr);
    if (segments.empty())
    {
        messages = "No segment defined: add at least one energy range (min, max, degree)";
        return false;
    }
    bool bayes = (fit.method == "bayesian");
    if (bayes && !CXBayesianFitter::IsAvailable())
    {
        msg << "Bayesian fit not available (cubix built without RooStats): least-squares fit\n";
        bayes = false;
    }
    const double cl = (fit.cl > 0. && fit.cl < 1.) ? fit.cl : 0.6827;
    for (size_t is = 0; is < segments.size(); is++)
    {
        auto &s    = segments[is];
        s.fitted   = false;
        s.bayesian = false;
        s.params.clear();
        s.cov.clear();
        s.band_e.clear();
        s.band_lo.clear();
        s.band_hi.clear();
        s.chi2       = 0.;
        s.ndf        = 0;
        s.acceptance = 0.;
        s.band_cl    = cl;
        string name  = s.label.empty() ? Form("segment %zu", is + 1) : s.label;

        vector<const CXFluxCalPoint *> pts;
        for (auto &p : points)
            if (SegmentOf(p.energy) == (int)is) pts.push_back(&p);
        s.npoints  = (int)pts.size();
        s.nassumed = (int)count_if(pts.begin(), pts.end(), [](const CXFluxCalPoint *p) { return !(p->error > 0.); });
        const int np = s.degree + 1;
        if (s.degree < 0 || (int)pts.size() < np)
        {
            msg << name << ": " << pts.size() << " point(s) for a polynomial of degree " << s.degree
                << " (at least " << np << " needed), not fitted\n";
            ok = false;
            continue;
        }
        if (any_of(pts.begin(), pts.end(), [](const CXFluxCalPoint *p) { return !(p->Sigma() > 0.); }))
        {
            msg << name << ": a point has a null value and no error, not fitted\n";
            ok = false;
            continue;
        }

        // ---- weighted least squares (the starting point and proposal of the MCMC): A^T W A p = A^T W y, x = E/1000
        TMatrixD ata(np, np);
        TMatrixD aty(np, 1);
        for (auto *p : pts)
        {
            double x = p->energy / 1000., w = 1. / (p->Sigma() * p->Sigma());
            vector<double> f(np, 1.);
            for (int k = 1; k < np; k++) f[k] = f[k - 1] * x;
            for (int a = 0; a < np; a++)
            {
                aty(a, 0) += w * f[a] * p->value;
                for (int b = 0; b < np; b++) ata(a, b) += w * f[a] * f[b];
            }
        }
        double det = 0.;
        TMatrixD inv(ata);
        inv.Invert(&det);
        if (!std::isfinite(det) || det == 0.)
        {
            msg << name << ": singular fit (points at the same energy?), not fitted\n";
            ok = false;
            continue;
        }
        TMatrixD par = inv * aty;
        s.params.resize(np);
        s.cov.resize(np * np);
        for (int a = 0; a < np; a++)
        {
            s.params[a] = par(a, 0);
            for (int b = 0; b < np; b++) s.cov[a * np + b] = inv(a, b);
        }
        s.ndf    = (int)pts.size() - np;
        s.fitted = true;

        // ---- Bayesian: MCMC of the posterior (flat priors), started at the least-squares result
        const double xlo = s.emin / 1000., xhi = s.emax / 1000.;
        if (bayes)
        {
            TGraphErrors g((int)pts.size());
            for (size_t k = 0; k < pts.size(); k++)
            {
                g.SetPoint((int)k, pts[k]->energy / 1000., pts[k]->value);
                g.SetPointError((int)k, 0., pts[k]->Sigma());
            }
            const double eps = 1e-6 * max(1., xhi - xlo);
            TF1 f(Form("cx_fluxcal_%zu", is), Form("pol%d", s.degree), xlo - eps, xhi + eps, TF1::EAddToList::kNo);
            for (int a = 0; a < np; a++)
            {
                f.SetParameter(a, s.params[a]);
                f.SetParError(a, sqrt(max(0., inv(a, a))));
                f.SetParName(a, Form("p%d", a));
            }
            auto sampler = make_shared<CXBayesianFitter>();
            auto &st     = sampler->GetSettings();
            st.steps     = max(100, fit.steps);
            st.burn_in   = min(max(0, fit.burn_in), st.steps / 2);
            st.cl        = cl;
            TMatrixDSym cov(np);
            for (int a = 0; a < np; a++)
                for (int b = 0; b < np; b++) cov(a, b) = inv(a, b);
            bool run = sampler->SetupGraphFit(&g, &f);
            // MCMC plots: one row per segment with all its coefficients
            {
                vector<string> names;
                string formula = "C = p0";
                for (int a = 0; a < np; a++) names.push_back(Form("p%d", a));
                for (int a = 1; a < np; a++) formula += a == 1 ? " + p1 x" : string(Form(" + p%d x^{%d}", a, a));
                sampler->SetDiagnosticsGroups(
                    {{Form("%s [%g, %g] keV:  %s  (x = E/MeV)", name.c_str(), s.emin, s.emax, formula.c_str()), names}});
            }
            if (run) sampler->SetProposalCovariance(cov);
            if (!run || !sampler->Run())
                msg << name << ": MCMC failed (" << sampler->GetError() << "), least-squares result kept\n";
            else
            {
                s.params = sampler->GetMeans();
                s.cov    = sampler->GetCovariance();
                s.bayesian   = true;
                s.acceptance = sampler->GetAcceptanceRate();
                const int deg = s.degree;
                CXBand band   = sampler->GetBand(
                    [deg](double x, const double *p) {
                        double v = 0., xk = 1.;
                        for (int k = 0; k <= deg; k++, xk *= x) v += p[k] * xk;
                        return v;
                    },
                    xlo, xhi, 100);
                for (size_t k = 0; k < band.x.size(); k++)
                {
                    s.band_e.push_back(1000. * band.x[k]);
                    s.band_lo.push_back(band.lo[k]);
                    s.band_hi.push_back(band.hi[k]);
                }
                if (samplers) (*samplers)[is] = sampler;
            }
        }
        // least squares: band from the covariance (linear propagation)
        if (s.band_e.empty())
        {
            const double z = ROOT::Math::normal_quantile(0.5 * (1. + cl), 1.);
            for (int k = 0; k <= 100; k++)
            {
                double e = s.emin + (s.emax - s.emin) * k / 100., err = 0.;
                double v = EvalSegment(is, e, &err);
                s.band_e.push_back(e);
                s.band_lo.push_back(v - z * err);
                s.band_hi.push_back(v + z * err);
            }
        }
        double chi2 = 0.;
        for (auto *p : pts)
        {
            double r = (p->value - EvalSegment(is, p->energy)) / p->Sigma();
            chi2 += r * r;
        }
        s.chi2 = chi2;
        if (s.nassumed)
            msg << name << ": " << s.nassumed << " point(s) without an error, "
                << 100. * CXFluxCalPoint::kDefaultRelError << " % of the value used\n";
    }
    // points outside every segment
    int outside = 0;
    for (auto &p : points)
        if (SegmentOf(p.energy) < 0) outside++;
    if (outside) msg << outside << " point(s) outside every segment, not used\n";
    messages = msg.str();
    return ok;
}

double CXFluxCalibration::EvalSegment(size_t i, double e, double *err) const
{
    const auto &s = segments.at(i);
    const int np  = (int)s.params.size();
    double x = e / 1000., v = 0.;
    vector<double> f(np, 1.);
    for (int k = 1; k < np; k++) f[k] = f[k - 1] * x;
    for (int k = 0; k < np; k++) v += s.params[k] * f[k];
    if (err)
    {
        double var = 0.;
        if ((int)s.cov.size() == np * np)
            for (int a = 0; a < np; a++)
                for (int b = 0; b < np; b++) var += f[a] * s.cov[a * np + b] * f[b];
        *err = sqrt(max(0., var));
    }
    return v;
}

bool CXFluxCalibration::Eval(double e, double &c, double &err, string *warning) const
{
    if (warning) warning->clear();
    int i = SegmentOf(e);
    if (i < 0 || !segments[i].fitted)
    {
        // nearest fitted segment
        double best = 1e300;
        int nearest = -1;
        for (size_t k = 0; k < segments.size(); k++)
        {
            if (!segments[k].fitted) continue;
            double d = e < segments[k].emin ? segments[k].emin - e : (e > segments[k].emax ? e - segments[k].emax : 0.);
            if (d < best)
            {
                best    = d;
                nearest = (int)k;
            }
        }
        if (nearest < 0) return false;
        if (warning)
            *warning = Form("%.1f keV is %s, extrapolated from the segment [%.1f, %.1f] keV", e,
                            i < 0 ? "outside every calibration segment" : "in a segment that is not fitted",
                            segments[nearest].emin, segments[nearest].emax);
        i = nearest;
    }
    c = EvalSegment(i, e, &err);
    return true;
}

namespace
{
//! Lines of a text or CSV file, without comments (#), blank lines, quotes and CR; separators (, ; tab) as spaces
bool ReadTableLines(const string &file, vector<string> &lines, string &error)
{
    ifstream in(file);
    if (!in)
    {
        error = "cannot read " + file;
        return false;
    }
    lines.clear();
    string line;
    while (getline(in, line))
    {
        string out;
        for (char ch : line)
        {
            if (ch == '"' || ch == '\'' || ch == '\r') continue;
            out += (ch == ',' || ch == ';' || ch == '\t') ? ' ' : ch;
        }
        size_t first = out.find_first_not_of(' ');
        if (first == string::npos || out[first] == '#') continue;
        lines.push_back(out);
    }
    return true;
}

vector<string> Tokens(const string &line)
{
    vector<string> tok;
    istringstream ls(line);
    for (string t; ls >> t;) tok.push_back(t);
    return tok;
}

//! Number from a whole token (false for a word, e.g. a header)
bool ToNumber(const string &tok, double &v)
{
    TString t(tok.c_str());
    if (!t.IsFloat()) return false;
    v = t.Atof();
    return true;
}
} // namespace

bool CXFluxCalibration::ReadAbsorbers(const string &file, double unit, vector<CXFluxAbsorber> &out, string &error, int *skipped)
{
    vector<string> lines;
    if (!ReadTableLines(file, lines, error)) return false;
    out.clear();
    if (skipped) *skipped = 0;
    for (auto &line : lines)
    {
        auto tok = Tokens(line);
        CXFluxAbsorber a;
        double err = 0.;
        if (tok.size() < 2 || ToNumber(tok[0], err) || !ToNumber(tok[1], a.thickness) || a.thickness < 0.)
        {
            if (skipped) (*skipped)++; // header or unreadable
            continue;
        }
        a.name = tok[0];
        err    = 0.;
        if (tok.size() > 2 && ToNumber(tok[2], err)) a.thickness_err = fabs(err) * unit;
        a.thickness *= unit;
        auto it = find_if(out.begin(), out.end(), [&](const CXFluxAbsorber &b) { return b.name == a.name; });
        if (it != out.end())
            *it = a; // the last line of a name wins
        else
            out.push_back(a);
    }
    if (out.empty())
    {
        error = "no absorber (name, thickness [, error]) found in " + file;
        return false;
    }
    return true;
}

bool CXFluxCalibration::ReadAttenuationLengths(const string &file, double eunit, double lunit, const string &name,
                                               map<string, vector<CXFluxAttenuationLength>> &out, string &error,
                                               int *skipped)
{
    vector<string> lines;
    if (!ReadTableLines(file, lines, error)) return false;
    out.clear();
    if (skipped) *skipped = 0;
    int nameless = 0;
    for (auto &line : lines)
    {
        auto tok = Tokens(line);
        // with a name column, the first token is not a number
        double v      = 0.;
        size_t k      = (!tok.empty() && !ToNumber(tok[0], v)) ? 1 : 0;
        string absorb = k ? tok[0] : name;
        CXFluxAttenuationLength x;
        if (tok.size() < k + 2 || !ToNumber(tok[k], x.energy) || !ToNumber(tok[k + 1], x.length) || x.energy <= 0. ||
            x.length <= 0.)
        {
            if (skipped) (*skipped)++; // header or unreadable
            continue;
        }
        if (absorb.empty())
        {
            nameless++;
            continue;
        }
        double err = 0.;
        if (tok.size() > k + 2 && ToNumber(tok[k + 2], err)) x.error = fabs(err) * lunit;
        x.energy *= eunit;
        x.length *= lunit;
        out[absorb].push_back(x);
    }
    if (nameless)
    {
        error = file + " has no name column: give the name of the absorber";
        return false;
    }
    if (out.empty())
    {
        error = "no attenuation length ([name,] E, lambda [, error]) found in " + file;
        return false;
    }
    for (auto &[n, v] : out)
    {
        sort(v.begin(), v.end(), [](const CXFluxAttenuationLength &a, const CXFluxAttenuationLength &b) { return a.energy < b.energy; });
        for (size_t i = 1; i < v.size(); i++)
            if (v[i].energy == v[i - 1].energy)
            {
                error = Form("%s: two attenuation lengths of %s at %g keV", file.c_str(), n.c_str(), v[i].energy);
                return false;
            }
    }
    return true;
}

bool CXFluxCalibration::ReadPoints(const string &file, double unit, vector<CXFluxCalPoint> &out, string &error)
{
    vector<string> lines;
    if (!ReadTableLines(file, lines, error)) return false;
    out.clear();
    for (auto &line : lines)
    {
        istringstream ls(line);
        CXFluxCalPoint p;
        if (!(ls >> p.energy >> p.value)) continue; // header or text
        double e = 0.;
        if (ls >> e) p.error = fabs(e);
        p.energy *= unit;
        out.push_back(p);
    }
    if (out.empty())
    {
        error = "no point (E, C [, dC]) found in " + file;
        return false;
    }
    sort(out.begin(), out.end(), [](const CXFluxCalPoint &a, const CXFluxCalPoint &b) { return a.energy < b.energy; });
    return true;
}

// ====================================================================== run flux

bool CXFlux::IntegrateMonitor(TH1 *h, double channel, double &counts, double &err, string &error)
{
    if (h == nullptr)
    {
        error = "no histogram";
        return false;
    }
    if (h->GetDimension() == 1)
        counts = h->IntegralAndError(1, h->GetNbinsX(), err);
    else if (auto *h2 = dynamic_cast<TH2 *>(h))
    {
        int by = h2->GetYaxis()->FindBin(channel);
        if (by < 1 || by > h2->GetNbinsY())
        {
            error = Form("channel %g is outside the y axis of %s", channel, h->GetName());
            return false;
        }
        counts = h2->IntegralAndError(1, h2->GetNbinsX(), by, by, err);
    } else
    {
        error = "only 1D and 2D histograms can be used for the monitor";
        return false;
    }
    return true;
}

bool CXFlux::ReadRunTime(const string &file, double &seconds, string &note, string &error)
{
    note.clear();
    TDirectory *sav = gDirectory;
    unique_ptr<TFile> f(TFile::Open(file.c_str(), "READ"));
    gDirectory = sav;
    if (!f || f->IsZombie())
    {
        error = "cannot open " + file;
        return false;
    }
    TDirectory *d = f->GetDirectory("run_info");
    if (d == nullptr)
    {
        error = "no run_info directory in " + file + " (sorted with an older CALib?)";
        return false;
    }
    bool found = false;
    if (auto *p = d->Get<TParameter<Long64_t>>("run_time"))
    {
        seconds = (double)p->GetVal();
        found   = true;
        delete p;
    } else if (auto *pd = d->Get<TParameter<double>>("run_time"))
    {
        seconds = pd->GetVal();
        found   = true;
        delete pd;
    }
    if (!found)
    {
        error = "no run_info/run_time in " + file;
        return false;
    }
    auto *n  = d->Get<TParameter<Long64_t>>("n_runs");
    auto *nt = d->Get<TParameter<Long64_t>>("n_runs_with_times");
    if (n && nt && nt->GetVal() < n->GetVal())
        note = Form("only %lld of the %lld sorted runs have times: the run time is too short", (long long)nt->GetVal(),
                    (long long)n->GetVal());
    delete n;
    delete nt;
    return true;
}

bool CXFlux::MeasureShape(TH1 *h, double &centroid, double &fwhm, string &error)
{
    if (h == nullptr || h->GetDimension() != 1)
    {
        error = "the beam shape must be a 1D histogram";
        return false;
    }
    const int n = h->GetNbinsX();
    int imax    = 1;
    for (int i = 2; i <= n; i++)
        if (h->GetBinContent(i) > h->GetBinContent(imax)) imax = i;
    double ymax = h->GetBinContent(imax);
    if (!(ymax > 0.))
    {
        error = "the beam shape has no positive bin";
        return false;
    }
    // peak height: least-squares parabola through the highest bin and its neighbours, so that one bin fluctuating
    // up does not raise the half maximum (only the height is smoothed: the width is still read from the data)
    {
        const int k = 2;
        if (imax - k >= 1 && imax + k <= n)
        {
            double s0 = 0., s1 = 0., s2 = 0., s3 = 0., s4 = 0., t0 = 0., t1 = 0., t2 = 0.;
            const double x0 = h->GetBinCenter(imax), dx = h->GetBinWidth(imax);
            for (int i = imax - k; i <= imax + k; i++)
            {
                double x = (h->GetBinCenter(i) - x0) / dx, y = h->GetBinContent(i);
                s0 += 1;
                s1 += x;
                s2 += x * x;
                s3 += x * x * x;
                s4 += x * x * x * x;
                t0 += y;
                t1 += x * y;
                t2 += x * x * y;
            }
            TMatrixD m(3, 3), v(3, 1);
            m(0, 0) = s0, m(0, 1) = s1, m(0, 2) = s2;
            m(1, 0) = s1, m(1, 1) = s2, m(1, 2) = s3;
            m(2, 0) = s2, m(2, 1) = s3, m(2, 2) = s4;
            v(0, 0) = t0, v(1, 0) = t1, v(2, 0) = t2;
            double det = 0.;
            m.Invert(&det);
            if (std::isfinite(det) && det != 0.)
            {
                TMatrixD c = m * v; // y = c0 + c1 x + c2 x^2
                if (c(2, 0) < 0.)
                {
                    double xv = -c(1, 0) / (2. * c(2, 0));
                    double yv = c(0, 0) + c(1, 0) * xv + c(2, 0) * xv * xv;
                    if (fabs(xv) <= k && yv > 0. && yv < 1.5 * ymax) ymax = yv;
                }
            }
        }
    }
    const double half = 0.5 * ymax;
    // crossing between bin i (above) and bin j (below), at bin centres
    auto cross = [&](int i, int j) {
        double yi = h->GetBinContent(i), yj = h->GetBinContent(j);
        double xi = h->GetBinCenter(i), xj = h->GetBinCenter(j);
        return xi + (half - yi) / (yj - yi) * (xj - xi);
    };
    int l = imax;
    while (l > 1 && h->GetBinContent(l - 1) >= half) l--;
    int r = imax;
    while (r < n && h->GetBinContent(r + 1) >= half) r++;
    if (l == 1 || r == n)
    {
        error = "the beam shape does not fall below half its maximum on both sides";
        return false;
    }
    fwhm = cross(r, r + 1) - cross(l, l - 1);

    // mean energy (positive bins: the unfolding can leave small negative ones)
    double sw = 0., sx = 0.;
    for (int i = 1; i <= n; i++)
    {
        double y = h->GetBinContent(i);
        if (y <= 0.) continue;
        sw += y;
        sx += y * h->GetBinCenter(i);
    }
    centroid = sw > 0. ? sx / sw : h->GetBinCenter(imax);
    return true;
}

TH1D *CXFlux::CopyShape(TH1 *h, double unit, const char *name)
{
    if (h == nullptr || h->GetDimension() != 1) return nullptr;
    const int n = h->GetNbinsX();
    vector<double> edges(n + 1);
    for (int i = 1; i <= n + 1; i++) edges[i - 1] = h->GetXaxis()->GetBinLowEdge(i) * unit;
    auto *c = new TH1D(name, h->GetTitle(), n, edges.data());
    c->SetDirectory(nullptr);
    for (int i = 0; i <= n + 1; i++)
    {
        c->SetBinContent(i, h->GetBinContent(i));
        c->SetBinError(i, h->GetBinError(i));
    }
    c->SetEntries(h->GetEntries());
    c->GetXaxis()->SetTitle("Energy (keV)");
    c->GetYaxis()->SetTitle(h->GetYaxis()->GetTitle());
    return c;
}

TH1D *CXFlux::GaussianShape(double centroid, double fwhm, const char *name)
{
    if (!(fwhm > 0.)) return nullptr;
    const double sigma = fwhm / (2. * sqrt(2. * log(2.)));
    const int n        = 200;
    const double lo = centroid - 5. * sigma, hi = centroid + 5. * sigma;
    auto *h = new TH1D(name, "Gaussian beam shape", n, lo, hi);
    h->SetDirectory(nullptr);
    for (int i = 1; i <= n; i++)
        h->SetBinContent(i, ROOT::Math::normal_cdf(h->GetXaxis()->GetBinUpEdge(i), sigma, centroid) -
                                ROOT::Math::normal_cdf(h->GetXaxis()->GetBinLowEdge(i), sigma, centroid));
    h->GetXaxis()->SetTitle("Energy (keV)");
    return h;
}

// ---- fit of the beam shape

const char *CXShapeFit::Formula()
{
    // one exponent, so the unused branch cannot overflow
    return "[0]*exp(((x-[1])/[2]>=-[3])*(-0.5*((x-[1])/[2])^2)+((x-[1])/[2]<-[3])*(0.5*[3]*[3]+[3]*(x-[1])/[2]))";
}

double CXShapeFit::Eval(double e) const
{
    if (!(sigma > 0.)) return 0.;
    double t = (e - centroid) / sigma;
    return amplitude * (t >= -tail ? exp(-0.5 * t * t) : exp(0.5 * tail * tail + tail * t));
}

double CXShapeFit::FWHM() const
{
    const double r = sqrt(2. * log(2.)); // half maximum of the Gaussian side at t = +-r
    double left    = tail >= r ? r : (log(2.) + 0.5 * tail * tail) / tail;
    return sigma * (r + left);
}

namespace
{
//! Integral of the shape model over [e1, e2]
double IntegrateFit(const CXShapeFit &f, double e1, double e2)
{
    const double s = f.sigma, k = f.tail, t1 = (e1 - f.centroid) / s, t2 = (e2 - f.centroid) / s;
    double sum = 0.;
    // tail part, t < -k
    if (t1 < -k)
    {
        double b = min(t2, -k);
        sum += exp(0.5 * k * k) * (exp(k * b) - exp(k * t1)) / k;
    }
    // Gaussian part, t >= -k
    if (t2 > -k)
    {
        double a = max(t1, -k);
        sum += sqrt(2. * M_PI) * (ROOT::Math::normal_cdf(t2) - ROOT::Math::normal_cdf(a));
    }
    return f.amplitude * s * sum;
}

//! The bins of h whose centres are in [lo, hi], as a new histogram
TH1D *CutShape(TH1 *h, double lo, double hi, const char *name)
{
    int b1 = h->GetXaxis()->FindFixBin(lo), b2 = h->GetXaxis()->FindFixBin(hi);
    b1 = max(b1, 1);
    b2 = min(b2, h->GetNbinsX());
    if (h->GetBinCenter(b1) < lo) b1++;
    if (h->GetBinCenter(b2) > hi) b2--;
    if (b2 < b1) return nullptr;
    vector<double> edges;
    for (int b = b1; b <= b2 + 1; b++) edges.push_back(h->GetXaxis()->GetBinLowEdge(b));
    auto *c = new TH1D(name, h->GetTitle(), b2 - b1 + 1, edges.data());
    c->SetDirectory(nullptr);
    for (int b = b1; b <= b2; b++)
    {
        c->SetBinContent(b - b1 + 1, h->GetBinContent(b));
        c->SetBinError(b - b1 + 1, h->GetBinError(b));
    }
    c->GetXaxis()->SetTitle("Energy (keV)");
    c->GetYaxis()->SetTitle(h->GetYaxis()->GetTitle());
    return c;
}
} // namespace

void CXFlux::ShapeRange(TH1 *h, const CXRunFlux &flux, double &lo, double &hi)
{
    if (flux.HasRange())
    {
        lo = flux.shape_lo;
        hi = flux.shape_hi;
    } else
    {
        lo = h->GetXaxis()->GetXmin();
        hi = h->GetXaxis()->GetXmax();
    }
}

void CXFlux::FitRange(TH1 *h, const CXRunFlux &flux, double &lo, double &hi)
{
    if (flux.HasFitRange())
    {
        lo = flux.fit_lo;
        hi = flux.fit_hi;
    } else
        ShapeRange(h, flux, lo, hi);
}

bool CXFlux::FitShape(TH1 *h, double lo, double hi, const CXFluxCalibration::FitSettings &settings, CXShapeFit &fit,
                      string &error, shared_ptr<CXBayesianFitter> *sampler_out)
{
    fit = CXShapeFit();
    if (sampler_out) sampler_out->reset();
    if (h == nullptr || h->GetDimension() != 1)
    {
        error = "the beam shape must be a 1D histogram";
        return false;
    }
    if (!(hi > lo)) lo = h->GetXaxis()->GetXmin(), hi = h->GetXaxis()->GetXmax();
    unique_ptr<TH1D> cut(CutShape(h, lo, hi, "cx_shape_fit_data"));
    if (!cut || cut->GetNbinsX() < 5)
    {
        error = "fewer than 5 bins of the beam shape in the range";
        return false;
    }
    // starting values: highest bin, FWHM at half maximum (else the RMS)
    int imax = cut->GetMaximumBin();
    double a0 = cut->GetBinContent(imax), mu0 = cut->GetBinCenter(imax);
    if (!(a0 > 0.))
    {
        error = "the beam shape has no positive bin in the range";
        return false;
    }
    double c = 0., w = 0.;
    string e;
    double sigma0 = MeasureShape(cut.get(), c, w, e) ? w / 2.3548 : cut->GetRMS();
    if (!(sigma0 > 0.)) sigma0 = 0.1 * (hi - lo);
    TF1 f("cx_shape_fit", CXShapeFit::Formula(), lo, hi, TF1::EAddToList::kNo);
    f.SetParNames("A", "mu", "sigma", "k");
    f.SetParameters(a0, mu0, sigma0, 1.5);
    f.SetParLimits(0, 0., 10. * a0);
    f.SetParLimits(1, lo, hi);
    f.SetParLimits(2, 1e-3 * sigma0, hi - lo);
    f.SetParLimits(3, 0.05, 20.);
    // the unfolded shape may have no errors: then equal weights
    bool has_errors = false;
    for (int b = 1; b <= cut->GetNbinsX(); b++) has_errors |= cut->GetBinError(b) > 0.;
    TFitResultPtr r = cut->Fit(&f, has_errors ? "RQ0SN" : "RQ0SNW");
    if (r.Get() == nullptr || !r->IsValid())
    {
        error = "the fit of the beam shape did not converge";
        return false;
    }
    fit.ok            = true;
    fit.amplitude     = f.GetParameter(0);
    fit.centroid      = f.GetParameter(1);
    fit.sigma         = f.GetParameter(2);
    fit.tail          = f.GetParameter(3);
    fit.amplitude_err = f.GetParError(0);
    fit.centroid_err  = f.GetParError(1);
    fit.sigma_err     = f.GetParError(2);
    fit.tail_err      = f.GetParError(3);
    fit.lo            = lo;
    fit.hi            = hi;
    fit.chi2          = r->Chi2();
    fit.ndf           = r->Ndf();
    fit.cl            = settings.cl;
    auto model = [](double x, const double *p) {
        CXShapeFit m;
        m.amplitude = p[0], m.centroid = p[1], m.sigma = p[2], m.tail = p[3];
        return m.Eval(x);
    };

    // ---- Bayesian: MCMC of the posterior (flat priors in the parameter limits, chi2 likelihood on the bin errors,
    // equal weights without errors), started at the least-squares result with its covariance as the proposal
    bool bayes = settings.method == "bayesian" && CXBayesianFitter::IsAvailable();
    if (bayes)
    {
        unique_ptr<TH1D> data;
        TH1 *fitted = cut.get();
        if (!has_errors) // unit errors (the least-squares fit used equal weights)
        {
            data.reset(static_cast<TH1D *>(cut->Clone("cx_shape_fit_unit")));
            data->SetDirectory(nullptr);
            for (int b = 1; b <= data->GetNbinsX(); b++) data->SetBinError(b, 1.);
            fitted = data.get();
        }
        auto sampler = make_shared<CXBayesianFitter>();
        auto &st     = sampler->GetSettings();
        st.steps     = max(100, settings.steps);
        st.burn_in   = min(max(0, settings.burn_in), st.steps / 2);
        st.cl        = settings.cl;
        st.seed      = 4357;
        bool run     = sampler->SetupHistogramFit(fitted, &f, {{lo, hi}}, false, false, r.Get());
        if (run)
            sampler->SetDiagnosticsGroups({{"Beam shape: centroid and width (keV)", {"mu", "sigma", "FWHM"}},
                                           {"Beam shape: amplitude and tail", {"A", "k"}}});
        if (!run || !sampler->Run())
            error = "MCMC failed (" + sampler->GetError() + "): least-squares result kept";
        else
        {
            // FWHM of the shape, for the MCMC plots (derived quantities need the chain)
            sampler->AddDerivedQuantity("FWHM", [](const double *p) {
                CXShapeFit m;
                m.sigma = p[2], m.tail = p[3];
                return m.FWHM();
            });
            auto m = sampler->GetMeans(), sd = sampler->GetStdDevs();
            fit.amplitude = m[0], fit.centroid = m[1], fit.sigma = m[2], fit.tail = m[3];
            fit.amplitude_err = sd[0], fit.centroid_err = sd[1], fit.sigma_err = sd[2], fit.tail_err = sd[3];
            fit.bayesian   = true;
            fit.acceptance = sampler->GetAcceptanceRate();
            // chi2 at the posterior mean
            double chi2 = 0.;
            for (int b = 1; b <= fitted->GetNbinsX(); b++)
            {
                double e = fitted->GetBinError(b);
                if (e > 0.) chi2 += pow((fitted->GetBinContent(b) - fit.Eval(fitted->GetBinCenter(b))) / e, 2);
            }
            fit.chi2 = chi2;
            CXBand band = sampler->GetBand(model, lo, hi, 200);
            fit.band_e  = band.x;
            fit.band_lo = band.lo;
            fit.band_hi = band.hi;
            if (sampler_out) *sampler_out = sampler;
        }
    }
    if (fit.band_e.empty())
    {
        // least squares: confidence band from the covariance (linear propagation)
        f.SetParameters(fit.amplitude, fit.centroid, fit.sigma, fit.tail);
        CXBand band = CXBayesianFitter::GetBand(*r, &f, lo, hi, 200, settings.cl);
        fit.band_e  = band.x;
        fit.band_lo = band.lo;
        fit.band_hi = band.hi;
    }
    return true;
}

TH1D *CXFlux::UsedShape(TH1 *h, const CXRunFlux &flux, string &error)
{
    if (h == nullptr) return nullptr;
    double lo, hi;
    ShapeRange(h, flux, lo, hi);
    if (!flux.UsesFit())
    {
        TH1D *c = CutShape(h, lo, hi, kBeamShapeUsed);
        if (c == nullptr) error = Form("no bin of the beam shape in the range %g-%g keV", lo, hi);
        return c;
    }
    const CXShapeFit &f = flux.shape_fit;
    if (!f.ok)
    {
        error = "the beam shape is to be fitted, but has no fit: Fit it first";
        return nullptr;
    }
    double flo, fhi;
    FitRange(h, flux, flo, fhi);
    if (fabs(f.lo - flo) > 1e-6 * max(1., fabs(flo)) || fabs(f.hi - fhi) > 1e-6 * max(1., fabs(fhi)))
    {
        error = Form("the beam shape was fitted over %g-%g keV, but the fit range is now %g-%g keV: fit it again",
                     f.lo, f.hi, flo, fhi);
        return nullptr;
    }
    double width = min((hi - lo) / max(1, h->GetNbinsX()), f.sigma / 10.);
    int n        = min(5000, max(10, (int)ceil((hi - lo) / width)));
    auto *u      = new TH1D(kBeamShapeUsed, "Fitted beam shape", n, lo, hi);
    u->SetDirectory(nullptr);
    for (int b = 1; b <= n; b++)
        u->SetBinContent(b, IntegrateFit(f, u->GetXaxis()->GetBinLowEdge(b), u->GetXaxis()->GetBinUpEdge(b)));
    u->GetXaxis()->SetTitle("Energy (keV)");
    return u;
}

TCanvas *CXFlux::DrawShape(TH1 *measured, const CXRunFlux &flux, const string &title, const char *name)
{
    if (measured == nullptr) return nullptr;
    if (auto *old = gROOT->GetListOfCanvases()->FindObject(name)) delete old;
    auto *c = new TCanvas(name, title.c_str(), 900, 550);
    c->SetLeftMargin(0.12);
    c->SetRightMargin(0.04);
    c->SetTickx();
    c->SetTicky();
    auto *h = static_cast<TH1 *>(measured->Clone("cx_beam_shape_drawn"));
    h->SetDirectory(nullptr);
    h->SetBit(kCanDelete);
    h->SetTitle(title.c_str());
    h->SetStats(false);
    h->SetLineColor(TColor::GetColor("#0072B2"));
    h->SetLineWidth(2);
    h->SetFillStyle(0);
    h->SetMarkerStyle(1);
    h->GetXaxis()->SetTitle("Energy (keV)");
    h->GetYaxis()->SetTitle("Intensity (arb.)");
    h->GetYaxis()->SetTitleOffset(1.3);
    // shown: the shape's range (and the fit range) with a margin of 10 %
    {
        double lo, hi;
        ShapeRange(measured, flux, lo, hi);
        if (flux.shape_fit.ok) lo = min(lo, flux.shape_fit.lo), hi = max(hi, flux.shape_fit.hi);
        double m = 0.1 * (hi - lo);
        h->GetXaxis()->SetRangeUser(max(lo - m, h->GetXaxis()->GetXmin()), min(hi + m, h->GetXaxis()->GetXmax()));
    }
    double ymax = h->GetMaximum(); // in the range shown
    h->SetMaximum(1.35 * ymax);
    h->Draw("hist");
    // legend on the side of the peak with the most room
    const int first = h->GetXaxis()->GetFirst(), last = h->GetXaxis()->GetLast();
    int imax        = first;
    for (int b = first; b <= last; b++)
        if (h->GetBinContent(b) > h->GetBinContent(imax)) imax = b;
    const bool peak_right = imax - first > last - imax;
    auto *leg = peak_right ? new TLegend(0.13, 0.45, 0.40, 0.89) : new TLegend(0.68, 0.45, 0.95, 0.89);
    leg->SetBorderSize(0);
    leg->SetFillStyle(1001);
    leg->SetFillColor(kWhite);
    leg->SetTextFont(42);
    leg->SetTextSize(0.03);
    leg->SetBit(kCanDelete);
    leg->AddEntry(h, "Measured beam shape", "l");
    const CXShapeFit &f = flux.shape_fit;
    if (f.ok && f.band_e.size() > 1)
    {
        // band: a light tint of the fit colour (X11 has no transparency), drawn below the histogram line
        const size_t nb = f.band_e.size();
        auto *band      = new TGraph(2 * (int)nb);
        for (size_t k = 0; k < nb; k++)
        {
            band->SetPoint((int)k, f.band_e[k], f.band_hi[k]);
            band->SetPoint((int)(2 * nb - 1 - k), f.band_e[k], f.band_lo[k]);
        }
        band->SetFillColor(TColor::GetColor("#f5cfb3"));
        band->SetLineWidth(0);
        band->SetBit(kCanDelete);
        band->Draw("F");
        h->Draw("hist same");
        leg->AddEntry(band, Form("%.0f %% %s band", 100. * f.cl, f.bayesian ? "credible" : "confidence"), "f");
    }
    double lo, hi;
    ShapeRange(measured, flux, lo, hi);
    if (flux.HasRange())
    {
        TLine *first = nullptr;
        for (double x : {lo, hi})
        {
            auto *l = new TLine(x, 0., x, 1.1 * ymax);
            l->SetLineStyle(2);
            l->SetLineColor(kGray + 2);
            l->SetBit(kCanDelete);
            l->Draw();
            if (!first) first = l;
        }
        leg->AddEntry(first, Form("Range %g-%g keV", lo, hi), "l");
    }
    if (f.ok && (f.lo != lo || f.hi != hi))
    {
        TLine *first = nullptr;
        for (double x : {f.lo, f.hi})
        {
            auto *l = new TLine(x, 0., x, 1.1 * ymax);
            l->SetLineStyle(3);
            l->SetLineColor(TColor::GetColor("#D55E00"));
            l->SetBit(kCanDelete);
            l->Draw();
            if (!first) first = l;
        }
        leg->AddEntry(first, Form("Fit range %g-%g keV", f.lo, f.hi), "l");
    }
    if (f.ok)
    {
        auto *tf = new TF1("cx_beam_shape_fit_drawn", CXShapeFit::Formula(), f.lo, f.hi);
        tf->SetParameters(f.amplitude, f.centroid, f.sigma, f.tail);
        tf->SetNpx(1000);
        tf->SetLineColor(TColor::GetColor("#D55E00"));
        tf->SetLineWidth(2);
        tf->SetLineStyle(flux.UsesFit() ? 1 : 7);
        tf->SetBit(kCanDelete);
        tf->Draw("same");
        leg->AddEntry(tf, Form("%s fit (%s)", f.bayesian ? "Bayesian" : "Least-squares", flux.UsesFit() ? "used" : "not used"), "l");
        leg->AddEntry((TObject *)nullptr,
                      Form("#mu = %.2f #pm %.2f keV", f.centroid, f.centroid_err), "");
        leg->AddEntry((TObject *)nullptr, Form("#sigma = %.2f #pm %.2f keV", f.sigma, f.sigma_err), "");
        leg->AddEntry((TObject *)nullptr, Form("k = %.3f #pm %.3f, FWHM %.1f keV", f.tail, f.tail_err, f.FWHM()), "");
        leg->AddEntry((TObject *)nullptr, Form("#chi^{2}/ndf = %.4g/%d", f.chi2, f.ndf), "");
    }
    leg->Draw();
    c->Modified();
    c->Update();
    return c;
}

TH1D *CXFlux::MakeGammaPerKeV(TH1 *shape, double n_gamma, const char *name)
{
    if (shape == nullptr) return nullptr;
    double integral = shape->Integral(1, shape->GetNbinsX());
    if (!(integral != 0.)) return nullptr;
    auto *g = static_cast<TH1D *>(CopyShape(shape, 1., name));
    if (g == nullptr) return nullptr;
    double scale = n_gamma / integral;
    for (int i = 1; i <= g->GetNbinsX(); i++)
    {
        double w = g->GetBinWidth(i);
        g->SetBinContent(i, shape->GetBinContent(i) * scale / w);
        g->SetBinError(i, shape->GetBinError(i) * scale / w);
    }
    g->SetBinContent(0, 0.);
    g->SetBinContent(g->GetNbinsX() + 1, 0.);
    g->SetTitle("Beam flux");
    g->GetXaxis()->SetTitle("Energy (keV)");
    g->GetYaxis()->SetTitle("Gammas/keV");
    return g;
}

bool CXFlux::WriteRunObjects(const string &file, const vector<TObject *> &objects, string &error)
{
    TDirectory *sav = gDirectory;
    unique_ptr<TFile> f(TFile::Open(file.c_str(), "UPDATE"));
    if (!f || f->IsZombie() || !f->IsWritable())
    {
        gDirectory = sav;
        error = "cannot open " + file + " for writing";
        return false;
    }
    TDirectory *d = f->GetDirectory(kDirectory);
    if (d == nullptr) d = f->mkdir(kDirectory, "Beam flux of the run (written by cubix)");
    if (d == nullptr)
    {
        gDirectory = sav;
        error = "cannot create " + file + ":" + kDirectory;
        return false;
    }
    for (TObject *o : objects)
        if (o) d->WriteTObject(o, o->GetName(), "WriteDelete"); // replaces only the older cycles of this name in flux/
    f->Close();
    gDirectory = sav;
    return true;
}

TH1 *CXFlux::ReadRunObject(const string &file, const string &name)
{
    if (file.empty() || gSystem->AccessPathName(file.c_str())) return nullptr;
    TDirectory *sav = gDirectory;
    unique_ptr<TFile> f(TFile::Open(file.c_str(), "READ"));
    gDirectory = sav;
    if (!f || f->IsZombie()) return nullptr;
    TH1 *h = nullptr;
    if (TDirectory *d = f->GetDirectory(kDirectory))
        if ((h = d->Get<TH1>(name.c_str()))) h->SetDirectory(nullptr);
    return h;
}

bool CXFlux::Compute(CXRunFlux &flux, const CXFluxCalibration &cal, double beam_energy, double user_fwhm,
                     double fwhm_tolerance, string &error, double default_fwhm)
{
    flux.computed      = false;
    flux.shape_assumed = false;
    flux.warnings.clear();
    if (!(flux.monitor_counts > 0.))
    {
        error = "no beam monitor counts";
        return false;
    }
    if (flux.run_file.empty())
    {
        error = "the run has no histogram file to store the gammas per keV in";
        return false;
    }
    if (!(beam_energy > 0.))
    {
        error = "the run has no beam energy";
        return false;
    }
    if (!(flux.live_fraction > 0. && flux.live_fraction <= 1.))
    {
        error = "the live fraction must be in ]0, 1]";
        return false;
    }
    string warning;
    if (!cal.Eval(beam_energy, flux.conversion, flux.conversion_err, &warning))
    {
        error = "no fitted flux calibration";
        return false;
    }
    if (!warning.empty()) flux.warnings += warning + "\n";
    unique_ptr<TH1> shape;
    if (flux.HasShape())
    {
        unique_ptr<TH1> measured(ReadRunObject(flux.run_file, kBeamShape));
        if (!measured)
        {
            error = "cannot read " + flux.run_file + ":" + kDirectory + "/" + kBeamShape;
            return false;
        }
        // the part used: the bins in the range, or the fit
        shape.reset(UsedShape(measured.get(), flux, error));
        if (!shape) return false;
        if (!MeasureShape(shape.get(), flux.shape_centroid, flux.shape_fwhm, error)) return false;
    } else
    {
        // no measured beam shape: a Gaussian of the run's FWHM
        double fwhm = user_fwhm > 0. ? user_fwhm : default_fwhm;
        if (!(fwhm > 0.))
        {
            error = "no beam shape, and the run has no FWHM for a Gaussian one";
            return false;
        }
        shape.reset(GaussianShape(beam_energy, fwhm, kBeamShapeUsed));
        flux.shape_centroid = beam_energy;
        flux.shape_fwhm     = fwhm;
        flux.shape_assumed  = true;
        if (!(user_fwhm > 0.))
            flux.warnings += Form("no beam shape and no run FWHM: Gaussian of the suite's default FWHM %.1f keV\n", fwhm);
    }

    // ---- the beam shape, and the warnings of the tables at its energies
    const int nb = shape->GetNbinsX();
    vector<double> s(nb + 2, 0.);
    vector<int> bins; // bins with beam
    vector<double> energies;
    double S = 0.;
    bool eff_out = false;
    string tr_warning;
    for (int b = 1; b <= nb; b++)
    {
        s[b] = max(0., shape->GetBinContent(b));
        S += s[b];
        if (s[b] <= 0.) continue;
        double e = shape->GetXaxis()->GetBinCenter(b);
        bins.push_back(b);
        energies.push_back(e);
        double v = 0., ve = 0.;
        bool out = false;
        if (cal.Efficiency(e, v, ve, &out)) eff_out |= out;
        string w;
        cal.Transmission(e, nullptr, &w);
        if (tr_warning.empty()) tr_warning = w;
    }
    if (!(S > 0.))
    {
        error = "the beam shape has a null integral";
        return false;
    }
    if (cal.efficiency.empty())
        flux.warnings += "no " + cal.reference + " efficiency given: 1 assumed (Flux corrections...)\n";
    else if (eff_out)
        flux.warnings += "the beam is partly outside the " + cal.reference + " efficiency table: nearest values used\n";
    flux.warnings += tr_warning;

    // ---- posterior sampling of every input (see the top of CXSuiteFlux.h). Per draw:
    //   n_reference = C M,  k = n_reference / sum s eps,  phi(E) = k s / T  (gammas at the target, live time),
    //   N = sum phi / f_L, rate = N / t (t exact)
    const double c0 = flux.conversion, sc = flux.conversion_err;
    const double m0 = flux.monitor_counts, sm = flux.monitor_err > 0. ? flux.monitor_err : sqrt(flux.monitor_counts);
    const double fl0 = flux.live_fraction, sfl = flux.live_fraction_err;
    TransmissionModel tmodel(cal, energies);
    EfficiencyModel emodel(cal, energies);
    TRandom3 rng(4357);
    const int n = kFluxSamples;
    const size_t nbin = bins.size();
    vector<double> T(nbin, 1.), eff(nbin, 1.), sum_g(nbin, 0.), sum_g2(nbin, 0.);
    vector<double> d_c, d_m, d_ref, d_eff, d_teff, d_tinv, d_n;
    for (auto *v : {&d_c, &d_m, &d_ref, &d_eff, &d_teff, &d_tinv, &d_n}) v->reserve(n);
    int null_eff = 0; // draws whose efficiency is 0 over the beam (skipped)
    for (int k = 0; k < n; k++)
    {
        double c  = PositiveDraw(rng, c0, sc);
        double m  = PositiveDraw(rng, m0, sm);
        double fl = FractionDraw(rng, fl0, sfl);
        emodel.Draw(rng, eff);
        if (!tmodel.Empty()) tmodel.Draw(rng, T);
        double se = 0., si = 0.;
        for (size_t i = 0; i < nbin; i++)
        {
            se += s[bins[i]] * eff[i];
            si += s[bins[i]] / T[i];
        }
        if (!(se > 0.))
        {
            null_eff++;
            continue;
        }
        double nref = c * m, kk = nref / se;
        for (size_t i = 0; i < nbin; i++)
        {
            double g = kk * s[bins[i]] / T[i] / fl; // gammas at the target during the run, in this bin
            sum_g[i] += g;
            sum_g2[i] += g * g;
        }
        d_c.push_back(c);
        d_m.push_back(m);
        d_ref.push_back(nref);
        d_eff.push_back(se / S);
        d_teff.push_back(S / si);
        d_tinv.push_back(si / S);
        d_n.push_back(kk * si / fl);
    }
    if (d_n.size() < 0.5 * n)
    {
        error = "the efficiency of " + cal.reference + " is 0 over the beam";
        return false;
    }
    const double nd = d_n.size();
    CXPosterior pc = CXPosterior::Of(d_c), pm = CXPosterior::Of(d_m), pr = CXPosterior::Of(d_ref);
    CXPosterior pe = CXPosterior::Of(d_eff), pt = CXPosterior::Of(d_teff), pi = CXPosterior::Of(d_tinv);
    CXPosterior pn = CXPosterior::Of(d_n);
    flux.samples              = (int)nd;
    flux.conversion           = pc.mean;
    flux.conversion_err       = pc.sd;
    flux.n_reference          = pr.mean;
    flux.n_reference_err      = pr.sd;
    flux.efficiency           = pe.mean;
    flux.efficiency_err       = pe.sd;
    flux.transmission         = pt.mean;
    flux.transmission_err     = pt.sd;
    flux.transmission_lo      = pt.lo;
    flux.transmission_hi      = pt.hi;
    flux.inv_transmission     = pi.mean;
    flux.inv_transmission_err = pi.sd;
    flux.transmission_samples = tmodel.Empty() ? 0 : (int)nd;
    flux.n_gamma              = pn.mean;
    flux.n_gamma_err          = pn.sd;
    flux.n_gamma_lo           = pn.lo;
    flux.n_gamma_hi           = pn.hi;
    flux.rate = flux.rate_err = flux.rate_lo = flux.rate_hi = 0.;
    if (flux.run_time > 0.)
    {
        flux.rate     = flux.n_gamma / flux.run_time;
        flux.rate_err = flux.n_gamma_err / flux.run_time;
        flux.rate_lo  = flux.n_gamma_lo / flux.run_time;
        flux.rate_hi  = flux.n_gamma_hi / flux.run_time;
    } else
        flux.warnings += "no run time: the flux (gammas/s) is not computed\n";
    (void)pm;

    if (!flux.shape_assumed && user_fwhm > 0. && flux.shape_fwhm > 0. && fabs(flux.shape_fwhm - user_fwhm) > fwhm_tolerance * user_fwhm)
        flux.warnings += Form("measured beam FWHM %.1f keV differs from the run's %.1f keV by %.1f %% (more than %.0f %%)\n",
                              flux.shape_fwhm, user_fwhm, 100. * (flux.shape_fwhm - user_fwhm) / user_fwhm,
                              100. * fwhm_tolerance);
    if (!flux.shape_assumed && fabs(flux.shape_centroid - beam_energy) > 0.5 * max(flux.shape_fwhm, 1.))
        flux.warnings += Form("beam shape centroid %.1f keV is far from the run's beam energy %.1f keV\n",
                              flux.shape_centroid, beam_energy);

    // spectra: gammas at the target per keV during the run, and per second: posterior mean of each bin, its sd as
    // the bin error (the bins are correlated: their errors do not add in quadrature)
    vector<double> mean(nb + 2, 0.), sd(nb + 2, 0.);
    for (size_t i = 0; i < nbin; i++)
    {
        double mu        = sum_g[i] / nd;
        mean[bins[i]]    = mu;
        sd[bins[i]]      = sqrt(max(0., sum_g2[i] / nd - mu * mu) * nd / max(1., nd - 1.));
    }
    auto spectrum = [&](const char *name, double scale, const char *ytitle) {
        auto *g = CopyShape(shape.get(), 1., name);
        for (int b = 0; b <= nb + 1; b++)
        {
            double w = g->GetBinWidth(b > 0 && b <= nb ? b : 1);
            bool in  = b >= 1 && b <= nb;
            g->SetBinContent(b, in ? mean[b] * scale / w : 0.);
            g->SetBinError(b, in ? sd[b] * scale / w : 0.);
        }
        g->SetTitle("Beam flux at the target");
        g->GetXaxis()->SetTitle("Energy (keV)");
        g->GetYaxis()->SetTitle(ytitle);
        return unique_ptr<TH1D>(g);
    };
    auto total = spectrum(kGammaPerKeV, 1., "Gammas/keV");
    vector<TObject *> objects = {total.get()};
    unique_ptr<TF1> fit_function;
    if (!flux.shape_assumed)
    {
        objects.push_back(shape.get()); // flux/beam_shape_used
        if (flux.UsesFit())
        {
            const CXShapeFit &sf = flux.shape_fit;
            fit_function = make_unique<TF1>(kBeamShapeFit, CXShapeFit::Formula(), sf.lo, sf.hi);
            fit_function->SetParNames("A", "mu", "sigma", "k");
            fit_function->SetParameters(sf.amplitude, sf.centroid, sf.sigma, sf.tail);
            fit_function->SetParErrors(vector<double>{sf.amplitude_err, sf.centroid_err, sf.sigma_err, sf.tail_err}.data());
            fit_function->SetTitle("Beam shape fit: Gaussian with a low-energy exponential tail");
            objects.push_back(fit_function.get());
        }
    }
    unique_ptr<TH1D> per_s;
    if (flux.run_time > 0.)
    {
        per_s = spectrum(kGammaPerKeVs, 1. / flux.run_time, "Gammas/(keV s)");
        objects.push_back(per_s.get());
    }
    if (!WriteRunObjects(flux.run_file, objects, error)) return false;
    flux.computed = true;
    return true;
}

TCanvas *CXFlux::DrawCalibration(const CXFluxCalibration &cal, const vector<double> &marks, const char *name)
{
    if (cal.points.empty() && cal.segments.empty()) return nullptr;
    if (auto *old = gROOT->GetListOfCanvases()->FindObject(name)) delete old;
    auto *c = new TCanvas(name, Form("Flux calibration (%s counts per %s count)", cal.reference.c_str(), cal.monitor.c_str()), 900, 550);
    c->SetLeftMargin(0.12);
    c->SetRightMargin(0.04);
    c->SetGridy();

    // ranges
    double xmin = 1e300, xmax = -1e300, ymin = 1e300, ymax = -1e300;
    auto grow = [&](double x, double y) {
        xmin = min(xmin, x), xmax = max(xmax, x), ymin = min(ymin, y), ymax = max(ymax, y);
    };
    for (auto &p : cal.points) grow(p.energy, p.value - p.Sigma()), grow(p.energy, p.value + p.Sigma());
    for (size_t i = 0; i < cal.segments.size(); i++)
    {
        const auto &s = cal.segments[i];
        xmin = min(xmin, s.emin), xmax = max(xmax, s.emax);
        if (!s.fitted) continue;
        for (size_t k = 0; k < s.band_e.size(); k++) grow(s.band_e[k], s.band_lo[k]), grow(s.band_e[k], s.band_hi[k]);
    }
    for (double m : marks) xmin = min(xmin, m), xmax = max(xmax, m);
    if (!(xmax > xmin)) xmax = xmin + 1.;
    if (!(ymax > ymin)) ymax = ymin + 1.;
    double dx = 0.04 * (xmax - xmin), dy = 0.12 * (ymax - ymin);
    TH1F *frame = c->DrawFrame(xmin - dx, ymin - dy, xmax + dx, ymax + dy);
    frame->SetTitle(";Beam energy (keV);Reference counts per monitor count");
    frame->GetYaxis()->SetTitle(Form("%s counts per %s count", cal.reference.c_str(), cal.monitor.c_str()));
    frame->GetYaxis()->SetTitleOffset(1.3);
    frame->GetYaxis()->SetMaxDigits(3); // x10^3 instead of 6-digit labels running into the title

    const vector<int> colors = {TColor::GetColor("#1f5fbf"), TColor::GetColor("#d9480f"), TColor::GetColor("#2b8a3e"),
                                TColor::GetColor("#862e9c"), TColor::GetColor("#8a6d00")};
    auto *leg = new TLegend(0.42, 0.12, 0.95, 0.32);
    leg->SetBorderSize(0);
    leg->SetFillStyle(0);
    leg->SetTextSize(0.032);
    leg->SetBit(kCanDelete);
    for (size_t i = 0; i < cal.segments.size(); i++)
    {
        const auto &s = cal.segments[i];
        int col       = colors[i % colors.size()];
        if (s.fitted)
        {
            // band: a light tint of the segment colour (X11 has no transparency), the curve on top
            if (!s.band_e.empty())
            {
                const size_t nb = s.band_e.size();
                auto *band      = new TGraph(2 * (int)nb);
                for (size_t k = 0; k < nb; k++)
                {
                    band->SetPoint((int)k, s.band_e[k], s.band_hi[k]);
                    band->SetPoint((int)(2 * nb - 1 - k), s.band_e[k], s.band_lo[k]);
                }
                float r = 0.f, gr = 0.f, b = 0.f;
                if (auto *tc = gROOT->GetColor(col)) tc->GetRGB(r, gr, b);
                const float t = 0.72f; // share of white
                band->SetFillColor(TColor::GetColor(r + (1.f - r) * t, gr + (1.f - gr) * t, b + (1.f - b) * t));
                band->SetLineWidth(0);
                band->SetBit(kCanDelete);
                band->Draw("F");
            }
            const int n = 100;
            auto *curve = new TGraph(n + 1);
            for (int k = 0; k <= n; k++)
            {
                double e = s.emin + (s.emax - s.emin) * k / n;
                curve->SetPoint(k, e, cal.EvalSegment(i, e));
            }
            curve->SetLineColor(col);
            curve->SetLineWidth(2);
            curve->SetBit(kCanDelete);
            curve->Draw("L");
            string label = (s.label.empty() ? Form("segment %zu", i + 1) : s.label) + Form(": pol%d, ", s.degree) +
                           Form("#chi^{2}/ndf = %.3g/%d, %s", s.chi2, s.ndf, s.bayesian ? "Bayesian" : "least squares");
            leg->AddEntry(curve, label.c_str(), "l");
        }
        if (i > 0)
        {
            auto *l = new TLine(s.emin, ymin - dy, s.emin, ymax + dy);
            l->SetLineStyle(2);
            l->SetLineColor(kGray + 2);
            l->SetBit(kCanDelete);
            l->Draw();
        }
    }
    // points, coloured by segment
    for (size_t i = 0; i <= cal.segments.size(); i++)
    {
        auto *g = new TGraphErrors();
        for (auto &p : cal.points)
        {
            int seg = cal.SegmentOf(p.energy);
            if ((i < cal.segments.size() && seg == (int)i) || (i == cal.segments.size() && seg < 0))
            {
                int k = g->GetN();
                g->SetPoint(k, p.energy, p.value);
                g->SetPointError(k, 0., p.Sigma());
            }
        }
        if (g->GetN() == 0)
        {
            delete g;
            continue;
        }
        int col = i < cal.segments.size() ? colors[i % colors.size()] : kGray + 1;
        g->SetMarkerStyle(i < cal.segments.size() ? 20 : 24);
        g->SetMarkerColor(col);
        g->SetLineColor(col);
        g->SetBit(kCanDelete);
        g->Draw("P");
        if (i == cal.segments.size()) leg->AddEntry(g, "outside every segment (not used)", "p");
    }
    // beam energies of the runs
    for (double m : marks)
    {
        double v = 0., err = 0.;
        if (!cal.Eval(m, v, err)) continue;
        auto *mk = new TGraph(1);
        mk->SetPoint(0, m, v);
        mk->SetMarkerStyle(29);
        mk->SetMarkerSize(1.8);
        mk->SetMarkerColor(kBlack);
        mk->SetBit(kCanDelete);
        mk->Draw("P");
    }
    for (auto &sg : cal.segments)
        if (sg.fitted && !sg.band_e.empty())
        {
            auto *bx = new TGraph(1);
            bx->SetFillColor(kGray);
            bx->SetBit(kCanDelete);
            leg->AddEntry(bx, Form("shaded: %.0f %% %s band", 100. * sg.band_cl, sg.bayesian ? "credible" : "confidence"), "f");
            break;
        }
    if (!marks.empty())
    {
        auto *mk = new TGraph(1);
        mk->SetMarkerStyle(29);
        mk->SetMarkerSize(1.8);
        mk->SetBit(kCanDelete);
        leg->AddEntry(mk, "runs (beam energy)", "p");
    }
    leg->Draw();
    c->Modified();
    c->Update();
    return c;
}

string CXFlux::Summary(const CXRunFlux &f, const string &monitor, const string &reference)
{
    auto pct = [](double v, double e) { return v != 0. ? 100. * e / fabs(v) : 0.; };
    ostringstream s;
    s << monitor << " counts: ";
    if (f.monitor_counts > 0.)
    {
        s << Form("%.6g +- %.3g", f.monitor_counts, f.monitor_err);
        if (f.monitor_mode == "hist1d") s << "  (integral of " << f.monitor_hist << ")";
        if (f.monitor_mode == "hist2d") s << "  (" << f.monitor_hist << ", channel " << f.monitor_channel << ")";
    } else
        s << "not set";
    s << "\nRun time: ";
    if (f.run_time > 0.)
        s << Form("%.0f s (%.2f h)", f.run_time, f.run_time / 3600.) << (f.time_mode == "run_info" ? "  (run_info)" : "  (typed in)");
    else
        s << "not set";
    s << Form("\nLive fraction: %.4g", f.live_fraction);
    if (f.live_fraction_err > 0.) s << Form(" +- %.2g", f.live_fraction_err);
    s << "\nBeam shape: ";
    if (f.HasShape())
    {
        s << f.shape_hist << " of " << gSystem->BaseName(f.shape_file.c_str()) << ", stored in "
          << gSystem->BaseName(f.run_file.c_str()) << ":" << kDirectory << "/" << kBeamShape;
        if (!f.shape_err_hist.empty()) s << "\nShape bin errors: from " << f.shape_err_hist;
        s << (f.HasRange() ? Form("\nShape range: %g-%g keV", f.shape_lo, f.shape_hi) : "\nShape range: the whole histogram");
        s << (f.HasFitRange() ? Form("\nFit range: %g-%g keV", f.fit_lo, f.fit_hi) : "\nFit range: the shape's range");
        s << "\nShape used: " << (f.UsesFit() ? "its fit (Gaussian with a low-energy tail)" : "the histogram");
        const CXShapeFit &sf = f.shape_fit;
        if (sf.ok)
        {
            s << Form("\nShape fit (%g-%g keV, %s): mu %.2f +- %.2f keV, sigma %.2f +- %.2f keV, tail k %.3f +- %.3f, "
                      "FWHM %.2f keV, chi2/ndf %.4g/%d",
                      sf.lo, sf.hi, sf.bayesian ? "Bayesian: posterior mean +- sd" : "least squares", sf.centroid,
                      sf.centroid_err, sf.sigma, sf.sigma_err, sf.tail, sf.tail_err, sf.FWHM(), sf.chi2, sf.ndf);
            if (sf.bayesian) s << Form(", MCMC acceptance %.0f %%", 100. * sf.acceptance);
        }
    }
    else
        s << "none (a Gaussian of the run's FWHM is used)";
    s << "\n";
    if (f.computed)
    {
        s << Form("Posterior (%d draws): mean +- sd (relative), 68.27 %% credible interval\n", f.samples)
          << Form("C(E_beam): %.5g +- %.2g (%.2g %%) %s counts per %s count\n", f.conversion, f.conversion_err,
                  pct(f.conversion, f.conversion_err), reference.c_str(), monitor.c_str())
          << Form("%s counts: %.5g +- %.2g (%.2g %%)\n", reference.c_str(), f.n_reference, f.n_reference_err,
                  pct(f.n_reference, f.n_reference_err))
          << Form("%s efficiency (over the beam): %.5g +- %.2g (%.2g %%)\n", reference.c_str(), f.efficiency,
                  f.efficiency_err, pct(f.efficiency, f.efficiency_err))
          << (f.transmission_samples > 0
                  ? Form("Transmission target -> %s (over the beam): %.5g +- %.2g (%.2g %%) [%.5g, %.5g]; "
                         "correction 1/T = %.5g +- %.2g\n",
                         reference.c_str(), f.transmission, f.transmission_err, pct(f.transmission, f.transmission_err),
                         f.transmission_lo, f.transmission_hi, f.inv_transmission, f.inv_transmission_err)
                  : Form("Transmission target -> %s: 1 (no absorber)\n", reference.c_str()))
          << Form("Gammas at the target during the run: %.5g +- %.2g (%.2g %%) [%.5g, %.5g]\n", f.n_gamma,
                  f.n_gamma_err, pct(f.n_gamma, f.n_gamma_err), f.n_gamma_lo, f.n_gamma_hi);
        if (f.rate > 0.)
            s << Form("Flux at the target: %.5g +- %.2g gammas/s (%.2g %%) [%.5g, %.5g]\n", f.rate, f.rate_err,
                      pct(f.rate, f.rate_err), f.rate_lo, f.rate_hi);
        else
            s << "Flux at the target: needs the run time\n";
        if (f.shape_assumed)
            s << Form("Beam shape: Gaussian, centroid %.1f keV, FWHM %.1f keV (assumed)\n", f.shape_centroid, f.shape_fwhm);
        else
            s << Form("Beam shape: centroid %.1f keV, FWHM %.1f keV (%s)\n", f.shape_centroid, f.shape_fwhm,
                      f.UsesFit() ? "of the fit" : "measured");
        if (!f.computed_at.empty()) s << "Computed " << f.computed_at << "\n";
    } else
        s << "Flux: not computed\n";
    if (!f.warnings.empty())
    {
        istringstream w(f.warnings);
        string line;
        while (getline(w, line))
            if (!line.empty()) s << "WARNING: " << line << "\n";
    }
    return s.str();
}

string CXFlux::CorrectionsSummary(const CXFluxCalibration &cal)
{
    ostringstream s;
    s << cal.reference << " efficiency: ";
    if (cal.efficiency.empty())
        s << "not given (1 is assumed)\n";
    else
    {
        s << cal.efficiency.size() << " point(s), linear interpolation\n";
        for (auto &p : cal.efficiency) s << Form("  %8.1f keV  %.5g +- %.2g\n", p.energy, p.value, p.error);
    }
    s << "Absorbers between the target and " << cal.reference << ": ";
    if (cal.absorbers.empty())
        s << "none (transmission 1)\n";
    else
    {
        s << "\n";
        for (auto &a : cal.absorbers)
        {
            s << Form("  %s: %.4g +- %.2g cm, attenuation length", a.name.c_str(), a.thickness, a.thickness_err);
            if (a.lengths.size() == 1) s << Form(" %.4g +- %.2g cm (all energies)", a.lengths[0].length, a.lengths[0].error);
            s << "\n";
            if (a.lengths.size() > 1)
                for (auto &l : a.lengths) s << Form("      %8.1f keV  %.4g +- %.2g cm\n", l.energy, l.length, l.error);
        }
    }
    return s.str();
}

namespace
{
    //! Energy range of the corrections plots: the tables and the marks, with a margin
    void PlotRange(const CXFluxCalibration &cal, const vector<double> &marks, double &lo, double &hi)
    {
        lo = 1e300;
        hi = -1e300;
        auto take = [&](double e) {
            lo = min(lo, e);
            hi = max(hi, e);
        };
        for (auto &p : cal.efficiency) take(p.energy);
        for (auto &a : cal.absorbers)
            for (auto &l : a.lengths) take(l.energy);
        for (double m : marks)
            if (m > 0.) take(m);
        for (auto &p : cal.points) take(p.energy);
        if (!(hi > lo))
        {
            double c = hi > 0. && hi < 1e299 ? hi : 5000.;
            lo       = 0.8 * c;
            hi       = 1.2 * c;
        }
        double pad = 0.05 * (hi - lo);
        lo         = max(0., lo - pad);
        hi += pad;
    }

    void MarkEnergies(const vector<double> &marks, double ylo, double yhi)
    {
        for (double m : marks)
        {
            if (!(m > 0.)) continue;
            auto *l = new TLine(m, ylo, m, yhi);
            l->SetLineStyle(3);
            l->SetLineColor(kGray + 1);
            l->SetBit(kCanDelete);
            l->Draw();
        }
    }
} // namespace

TCanvas *CXFlux::DrawEfficiency(const CXFluxCalibration &cal, const vector<double> &marks, const char *name)
{
    if (auto *old = gROOT->GetListOfCanvases()->FindObject(name)) delete old;
    auto *c = new TCanvas(name, Form("%s efficiency", cal.reference.c_str()), 900, 550);
    c->SetLeftMargin(0.12);
    double lo, hi;
    PlotRange(cal, marks, lo, hi);
    double ymax = 0.;
    for (auto &p : cal.efficiency) ymax = max(ymax, p.value + p.error);
    if (!(ymax > 0.)) ymax = 1.;
    auto *frame = c->DrawFrame(lo, 0., hi, 1.25 * ymax);
    frame->SetTitle(Form("Full-energy efficiency of %s;Energy (keV);Efficiency", cal.reference.c_str()));
    frame->GetYaxis()->SetTitleOffset(1.3);
    if (cal.efficiency.empty())
    {
        auto *t = new TLatex(0.5, 0.5, "No efficiency given: 1 is assumed");
        t->SetNDC();
        t->SetTextAlign(22);
        t->SetTextFont(42);
        t->SetBit(kCanDelete);
        t->Draw();
    } else
    {
        // posterior mean and central 68 % credible band: points drawn independently, linearly interpolated
        const int color = TColor::GetColor("#1f5fbf");
        const int n     = 400, ndraws = 4000;
        vector<double> grid(n + 1);
        for (int i = 0; i <= n; i++) grid[i] = lo + (hi - lo) * i / n;
        vector<vector<double>> draws(n + 1);
        for (auto &d : draws) d.reserve(ndraws);
        cal.SampleEfficiency(grid, ndraws, [&](const vector<double> &v) {
            for (int i = 0; i <= n; i++) draws[i].push_back(v[i]);
        });
        auto *line = new TGraph;
        auto *band = new TGraph;
        for (int i = 0; i <= n; i++)
        {
            CXPosterior p = CXPosterior::Of(draws[i]);
            line->SetPoint(i, grid[i], p.mean);
            band->SetPoint(i, grid[i], p.hi);
            band->SetPoint(2 * n + 1 - i, grid[i], p.lo);
        }
        band->SetFillColor(TColor::GetColor("#c9d9f2"));
        band->SetLineWidth(0);
        band->SetBit(kCanDelete);
        band->Draw("F");
        line->SetLineColor(color);
        line->SetLineWidth(2);
        line->SetBit(kCanDelete);
        line->Draw("L");
        auto *pts = new TGraphErrors;
        for (auto &p : cal.efficiency)
        {
            int n = pts->GetN();
            pts->SetPoint(n, p.energy, p.value);
            pts->SetPointError(n, 0., p.error);
        }
        pts->SetMarkerStyle(20);
        pts->SetMarkerColor(color);
        pts->SetLineColor(color);
        pts->SetBit(kCanDelete);
        pts->Draw("P");
    }
    MarkEnergies(marks, 0., 1.25 * ymax);
    c->Modified();
    c->Update();
    return c;
}

TCanvas *CXFlux::DrawTransmission(const CXFluxCalibration &cal, const vector<double> &marks, const char *name)
{
    if (auto *old = gROOT->GetListOfCanvases()->FindObject(name)) delete old;
    auto *c = new TCanvas(name, Form("Transmission target -> %s", cal.reference.c_str()), 900, 550);
    c->SetLeftMargin(0.12);
    double lo, hi;
    PlotRange(cal, marks, lo, hi);
    auto *frame = c->DrawFrame(lo, 0., hi, 1.1);
    frame->SetTitle(Form("Transmission from the target to %s;Energy (keV);Transmission", cal.reference.c_str()));
    frame->GetYaxis()->SetTitleOffset(1.3);
    auto *leg = new TLegend(0.45, 0.15, 0.95, 0.15 + 0.05 * (cal.absorbers.size() + 1));
    leg->SetBorderSize(0);
    leg->SetFillStyle(0);
    leg->SetBit(kCanDelete);
    const vector<int> colors = {TColor::GetColor("#d9480f"), TColor::GetColor("#2b8a3e"), TColor::GetColor("#862e9c"),
                                TColor::GetColor("#8a6d00"), TColor::GetColor("#0b7285")};
    const int n = 400;
    for (size_t k = 0; k < cal.absorbers.size(); k++)
    {
        CXFluxCalibration one;
        one.absorbers = {cal.absorbers[k]};
        auto *g       = new TGraph;
        for (int i = 0; i <= n; i++)
        {
            double e = lo + (hi - lo) * i / n;
            g->SetPoint(i, e, one.Transmission(e));
        }
        g->SetLineColor(colors[k % colors.size()]);
        g->SetLineStyle(2);
        g->SetLineWidth(2);
        g->SetBit(kCanDelete);
        g->Draw("L");
        leg->AddEntry(g, Form("%s, %.3g cm", cal.absorbers[k].name.c_str(), cal.absorbers[k].thickness), "l");
    }
    // total: posterior mean and central 68.27 % credible band (Bayesian draws of the absorbers)
    const int color = TColor::GetColor("#1f5fbf");
    auto *band      = new TGraph;
    auto *tot       = new TGraph;
    vector<double> grid(n + 1);
    for (int i = 0; i <= n; i++) grid[i] = lo + (hi - lo) * i / n;
    const int ndraws = 4000;
    vector<vector<double>> draws(n + 1);
    for (auto &d : draws) d.reserve(ndraws);
    cal.SampleTransmission(grid, ndraws, [&](const vector<double> &T) {
        for (int i = 0; i <= n; i++) draws[i].push_back(T[i]);
    });
    for (int i = 0; i <= n; i++)
    {
        CXPosterior p = CXPosterior::Of(draws[i]);
        tot->SetPoint(i, grid[i], p.mean);
        band->SetPoint(i, grid[i], p.hi);
        band->SetPoint(2 * n + 1 - i, grid[i], p.lo);
    }
    band->SetFillColor(TColor::GetColor("#c9d9f2"));
    band->SetLineWidth(0);
    band->SetBit(kCanDelete);
    band->Draw("F");
    tot->SetLineColor(color);
    tot->SetLineWidth(3);
    tot->SetBit(kCanDelete);
    tot->Draw("L");
    leg->AddEntry(tot, cal.absorbers.empty() ? "no absorber" : "total: posterior mean, 68 % credible band", "l");
    // the legend (right half) where no curve passes: bottom, middle or top of the frame
    {
        c->Update();
        const double fy1 = c->GetBottomMargin(), fy2 = 1. - c->GetTopMargin(), ymax = 1.1;
        const double h   = 0.05 * (cal.absorbers.size() + 1);
        auto to_t        = [&](double ndc) { return (ndc - fy1) / (fy2 - fy1) * ymax; };
        vector<TGraph *> graphs = {band, tot};
        for (auto *o : *c->GetListOfPrimitives())
            if (auto *g = dynamic_cast<TGraph *>(o)) graphs.push_back(g);
        double y1 = fy1 + 0.05;
        for (double cand : {fy1 + 0.05, 0.5 * (fy1 + fy2) - 0.5 * h, fy2 - 0.05 - h})
        {
            double tlo = to_t(cand) - 0.02, thi = to_t(cand + h) + 0.02;
            bool free = true;
            for (auto *g : graphs)
                for (int i = 0; i < g->GetN() && free; i++)
                    if (g->GetX()[i] >= lo + 0.4 * (hi - lo) && g->GetY()[i] >= tlo && g->GetY()[i] <= thi) free = false;
            if (free)
            {
                y1 = cand;
                break;
            }
        }
        // (a legend not painted yet holds its NDC position in Y1, Y2)
        leg->SetY1(y1);
        leg->SetY2(y1 + h);
    }
    leg->Draw();
    MarkEnergies(marks, 0., 1.1);
    c->Modified();
    c->Update();
    return c;
}

TCanvas *CXFlux::DrawGammaPerKeV(TH1 *g, const string &title, double beam_energy, const CXRunFlux &f, const char *name)
{
    if (g == nullptr) return nullptr;
    if (auto *old = gROOT->GetListOfCanvases()->FindObject(name)) delete old;
    auto *c = new TCanvas(name, title.c_str(), 900, 550);
    c->SetLeftMargin(0.12);
    c->SetRightMargin(0.04);
    g->SetTitle(title.c_str());
    g->SetLineColor(TColor::GetColor("#1f5fbf"));
    g->SetLineWidth(2);
    g->SetStats(false);
    g->GetYaxis()->SetTitleOffset(1.3);
    g->SetBit(kCanDelete);
    double ymax = g->GetMaximum();
    g->SetMaximum(1.3 * ymax); // room for the text above the curve
    g->Draw("hist");
    c->Update();
    auto vline  = [&](double x, int style, int color) {
        auto *l = new TLine(x, 0., x, ymax);
        l->SetLineStyle(style);
        l->SetLineColor(color);
        l->SetBit(kCanDelete);
        l->Draw();
    };
    if (beam_energy > 0.) vline(beam_energy, 2, kGray + 2);
    if (f.shape_fwhm > 0.)
    {
        TString first = f.rate > 0. ? Form("#Phi = %.4g #pm %.2g #gamma/s", f.rate, f.rate_err)
                                    : Form("N_{#gamma} = %.4g #pm %.2g", f.n_gamma, f.n_gamma_err);
        auto *t = new TLatex(0.94, 0.85, Form("#splitline{%s}{FWHM %.1f keV, centroid %.1f keV%s}", first.Data(),
                                              f.shape_fwhm, f.shape_centroid, f.shape_assumed ? " (Gaussian)" : ""));
        t->SetNDC();
        t->SetTextAlign(32);
        t->SetTextSize(0.035);
        t->SetTextFont(42);
        t->SetBit(kCanDelete);
        t->Draw();
    }
    c->Modified();
    c->Update();
    return c;
}
