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
#include "TSystem.h"

#include "CXBayesianFitter.h"

using namespace std;

const char *CXFlux::kDirectory   = "flux";
const char *CXFlux::kBeamShape   = "beam_shape";
const char *CXFlux::kGammaPerKeV = "gamma_per_keV";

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

bool CXFluxCalibration::ReadPoints(const string &file, double unit, vector<CXFluxCalPoint> &out, string &error)
{
    ifstream in(file);
    if (!in)
    {
        error = "cannot read " + file;
        return false;
    }
    out.clear();
    string line;
    while (getline(in, line))
    {
        for (auto &ch : line)
            if (ch == ',' || ch == ';' || ch == '\t') ch = ' ';
        size_t first = line.find_first_not_of(' ');
        if (first == string::npos || line[first] == '#') continue;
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

bool CXFlux::WriteRunObjects(const string &file, const vector<TH1 *> &objects, string &error)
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
    for (TH1 *o : objects)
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
        shape.reset(ReadRunObject(flux.run_file, kBeamShape));
        if (!shape)
        {
            error = "cannot read " + flux.run_file + ":" + kDirectory + "/" + kBeamShape;
            return false;
        }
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
        shape.reset(GaussianShape(beam_energy, fwhm, kBeamShape));
        flux.shape_centroid = beam_energy;
        flux.shape_fwhm     = fwhm;
        flux.shape_assumed  = true;
        if (!(user_fwhm > 0.))
            flux.warnings += Form("no beam shape and no run FWHM: Gaussian of the suite's default FWHM %.1f keV\n", fwhm);
    }

    flux.n_gamma   = flux.conversion * flux.monitor_counts;
    double rel_c   = flux.conversion != 0. ? flux.conversion_err / flux.conversion : 0.;
    double rel_m   = flux.monitor_err > 0. ? flux.monitor_err / flux.monitor_counts : 0.;
    flux.n_gamma_err = fabs(flux.n_gamma) * sqrt(rel_c * rel_c + rel_m * rel_m);

    if (!flux.shape_assumed && user_fwhm > 0. && flux.shape_fwhm > 0. && fabs(flux.shape_fwhm - user_fwhm) > fwhm_tolerance * user_fwhm)
        flux.warnings += Form("measured beam FWHM %.1f keV differs from the run's %.1f keV by %.1f %% (more than %.0f %%)\n",
                              flux.shape_fwhm, user_fwhm, 100. * (flux.shape_fwhm - user_fwhm) / user_fwhm,
                              100. * fwhm_tolerance);
    if (!flux.shape_assumed && fabs(flux.shape_centroid - beam_energy) > 0.5 * max(flux.shape_fwhm, 1.))
        flux.warnings += Form("beam shape centroid %.1f keV is far from the run's beam energy %.1f keV\n",
                              flux.shape_centroid, beam_energy);

    unique_ptr<TH1D> g(MakeGammaPerKeV(shape.get(), flux.n_gamma, kGammaPerKeV));
    if (!g)
    {
        error = "the beam shape has a null integral";
        return false;
    }
    if (!WriteRunObjects(flux.run_file, {g.get()}, error)) return false;
    flux.computed = true;
    return true;
}

TCanvas *CXFlux::DrawCalibration(const CXFluxCalibration &cal, const vector<double> &marks, const char *name)
{
    if (cal.points.empty() && cal.segments.empty()) return nullptr;
    if (auto *old = gROOT->GetListOfCanvases()->FindObject(name)) delete old;
    auto *c = new TCanvas(name, Form("Flux calibration (gammas per %s count)", cal.monitor.c_str()), 900, 550);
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
    frame->SetTitle(";Beam energy (keV);Gammas per monitor count");
    frame->GetYaxis()->SetTitle(Form("Gammas per %s count", cal.monitor.c_str()));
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

string CXFlux::Summary(const CXRunFlux &f, const string &monitor)
{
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
        s << Form("%.0f s (%.2f h)", f.run_time, f.run_time / 3600.) << (f.time_mode == "run_info" ? "  (run_info)" : "");
    else
        s << "not set";
    s << "\nBeam shape: ";
    if (f.HasShape())
        s << f.shape_hist << " of " << gSystem->BaseName(f.shape_file.c_str()) << ", stored in "
          << gSystem->BaseName(f.run_file.c_str()) << ":" << kDirectory << "/" << kBeamShape;
    else
        s << "none (a Gaussian of the run's FWHM is used)";
    s << "\n";
    if (f.computed)
    {
        s << Form("Conversion C(E_beam): %.5g +- %.2g gammas per %s count (%.2g %%)\n", f.conversion, f.conversion_err,
                  monitor.c_str(), f.conversion != 0. ? 100. * f.conversion_err / f.conversion : 0.);
        s << Form("Total gammas: %.5g +- %.2g (%.2g %%)", f.n_gamma, f.n_gamma_err,
                  f.n_gamma != 0. ? 100. * f.n_gamma_err / f.n_gamma : 0.);
        if (f.run_time > 0.) s << Form(", %.4g gammas/s", f.n_gamma / f.run_time);
        if (f.shape_assumed)
            s << Form("\nBeam shape: Gaussian, centroid %.1f keV, FWHM %.1f keV (assumed)\n", f.shape_centroid, f.shape_fwhm);
        else
            s << Form("\nBeam shape: centroid %.1f keV, FWHM %.1f keV (measured)\n", f.shape_centroid, f.shape_fwhm);
        if (!f.computed_at.empty()) s << "Computed " << f.computed_at << "\n";
    } else
        s << "Gammas per keV: not computed\n";
    if (!f.warnings.empty())
    {
        istringstream w(f.warnings);
        string line;
        while (getline(w, line))
            if (!line.empty()) s << "WARNING: " << line << "\n";
    }
    return s.str();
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
    g->Draw("hist");
    c->Update();
    double ymax = g->GetMaximum();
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
        auto *t = new TLatex(0.62, 0.82, Form("#splitline{N_{#gamma} = %.4g #pm %.2g}{FWHM %.1f keV, centroid %.1f keV%s}",
                                              f.n_gamma, f.n_gamma_err, f.shape_fwhm, f.shape_centroid,
                                              f.shape_assumed ? " (Gaussian)" : ""));
        t->SetNDC();
        t->SetTextSize(0.035);
        t->SetTextFont(42);
        t->SetBit(kCanDelete);
        t->Draw();
    }
    c->Modified();
    c->Update();
    return c;
}
