/********************************************************************************
 *   Full-energy add-back efficiency of one detector of an analysis suite      *
 *                                                                              *
 *   This software is governed by the CeCILL-B license under French law.       *
 ********************************************************************************/

#include "CXSuiteEfficiency.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <ctime>
#include <memory>
#include <regex>
#include <sstream>

#include "TAxis.h"
#include "TCanvas.h"
#include "TClass.h"
#include "TColor.h"
#include "TF1.h"
#include "TFile.h"
#include "TFitResult.h"
#include "TGraph.h"
#include "TKey.h"
#include "TLatex.h"
#include "TLegend.h"
#include "TLine.h"
#include "TMatrixDSym.h"
#include "TNamed.h"
#include "TROOT.h"

using namespace std;

namespace
{
    string Now()
    {
        time_t t = time(nullptr);
        char buf[32];
        strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", localtime(&t));
        return buf;
    }

    void Walk(TDirectory *d, const string &prefix, vector<string> &out)
    {
        TIter next(d->GetListOfKeys());
        while (auto *k = (TKey *)next())
        {
            TClass *cl = TClass::GetClass(k->GetClassName());
            if (cl == nullptr) continue;
            string path = prefix.empty() ? k->GetName() : prefix + "/" + k->GetName();
            if (cl->InheritsFrom(TDirectory::Class()))
            {
                if (auto *sub = d->GetDirectory(k->GetName())) Walk(sub, path, out);
            } else if (cl->InheritsFrom(TF1::Class()) && find(out.begin(), out.end(), path) == out.end())
                out.push_back(path); // one entry per name (several cycles)
        }
    }
} // namespace

// ---- CXDetectorEfficiency

TF1 *CXDetectorEfficiency::MakeTF1(const char *name) const
{
    if (Empty()) return nullptr;
    auto *f = new TF1(name, formula.c_str(), xmin, xmax);
    if (f->GetNpar() != (int)params.size() || f->GetFormula() == nullptr || !f->GetFormula()->IsValid())
    {
        delete f;
        return nullptr;
    }
    for (int i = 0; i < f->GetNpar(); i++)
    {
        f->SetParameter(i, params[i]);
        f->SetParError(i, i < (int)param_errors.size() ? param_errors[i] : 0.);
        if (i < (int)par_names.size()) f->SetParName(i, par_names[i].c_str());
    }
    f->SetNpx(1000);
    return f;
}

bool CXDetectorEfficiency::Eval(double e, double &eff, double &err) const
{
    eff = err = 0.;
    unique_ptr<TF1> f(MakeTF1("cx_efficiency_eval"));
    if (!f) return false;
    eff          = f->Eval(e);
    const int np = f->GetNpar();
    vector<double> grad(np, 0.);
    double x = e;
    f->GradientPar(&x, grad.data());
    double var = 0.;
    if (HasCovariance() && (int)covariance.size() == np * np)
    {
        for (int i = 0; i < np; i++)
            for (int j = 0; j < np; j++) var += grad[i] * covariance[i * np + j] * grad[j];
    } else
        for (int i = 0; i < np && i < (int)param_errors.size(); i++) var += pow(grad[i] * param_errors[i], 2);
    err = sqrt(max(0., var));
    return true;
}

string CXDetectorEfficiency::RangeWarning(double e) const
{
    if (Empty()) return "no efficiency";
    if (e < xmin || e > xmax) return Form("outside the function's range %.0f-%.0f keV", xmin, xmax);
    if (HasDataRange() && (e < data_lo || e > data_hi))
        return Form("extrapolated: the fit's data cover %.0f-%.0f keV", data_lo, data_hi);
    return "";
}

// ---- import

vector<string> CXEfficiency::ListFunctions(const string &file)
{
    vector<string> out;
    unique_ptr<TFile> f(TFile::Open(file.c_str(), "READ"));
    if (!f || f->IsZombie()) return out;
    Walk(f.get(), "", out);
    return out;
}

bool CXEfficiency::Import(const string &file, const string &path, CXDetectorEfficiency &eff, string &error)
{
    unique_ptr<TFile> f(TFile::Open(file.c_str(), "READ"));
    if (!f || f->IsZombie())
    {
        error = "cannot open " + file;
        return false;
    }
    auto *src = dynamic_cast<TF1 *>(f->Get(path.c_str()));
    if (src == nullptr)
    {
        error = "no TF1 " + path + " in " + file;
        return false;
    }
    if (src->GetFormula() == nullptr)
    {
        error = path + " is not a formula function (compiled C++ function): it cannot be copied";
        return false;
    }
    CXDetectorEfficiency e;
    e.formula = src->GetExpFormula().Data();
    src->GetRange(e.xmin, e.xmax);
    const int np = src->GetNpar();
    for (int i = 0; i < np; i++)
    {
        e.par_names.push_back(src->GetParName(i));
        e.params.push_back(src->GetParameter(i));
        e.param_errors.push_back(src->GetParError(i));
    }
    e.source_file   = file;
    e.source_object = path;
    e.imported_at   = Now();

    // the copy must be the same function
    unique_ptr<TF1> copy(e.MakeTF1("cx_efficiency_check"));
    if (!copy)
    {
        error = "the formula of " + path + " cannot be rebuilt: " + e.formula;
        return false;
    }
    for (int i = 0; i < np; i++)
        if (copy->GetParNumber(e.par_names[i].c_str()) != i)
        {
            error = "the parameters of the rebuilt function are in another order";
            return false;
        }
    for (int k = 0; k <= 20; k++)
    {
        double x = e.xmin + (e.xmax - e.xmin) * k / 20., a = src->Eval(x), b = copy->Eval(x);
        if (!(fabs(a - b) <= 1e-9 * max(fabs(a), 1e-300)) && !(std::isnan(a) && std::isnan(b)))
        {
            error = Form("the rebuilt function differs from %s at %g keV (%g instead of %g)", path.c_str(), x, b, a);
            return false;
        }
    }

    // covariance of the fit, when the TFitResult was saved next to it
    string result = path + "_result";
    if (auto *r = dynamic_cast<TFitResult *>(f->Get(result.c_str())))
    {
        bool same = (int)r->NPar() == np;
        for (int i = 0; same && i < np; i++)
            same = fabs(r->Parameter(i) - e.params[i]) <= 1e-6 * max(fabs(e.params[i]), 1e-12);
        if (same)
        {
            TMatrixDSym cov = r->GetCovarianceMatrix();
            if (cov.GetNrows() == np)
            {
                for (int i = 0; i < np; i++)
                    for (int j = 0; j < np; j++) e.covariance.push_back(cov(i, j));
                e.covariance_source = result;
            }
        }
        if (e.covariance.empty())
            e.notes += result + " does not match the function (other parameters): errors without correlations\n";
    } else
        e.notes += "no " + result + " in the file: errors from the parameter errors, without correlations\n";

    // energy range of the fitted data
    if (auto *n = dynamic_cast<TNamed *>(f->Get((path + "_range").c_str())))
    {
        smatch m;
        string t = n->GetTitle();
        double lo = 0., hi = 0.;
        if (regex_search(t, m, regex("data_min_keV=([-+0-9.eE]+)"))) lo = stod(m[1]);
        if (regex_search(t, m, regex("data_max_keV=([-+0-9.eE]+)"))) hi = stod(m[1]);
        if (hi > lo) e.data_lo = lo, e.data_hi = hi;
    }
    eff = e;
    return true;
}

string CXEfficiency::PathForDetector(const string &path, const string &from, const string &to)
{
    auto lower = [](string s) {
        for (auto &c : s) c = (char)tolower((unsigned char)c);
        return s;
    };
    vector<string> parts;
    stringstream ss(path);
    for (string p; getline(ss, p, '/');) parts.push_back(p);
    bool found = false;
    for (auto &p : parts)
        if (lower(p) == lower(from))
        {
            p     = to;
            found = true;
        }
    if (!found) return "";
    string out;
    for (size_t i = 0; i < parts.size(); i++) out += (i ? "/" : "") + parts[i];
    return out;
}

// ---- display

string CXEfficiency::Summary(const CXDetectorEfficiency &e)
{
    if (e.Empty()) return "No efficiency: import a fit function (TF1) from a ROOT file.";
    ostringstream s;
    s << "Full-energy add-back efficiency\n"
      << "From " << e.source_file << ":" << e.source_object << " (imported " << e.imported_at << ")\n"
      << "f(E) = " << e.formula << "\n"
      << Form("Function range %.1f-%.1f keV", e.xmin, e.xmax);
    if (e.HasDataRange()) s << Form("; fitted data %.1f-%.1f keV", e.data_lo, e.data_hi);
    s << "\nParameters:\n";
    for (size_t i = 0; i < e.params.size(); i++)
        s << Form("  %-8s = %.6g +- %.3g\n", i < e.par_names.size() ? e.par_names[i].c_str() : Form("p%zu", i), e.params[i],
                  i < e.param_errors.size() ? e.param_errors[i] : 0.);
    s << "Errors: " << (e.HasCovariance() ? "covariance of the fit (" + e.covariance_source + ")" : string("parameter errors, no correlations"))
      << "\n";
    if (!e.notes.empty()) s << e.notes;
    s << "Values:\n";
    for (double x : {500., 1000., 1332.5, 2000., 3000., 5000., 7000.})
    {
        double v, err;
        if (x < e.xmin || x > e.xmax || !e.Eval(x, v, err)) continue;
        string w = e.RangeWarning(x);
        s << Form("  e(%6.1f keV) = %.5g +- %.2g (%.1f %%)%s\n", x, v, err, v > 0. ? 100. * err / v : 0., w.empty() ? "" : "  extrapolated");
    }
    return s.str();
}

TCanvas *CXEfficiency::Draw(const CXDetectorEfficiency &e, const string &title, const char *name)
{
    unique_ptr<TF1> f(e.MakeTF1("cx_efficiency_draw"));
    if (!f) return nullptr;
    if (auto *old = gROOT->GetListOfCanvases()->FindObject(name)) delete old;
    auto *c = new TCanvas(name, title.c_str(), 900, 550);
    c->SetLeftMargin(0.12);
    c->SetRightMargin(0.04);
    c->SetTickx();
    c->SetTicky();

    // the whole function over 200 keV - 10 MeV, whatever its range and the data's, with its 1 sigma band
    const double lo = 200., hi = 10000.;
    const int n     = 600;
    vector<double> xs, vs, es;
    double ymax = 0.;
    for (int i = 0; i < n; i++)
    {
        double x = lo + (hi - lo) * i / (n - 1.), v, err;
        e.Eval(x, v, err);
        if (!std::isfinite(v) || !std::isfinite(err)) continue;
        xs.push_back(x), vs.push_back(v), es.push_back(err);
        ymax = max(ymax, v); // the scale follows the curve: an extrapolated band may be much wider
    }
    if (xs.empty()) return nullptr;
    const int m = xs.size();
    auto *band  = new TGraph(2 * m);
    auto *line  = new TGraph(m);
    for (int i = 0; i < m; i++)
    {
        line->SetPoint(i, xs[i], vs[i]);
        band->SetPoint(i, xs[i], vs[i] + es[i]);
        band->SetPoint(2 * m - 1 - i, xs[i], vs[i] - es[i]);
    }
    ymax *= 1.25;
    band->SetTitle(Form("%s;Energy (keV);Full-energy add-back efficiency", title.c_str()));
    band->SetFillColor(TColor::GetColor(0.75f, 0.85f, 1.f));
    band->SetLineColor(TColor::GetColor(0.75f, 0.85f, 1.f));
    band->Draw("AF");
    band->GetXaxis()->SetLimits(lo, hi);
    band->SetMinimum(0.);
    band->SetMaximum(ymax);
    line->SetLineColor(kAzure + 2);
    line->SetLineWidth(2);
    line->Draw("L");

    auto *leg = new TLegend(0.6, 0.68, 0.95, 0.85);
    leg->SetBorderSize(0);
    leg->SetFillStyle(0);
    leg->AddEntry(line, "efficiency", "l");
    leg->AddEntry(band, e.HasCovariance() ? "1#sigma (fit covariance)" : "1#sigma (parameter errors)", "f");
    if (e.HasDataRange())
    {
        // the fitted data range: outside it the curve is extrapolated
        for (double x : {e.data_lo, e.data_hi})
        {
            auto *l = new TLine(x, 0., x, ymax);
            l->SetLineStyle(2);
            l->SetLineColor(kGray + 2);
            l->Draw();
            if (x == e.data_lo) leg->AddEntry(l, Form("fitted data %.0f-%.0f keV", e.data_lo, e.data_hi), "l");
        }
    }
    leg->Draw();
    c->Modified();
    c->Update();
    return c;
}
