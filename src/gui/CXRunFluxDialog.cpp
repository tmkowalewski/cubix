/********************************************************************************
 *   Dialog to set the beam flux of one run of an analysis suite                *
 *                                                                              *
 *   This software is governed by the CeCILL-B license under French law.       *
 ********************************************************************************/

#include "CXRunFluxDialog.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <sstream>

#include "TClass.h"
#include "TFile.h"
#include "TGButton.h"
#include "TGComboBox.h"
#include "TGFileDialog.h"
#include "TGLabel.h"
#include "TGNumberEntry.h"
#include "TGTextEntry.h"
#include "TGTextView.h"
#include "TH1D.h"
#include "TKey.h"
#include "TSystem.h"

#include "CXAnalysisSuite.h"
#include "CXBayesianFitter.h"
#include "CXBashColor.h"
#include "CXDialogBox.h"
#include "CXMainWindow.h"

using namespace std;

namespace
{
TGLabel *AddRow(TGCompositeFrame *parent, const char *label, TGTextEntry *&entry, const char *value, const char *tip)
{
    auto *hf = new TGHorizontalFrame(parent);
    auto *l  = new TGLabel(hf, label);
    hf->AddFrame(l, new TGLayoutHints(kLHintsCenterY | kLHintsLeft, 0, 5, 0, 0));
    entry = new TGTextEntry(hf, value);
    entry->Resize(140, entry->GetDefaultHeight());
    if (tip) entry->SetToolTipText(tip);
    hf->AddFrame(entry, new TGLayoutHints(kLHintsCenterY | kLHintsLeft, 0, 10, 0, 0));
    auto *src = new TGLabel(hf, "");
    src->SetTextJustify(kTextLeft);
    hf->AddFrame(src, new TGLayoutHints(kLHintsCenterY | kLHintsLeft | kLHintsExpandX));
    parent->AddFrame(hf, new TGLayoutHints(kLHintsTop | kLHintsLeft | kLHintsExpandX, 0, 0, 3, 3));
    return src;
}

TGTextButton *AddButton(TGCompositeFrame *parent, CXRunFluxDialog *dlg, const char *text, int id, const char *tip)
{
    auto *b = new TGTextButton(parent, text, id);
    if (tip) b->SetToolTipText(tip);
    b->Connect("Clicked()", "CXRunFluxDialog", dlg, Form("HandleButtons(=%d)", id));
    parent->AddFrame(b, new TGLayoutHints(kLHintsLeft, 0, 5, 3, 3));
    return b;
}

string Num(double v) { return v != 0. ? string(Form("%.10g", v)) : string(); }

bool ParseNumber(const char *text, double &v)
{
    TString s = TString(text).Strip(TString::kBoth);
    if (s.IsNull())
    {
        v = 0.;
        return true;
    }
    if (!s.IsFloat()) return false;
    v = s.Atof();
    return true;
}
} // namespace

vector<string> CXRunFluxDialog::ListHistograms(const string &file, bool one_d, bool two_d)
{
    vector<string> out;
    TDirectory *sav = gDirectory;
    unique_ptr<TFile> f(TFile::Open(file.c_str(), "READ"));
    gDirectory = sav;
    if (!f || f->IsZombie()) return out;
    function<void(TDirectory *, const string &)> walk = [&](TDirectory *d, const string &path) {
        for (TObject *o : *d->GetListOfKeys())
        {
            auto *k  = static_cast<TKey *>(o);
            TClass *c = TClass::GetClass(k->GetClassName());
            if (c == nullptr) continue;
            string p = path.empty() ? k->GetName() : path + "/" + k->GetName();
            if (c->InheritsFrom(TDirectory::Class()))
            {
                if (auto *sub = d->GetDirectory(k->GetName())) walk(sub, p);
            } else if (c->InheritsFrom("TH1") && !c->InheritsFrom("TH3"))
            {
                bool is2d = c->InheritsFrom("TH2");
                if ((is2d && two_d) || (!is2d && one_d))
                    if (find(out.begin(), out.end(), p) == out.end()) out.push_back(p); // one entry per name (cycles)
            }
        }
    };
    walk(f.get(), "");
    return out;
}

CXRunFluxDialog::CXRunFluxDialog(const TGWindow *main, const RunInfo &run, const CXFluxCalibration &cal,
                                 double fwhm_tolerance, const CXRunFlux &flux, Done done)
    : TGTransientFrame(gClient->GetRoot(), main, 760, 600), fRun(run), fCal(cal), fFWHMTolerance(fwhm_tolerance),
      fFlux(flux), fDone(std::move(done))
{
    SetCleanup(kDeepCleanup);
    SetWindowName(Form("Beam flux of the run %s", run.name.c_str()));
    const string monitor = fCal.monitor;

    TString head = Form("Run %s: beam energy %.1f keV", run.name.c_str(), run.beam_energy);
    if (run.beam_fwhm > 0.) head += Form(", FWHM %.1f keV (given)", run.beam_fwhm);
    auto *hl = new TGLabel(this, head);
    hl->SetTextJustify(kTextLeft);
    AddFrame(hl, new TGLayoutHints(kLHintsTop | kLHintsLeft, 10, 10, 10, 5));

    // ---- run file
    auto *g = new TGGroupFrame(this, "Histogram file of the run (receives the flux/ folder; nothing else is changed)",
                               kVerticalFrame);
    g->SetTextColor(CXblue);
    fRunFile = new TGComboBox(g);
    vector<string> files = run.files;
    if (!fFlux.run_file.empty() && find(files.begin(), files.end(), fFlux.run_file) == files.end())
        files.insert(files.begin(), fFlux.run_file);
    string selected = !fFlux.run_file.empty() ? fFlux.run_file : run.preferred_file;
    int isel        = 0;
    for (size_t i = 0; i < files.size(); i++)
    {
        fRunFile->AddEntry(files[i].c_str(), i);
        if (files[i] == selected) isel = i;
    }
    if (!files.empty()) fRunFile->Select(isel, kFALSE);
    fRunFile->Resize(720, 22);
    g->AddFrame(fRunFile, new TGLayoutHints(kLHintsTop | kLHintsLeft | kLHintsExpandX, 0, 0, 3, 3));
    AddFrame(g, new TGLayoutHints(kLHintsTop | kLHintsExpandX, 10, 10, 5, 5));

    // ---- monitor
    g = new TGGroupFrame(this, Form("Beam monitor (%s) counts", monitor.c_str()), kVerticalFrame);
    g->SetTextColor(CXblue);
    fMonitorSource = AddRow(g, "Counts", fCounts, Num(fFlux.monitor_counts).c_str(), "Number of beam-monitor counts of the run");
    AddRow(g, "Error  ", fCountsErr, Num(fFlux.monitor_err).c_str(), "Error on the counts (empty: sqrt(counts))");
    AddButton(g, this, "From histogram...", kMonitorHist,
              "Integral of a histogram of the run file: a 1D histogram (whole range), or one channel (y) of a "
              "2D channel vs ADC/energy histogram, integrated over x");
    AddFrame(g, new TGLayoutHints(kLHintsTop | kLHintsExpandX, 10, 10, 5, 5));

    // ---- run time
    // (read from run_info of the run file when not known yet)
    if (fFlux.run_time <= 0. && !files.empty())
    {
        string note, error;
        double t = 0.;
        if (CXFlux::ReadRunTime(files[isel], t, note, error) && t > 0.)
        {
            fFlux.run_time  = t;
            fFlux.time_mode = "run_info";
            fFlux.time_file = files[isel];
            if (!note.empty()) gbash_color->WarningMessage(note.c_str());
        }
    }
    g = new TGGroupFrame(this, "Run time t and live fraction f_L (flux = gammas at the target / (t x f_L))", kVerticalFrame);
    g->SetTextColor(CXblue);
    fTimeSource = AddRow(g, "Seconds", fTime, Num(fFlux.run_time).c_str(),
                         "Total (unpaused) run time in s; read from run_info of the run file when it has one");
    AddButton(g, this, "From run_info", kTimeRunInfo, "Read run_info/run_time of the run file (written by CALib)");
    AddRow(g, "Live fraction", fLive, Form("%.10g", fFlux.live_fraction),
           "Live fraction f_L of the acquisition (0 < f_L <= 1, default 1)");
    AddRow(g, "Error  ", fLiveErr, Num(fFlux.live_fraction_err).c_str(), "Error on the live fraction (empty: 0)");
    AddFrame(g, new TGLayoutHints(kLHintsTop | kLHintsExpandX, 10, 10, 5, 5));

    // ---- beam shape
    g = new TGGroupFrame(this, "Beam shape (unfolded energy distribution of the beam)", kVerticalFrame);
    g->SetTextColor(CXblue);
    fShapeSource = new TGLabel(g, "");
    fShapeSource->SetTextJustify(kTextLeft);
    g->AddFrame(fShapeSource, new TGLayoutHints(kLHintsTop | kLHintsLeft | kLHintsExpandX, 0, 0, 3, 3));
    auto *sb = new TGHorizontalFrame(g);
    AddButton(sb, this, "Choose...", kShapeChoose,
              "Pick a 1D histogram in any ROOT file: it is copied into the run file as flux/beam_shape");
    AddButton(sb, this, "None (Gaussian)", kShapeNone,
              "No measured beam shape: a Gaussian of the run's FWHM, centred on the beam energy, is used");
    g->AddFrame(sb, new TGLayoutHints(kLHintsTop | kLHintsLeft));
    {
        auto *uf = new TGHorizontalFrame(g);
        auto *l  = new TGLabel(uf, "Use");
        uf->AddFrame(l, new TGLayoutHints(kLHintsCenterY | kLHintsLeft, 0, 5, 0, 0));
        fShapeUse = new TGComboBox(uf);
        fShapeUse->AddEntry("the histogram in the range", 0);
        fShapeUse->AddEntry("its fit (Gaussian + low-energy tail)", 1);
        fShapeUse->Select(fFlux.shape_use == "fit" ? 1 : 0, kFALSE);
        fShapeUse->Resize(260, 22);
        uf->AddFrame(fShapeUse, new TGLayoutHints(kLHintsCenterY | kLHintsLeft, 0, 15, 0, 0));
        l = new TGLabel(uf, "Range (keV)");
        uf->AddFrame(l, new TGLayoutHints(kLHintsCenterY | kLHintsLeft, 0, 5, 0, 0));
        fShapeLo = new TGTextEntry(uf, fFlux.HasRange() ? Num(fFlux.shape_lo).c_str() : "");
        fShapeLo->Resize(80, fShapeLo->GetDefaultHeight());
        fShapeLo->SetToolTipText("Low end of the beam shape (keV); both ends empty: the whole histogram");
        uf->AddFrame(fShapeLo, new TGLayoutHints(kLHintsCenterY | kLHintsLeft, 0, 5, 0, 0));
        l = new TGLabel(uf, "to");
        uf->AddFrame(l, new TGLayoutHints(kLHintsCenterY | kLHintsLeft, 0, 5, 0, 0));
        fShapeHi = new TGTextEntry(uf, fFlux.HasRange() ? Num(fFlux.shape_hi).c_str() : "");
        fShapeHi->Resize(80, fShapeHi->GetDefaultHeight());
        fShapeHi->SetToolTipText("High end of the beam shape (keV); both ends empty: the whole histogram");
        uf->AddFrame(fShapeHi, new TGLayoutHints(kLHintsCenterY | kLHintsLeft, 0, 5, 0, 0));
        g->AddFrame(uf, new TGLayoutHints(kLHintsTop | kLHintsLeft, 0, 0, 3, 3));

        // fit range
        auto *rf = new TGHorizontalFrame(g);
        l        = new TGLabel(rf, "Fit range (keV)");
        rf->AddFrame(l, new TGLayoutHints(kLHintsCenterY | kLHintsLeft, 0, 5, 0, 0));
        fFitLo = new TGTextEntry(rf, fFlux.HasFitRange() ? Num(fFlux.fit_lo).c_str() : "");
        fFitLo->Resize(80, fFitLo->GetDefaultHeight());
        fFitLo->SetToolTipText("Low end of the bins fitted (keV); both ends empty: the shape's range");
        rf->AddFrame(fFitLo, new TGLayoutHints(kLHintsCenterY | kLHintsLeft, 0, 5, 0, 0));
        l = new TGLabel(rf, "to");
        rf->AddFrame(l, new TGLayoutHints(kLHintsCenterY | kLHintsLeft, 0, 5, 0, 0));
        fFitHi = new TGTextEntry(rf, fFlux.HasFitRange() ? Num(fFlux.fit_hi).c_str() : "");
        fFitHi->Resize(80, fFitHi->GetDefaultHeight());
        fFitHi->SetToolTipText("High end of the bins fitted (keV); both ends empty: the shape's range");
        rf->AddFrame(fFitHi, new TGLayoutHints(kLHintsCenterY | kLHintsLeft, 0, 10, 0, 0));
        l = new TGLabel(rf, "(empty: the shape's range; the fit is used over the shape's range)");
        rf->AddFrame(l, new TGLayoutHints(kLHintsCenterY | kLHintsLeft, 0, 5, 0, 0));
        g->AddFrame(rf, new TGLayoutHints(kLHintsTop | kLHintsLeft, 0, 0, 3, 3));

        // fitting method (as for the flux calibration)
        const auto &st = fFlux.shape_fit_settings;
        auto *mf       = new TGHorizontalFrame(g);
        mf->AddFrame(new TGLabel(mf, "Method"), new TGLayoutHints(kLHintsCenterY | kLHintsLeft, 0, 5, 0, 0));
        fFitMethod = new TGComboBox(mf);
        fFitMethod->AddEntry("Least squares", 0);
        if (CXBayesianFitter::IsAvailable()) fFitMethod->AddEntry("Bayesian (least squares + MCMC)", 1);
        fFitMethod->Select(st.method == "bayesian" && CXBayesianFitter::IsAvailable() ? 1 : 0, kFALSE);
        fFitMethod->Resize(240, 22);
        fFitMethod->Connect("Selected(Int_t)", "CXRunFluxDialog", this, Form("HandleButtons(=%d)", kShapeMethod));
        mf->AddFrame(fFitMethod, new TGLayoutHints(kLHintsCenterY | kLHintsLeft, 0, 10, 0, 0));
        auto number = [&](const char *label, double value, int digits, TGNumberFormat::EStyle style, const char *tip) {
            mf->AddFrame(new TGLabel(mf, label), new TGLayoutHints(kLHintsCenterY | kLHintsLeft, 5, 5, 0, 0));
            auto *e = new TGNumberEntry(mf, value, digits, -1, style, TGNumberFormat::kNEAPositive);
            if (tip) e->GetNumberEntry()->SetToolTipText(tip);
            mf->AddFrame(e, new TGLayoutHints(kLHintsCenterY | kLHintsLeft, 0, 5, 0, 0));
            return e;
        };
        fFitSteps = number("MCMC steps", st.steps, 7, TGNumberFormat::kNESInteger, "Metropolis-Hastings steps");
        fFitBurn  = number("Burn-in", st.burn_in, 6, TGNumberFormat::kNESInteger, "First steps discarded");
        fFitCL    = number("Band level (%)", 100. * st.cl, 6, TGNumberFormat::kNESReal,
                           "Level of the band: credible interval (Bayesian) or confidence interval (least squares)");
        fFitCL->SetLimits(TGNumberFormat::kNELLimitMinMax, 1., 99.99);
        g->AddFrame(mf, new TGLayoutHints(kLHintsTop | kLHintsLeft, 0, 0, 3, 3));

        auto *fb = new TGHorizontalFrame(g);
        AddButton(fb, this, "Fit", kShapeFit,
                  "Fit the beam shape over the fit range with a Gaussian with an exponential low-energy tail\n"
                  "(least squares, then MCMC with the Bayesian method); the fit is kept in the suite, and used\n"
                  "when 'Use' is its fit");
        AddButton(fb, this, "Draw shape", kShapeDraw, "Draw the beam shape with its ranges and its fit");
        fMCMCButton = AddButton(fb, this, "Show MCMC plots", kShapeMCMC,
                                "Last Bayesian fit of the shape: traces (caterpillar plots) and posteriors of its parameters");
        fMCMCButton->SetEnabled(kFALSE);
        g->AddFrame(fb, new TGLayoutHints(kLHintsTop | kLHintsLeft));
        HandleButtons(kShapeMethod);
    }
    AddFrame(g, new TGLayoutHints(kLHintsTop | kLHintsExpandX, 10, 10, 5, 5));

    // ---- results
    g = new TGGroupFrame(this, "Results", kVerticalFrame);
    g->SetTextColor(CXblue);
    fResults = new TGTextView(g, 720, 150);
    g->AddFrame(fResults, new TGLayoutHints(kLHintsExpandX));
    auto *rb = new TGHorizontalFrame(g);
    AddButton(rb, this, "Compute", kCompute,
              "Gammas at the target = C(E_beam) x counts / efficiency / transmission (over the beam shape) / f_L,\n"
              "written per keV as flux/gamma_per_keV, and per keV and second as flux/gamma_per_keV_s");
    AddButton(rb, this, "Plot flux", kPlot, "Gammas per keV and second at the target (per keV over the run without a run time)");
    g->AddFrame(rb, new TGLayoutHints(kLHintsTop | kLHintsLeft));
    AddFrame(g, new TGLayoutHints(kLHintsTop | kLHintsExpandX, 10, 10, 5, 5));

    // ---- buttons
    auto *bf = new TGHorizontalFrame(this);
    auto *ok = new TGTextButton(bf, "OK", kOK);
    ok->SetToolTipText("Keep these settings in the suite");
    ok->Connect("Clicked()", "CXRunFluxDialog", this, Form("HandleButtons(=%d)", kOK));
    bf->AddFrame(ok, new TGLayoutHints(kLHintsCenterY | kLHintsExpandX, 5, 5, 0, 0));
    auto *cancel = new TGTextButton(bf, "Cancel", kCancel);
    cancel->Connect("Clicked()", "CXRunFluxDialog", this, Form("HandleButtons(=%d)", kCancel));
    bf->AddFrame(cancel, new TGLayoutHints(kLHintsCenterY | kLHintsExpandX, 5, 5, 0, 0));
    bf->Resize(200, ok->GetDefaultHeight());
    AddFrame(bf, new TGLayoutHints(kLHintsBottom | kLHintsCenterX, 0, 0, 5, 10));

    UpdateLabels();
    ShowResults();

    MapSubwindows();
    Resize(GetDefaultWidth(), GetDefaultHeight());
    CenterOnParent();
    MapWindow();
}

CXRunFluxDialog::~CXRunFluxDialog() = default; // kDeepCleanup

void CXRunFluxDialog::Finish(Bool_t accepted)
{
    Done done = std::move(fDone);
    fDone     = nullptr;
    if (done) done(accepted, fFlux);
    DeleteWindow();
}

void CXRunFluxDialog::SetCalibration(const CXFluxCalibration &cal)
{
    fCal = cal;
    if (fFlux.computed)
    {
        fFlux.computed = false;
        gbash_color->WarningMessage(
            Form("Run %s: the flux calibration changed: Compute its flux again", fRun.name.c_str()));
    }
    ShowResults();
}

string CXRunFluxDialog::RunFile()
{
    auto *e = static_cast<TGTextLBEntry *>(fRunFile->GetSelectedEntry());
    return e ? string(e->GetText()->GetString()) : string();
}

Bool_t CXRunFluxDialog::ReadEntries()
{
    double c = 0., ce = 0., t = 0., fl = 0., fle = 0.;
    if (!ParseNumber(fCounts->GetText(), c) || !ParseNumber(fCountsErr->GetText(), ce) || !ParseNumber(fTime->GetText(), t) ||
        !ParseNumber(fLive->GetText(), fl) || !ParseNumber(fLiveErr->GetText(), fle))
    {
        gbash_color->ErrorMessage("Invalid number in the monitor counts, their error, the run time or the live fraction");
        return kFALSE;
    }
    if (TString(fLive->GetText()).Strip(TString::kBoth).IsNull()) fl = 1.;
    double lo = 0., hi = 0.;
    if (!ParseNumber(fShapeLo->GetText(), lo) || !ParseNumber(fShapeHi->GetText(), hi))
    {
        gbash_color->ErrorMessage("Invalid number in the range of the beam shape");
        return kFALSE;
    }
    if ((lo != 0. || hi != 0.) && !(hi > lo))
    {
        gbash_color->ErrorMessage(Form("The range of the beam shape must have its low end below its high end (%g, %g)", lo, hi));
        return kFALSE;
    }
    double flo = 0., fhi = 0.;
    if (!ParseNumber(fFitLo->GetText(), flo) || !ParseNumber(fFitHi->GetText(), fhi))
    {
        gbash_color->ErrorMessage("Invalid number in the fit range of the beam shape");
        return kFALSE;
    }
    if ((flo != 0. || fhi != 0.) && !(fhi > flo))
    {
        gbash_color->ErrorMessage(Form("The fit range must have its low end below its high end (%g, %g)", flo, fhi));
        return kFALSE;
    }
    auto &st     = fFlux.shape_fit_settings;
    st.method    = fFitMethod->GetSelected() == 1 ? "bayesian" : "least_squares";
    st.steps     = (int)fFitSteps->GetNumber();
    st.burn_in   = (int)fFitBurn->GetNumber();
    st.cl        = fFitCL->GetNumber() / 100.;
    if (st.burn_in >= st.steps)
    {
        gbash_color->ErrorMessage("The burn-in must be shorter than the MCMC steps");
        return kFALSE;
    }
    if ((flo != fFlux.fit_lo || fhi != fFlux.fit_hi) && fFlux.UsesFit()) fFlux.computed = false;
    fFlux.fit_lo = flo;
    fFlux.fit_hi = fhi;
    string use = fShapeUse->GetSelected() == 1 ? "fit" : "histogram";
    if (lo != fFlux.shape_lo || hi != fFlux.shape_hi || use != fFlux.shape_use) fFlux.computed = false;
    fFlux.shape_lo  = lo;
    fFlux.shape_hi  = hi;
    fFlux.shape_use = use;
    if (!(fl > 0. && fl <= 1.))
    {
        gbash_color->ErrorMessage(Form("The live fraction must be in ]0, 1] (%g)", fl));
        return kFALSE;
    }
    // a changed input makes the computed flux out of date
    if (c != fFlux.monitor_counts || t != fFlux.run_time || fl != fFlux.live_fraction || fabs(fle) != fFlux.live_fraction_err)
        fFlux.computed = false;
    fFlux.live_fraction     = fl;
    fFlux.live_fraction_err = fabs(fle);
    // a number typed by hand replaces the histogram / run_info source
    if (c != fFlux.monitor_counts) fFlux.monitor_mode = "manual";
    if (t != fFlux.run_time) fFlux.time_mode = "manual";
    fFlux.monitor_counts = c;
    fFlux.monitor_err    = ce > 0. ? ce : (c > 0. ? sqrt(c) : 0.);
    fFlux.run_time       = t;
    return kTRUE;
}

void CXRunFluxDialog::UpdateLabels()
{
    if (fFlux.monitor_mode == "hist1d")
        fMonitorSource->SetText(Form("integral of %s", fFlux.monitor_hist.c_str()));
    else if (fFlux.monitor_mode == "hist2d")
        fMonitorSource->SetText(Form("%s, channel %g", fFlux.monitor_hist.c_str(), fFlux.monitor_channel));
    else
        fMonitorSource->SetText(fFlux.monitor_counts > 0. ? "typed in" : "");
    fTimeSource->SetText(fFlux.time_mode == "run_info" ? Form("run_info of %s", gSystem->BaseName(fFlux.time_file.c_str()))
                                                       : (fFlux.run_time > 0. ? "typed in" : ""));
    if (fPendingShape)
        fShapeSource->SetText(Form("%s of %s (x %g -> keV): copied into the run file at Compute or OK",
                                   fFlux.shape_hist.c_str(), gSystem->BaseName(fFlux.shape_file.c_str()),
                                   fFlux.shape_energy_unit));
    else if (fFlux.HasShape())
        fShapeSource->SetText(Form("%s of %s, stored as %s:flux/beam_shape", fFlux.shape_hist.c_str(),
                                   gSystem->BaseName(fFlux.shape_file.c_str()), gSystem->BaseName(fFlux.run_file.c_str())));
    else
    {
        double fwhm = fRun.beam_fwhm > 0. ? fRun.beam_fwhm : fRun.default_fwhm;
        fShapeSource->SetText(fwhm > 0. ? Form("none: Gaussian of FWHM %.1f keV (%s) centred on %.1f keV", fwhm,
                                               fRun.beam_fwhm > 0. ? "the run's" : "suite default", fRun.beam_energy)
                                        : "none, and the run has no FWHM: choose a beam shape or set the run's FWHM");
    }
    Layout();
}

void CXRunFluxDialog::ShowResults()
{
    string text = CXFlux::Summary(fFlux, fCal.monitor, fCal.reference);
    if (fPendingShape)
    {
        double c = 0., w = 0.;
        string err;
        if (CXFlux::MeasureShape(fPendingShape.get(), c, w, err))
            text += Form("Chosen beam shape: centroid %.1f keV, FWHM %.1f keV (measured)\n", c, w);
    }
    fResults->LoadBuffer(text.c_str());
}

unique_ptr<TH1> CXRunFluxDialog::MeasuredShape()
{
    if (fPendingShape)
    {
        auto *c = static_cast<TH1 *>(fPendingShape->Clone());
        c->SetDirectory(nullptr);
        return unique_ptr<TH1>(c);
    }
    if (!fFlux.HasShape()) return nullptr;
    return unique_ptr<TH1>(CXFlux::ReadRunObject(fFlux.run_file, CXFlux::kBeamShape));
}

Bool_t CXRunFluxDialog::WritePendingShape()
{
    if (!fPendingShape) return kTRUE;
    string file = RunFile(), error;
    if (file.empty())
    {
        gbash_color->ErrorMessage("The run has no histogram file to store the beam shape in");
        return kFALSE;
    }
    fPendingShape->SetName(CXFlux::kBeamShape);
    if (!CXFlux::WriteRunObjects(file, {fPendingShape.get()}, error))
    {
        gbash_color->ErrorMessage(error.c_str());
        return kFALSE;
    }
    gbash_color->InfoMessage(Form("Beam shape %s copied into %s:%s/%s", fFlux.shape_hist.c_str(), file.c_str(),
                                  CXFlux::kDirectory, CXFlux::kBeamShape));
    fFlux.run_file = file;
    fFlux.computed = false;
    fPendingShape.reset();
    return kTRUE;
}

void CXRunFluxDialog::HandleButtons(Int_t id)
{
    switch (id)
    {
    case kMonitorHist:
    {
        if (!ReadEntries()) return;
        string file = RunFile();
        auto hists  = ListHistograms(file, true, true);
        if (hists.empty())
        {
            gbash_color->ErrorMessage(Form("No histogram in %s", file.c_str()));
            return;
        }
        vector<TString> choices;
        for (auto &h : hists) choices.push_back(h.c_str());
        TString hist    = fFlux.monitor_hist.c_str();
        TString channel = Form("%g", fFlux.monitor_channel);
        auto *diag      = new CXDialogBox(this, "Beam monitor histogram");
        diag->AddCombo("Histogram (1D: whole integral; 2D: one channel, all x)", hist, choices);
        diag->Add("Channel (2D: y value)", channel);
        Bool_t ok = kFALSE;
        diag->Popup(&ok);
        if (!ok) return;
        double ch = 0.;
        if (!ParseNumber(channel, ch))
        {
            gbash_color->ErrorMessage("Invalid channel");
            return;
        }
        TDirectory *sav = gDirectory;
        unique_ptr<TFile> f(TFile::Open(file.c_str(), "READ"));
        gDirectory = sav;
        TH1 *h     = f ? f->Get<TH1>(hist) : nullptr;
        double counts = 0., err = 0.;
        string error;
        if (!CXFlux::IntegrateMonitor(h, ch, counts, err, error))
        {
            gbash_color->ErrorMessage(error.c_str());
            return;
        }
        fFlux.monitor_mode    = h->GetDimension() == 1 ? "hist1d" : "hist2d";
        fFlux.monitor_file    = file;
        fFlux.monitor_hist    = hist.Data();
        fFlux.monitor_channel = ch;
        fFlux.monitor_counts  = counts;
        fFlux.monitor_err     = err;
        fFlux.computed        = false;
        delete h;
        fCounts->SetText(Num(counts).c_str());
        fCountsErr->SetText(Num(err).c_str());
        UpdateLabels();
        ShowResults();
        return;
    }
    case kTimeRunInfo:
    {
        if (!ReadEntries()) return;
        string file = RunFile(), note, error;
        double t    = 0.;
        if (!CXFlux::ReadRunTime(file, t, note, error))
        {
            gbash_color->ErrorMessage(error.c_str());
            return;
        }
        if (!note.empty()) gbash_color->WarningMessage(note.c_str());
        if (t != fFlux.run_time) fFlux.computed = false;
        fFlux.time_mode = "run_info";
        fFlux.time_file = file;
        fFlux.run_time  = t;
        fTime->SetText(Num(t).c_str());
        UpdateLabels();
        ShowResults();
        return;
    }
    case kShapeChoose:
    {
        if (!ReadEntries()) return;
        static TString dir = gSystem->WorkingDirectory();
        static const char *types[] = {"ROOT files", "*.root", "All files", "*", nullptr, nullptr};
        TGFileInfo fi;
        fi.fFileTypes = types;
        fi.SetIniDir(dir);
        new TGFileDialog(gClient->GetRoot(), this, kFDOpen, &fi);
        if (fi.fFilename == nullptr) return;
        dir         = fi.fIniDir;
        string file = fi.fFilename;
        auto hists  = ListHistograms(file, true, false);
        if (hists.empty())
        {
            gbash_color->ErrorMessage(Form("No 1D histogram in %s", file.c_str()));
            return;
        }
        vector<TString> choices;
        for (auto &h : hists) choices.push_back(h.c_str());
        TString hist = choices.front(), unit = "keV";
        auto *diag   = new CXDialogBox(this, "Beam shape");
        diag->AddCombo("Histogram", hist, choices);
        diag->AddCombo("Unit of its energy axis", unit, {"keV", "MeV"});
        TString own = "its own bin errors", errs = own;
        vector<TString> err_choices = {own};
        for (auto &h : hists) err_choices.push_back(h.c_str());
        diag->AddCombo("Bin errors from", errs, err_choices);
        Bool_t ok = kFALSE;
        diag->Popup(&ok);
        if (!ok) return;
        TDirectory *sav = gDirectory;
        unique_ptr<TFile> f(TFile::Open(file.c_str(), "READ"));
        gDirectory = sav;
        unique_ptr<TH1> h(f ? f->Get<TH1>(hist) : nullptr);
        double factor = unit == "MeV" ? 1000. : 1.;
        TH1D *copy    = h ? CXFlux::CopyShape(h.get(), factor, CXFlux::kBeamShape) : nullptr;
        if (copy == nullptr)
        {
            gbash_color->ErrorMessage(Form("Cannot read the 1D histogram %s", hist.Data()));
            return;
        }
        // bin errors from another histogram of the file (e.g. the unfolding uncertainty)
        string err_hist;
        if (errs != own)
        {
            unique_ptr<TH1> e(f->Get<TH1>(errs));
            if (!e || e->GetNbinsX() != copy->GetNbinsX())
            {
                gbash_color->ErrorMessage(Form("%s cannot give the errors of %s: %s", errs.Data(), hist.Data(),
                                               e ? "not the same number of bins" : "cannot read it"));
                delete copy;
                return;
            }
            for (int b = 0; b <= copy->GetNbinsX() + 1; b++) copy->SetBinError(b, fabs(e->GetBinContent(b)));
            err_hist = errs.Data();
        }
        fPendingShape.reset(copy);
        fFlux.shape_file        = file;
        fFlux.shape_hist        = hist.Data();
        fFlux.shape_energy_unit = factor;
        fFlux.shape_err_hist    = err_hist;
        fFlux.shape_fit         = CXShapeFit(); // a fit of the previous shape
        fShapeSampler.reset();
        fMCMCButton->SetEnabled(kFALSE);
        fFlux.computed          = false;
        UpdateLabels();
        ShowResults();
        return;
    }
    case kShapeNone:
    {
        if (!ReadEntries()) return;
        fPendingShape.reset();
        fFlux.shape_file.clear();
        fFlux.shape_hist.clear();
        fFlux.shape_energy_unit = 1.;
        fFlux.shape_err_hist.clear();
        fFlux.shape_fit         = CXShapeFit();
        fShapeSampler.reset();
        fMCMCButton->SetEnabled(kFALSE);
        fFlux.computed          = false;
        UpdateLabels();
        ShowResults();
        return;
    }
    case kShapeFit:
    case kShapeDraw:
    {
        if (!ReadEntries()) return;
        auto h = MeasuredShape();
        if (!h)
        {
            gbash_color->WarningMessage(fFlux.HasShape() ? "Cannot read the beam shape from the run file"
                                                         : "No measured beam shape: Choose one first");
            return;
        }
        if (id == kShapeFit)
        {
            CXShapeFit fit;
            string error;
            double lo, hi;
            CXFlux::FitRange(h.get(), fFlux, lo, hi);
            gbash_color->InfoMessage(Form("Fitting the beam shape of %s over %g-%g keV (%s)...", fRun.name.c_str(), lo, hi,
                                          fFlux.shape_fit_settings.method == "bayesian" ? "least squares + MCMC"
                                                                                        : "least squares"));
            if (!CXFlux::FitShape(h.get(), lo, hi, fFlux.shape_fit_settings, fit, error, &fShapeSampler))
            {
                gbash_color->ErrorMessage(Form("Beam shape not fitted: %s", error.c_str()));
                return;
            }
            if (!error.empty()) gbash_color->WarningMessage(error.c_str()); // MCMC failed: least squares kept
            fMCMCButton->SetEnabled(fShapeSampler != nullptr);
            fit.fitted_at   = CXAnalysisSuite::Now();
            fFlux.shape_fit = fit;
            if (fFlux.UsesFit()) fFlux.computed = false;
            gbash_color->InfoMessage(Form("Beam shape of %s fitted over %g-%g keV (%s): mu %.2f +- %.2f keV, "
                                          "sigma %.2f +- %.2f keV, tail k %.3f +- %.3f, FWHM %.2f keV, chi2/ndf %.4g/%d%s",
                                          fRun.name.c_str(), fit.lo, fit.hi,
                                          fit.bayesian ? "Bayesian: posterior mean +- sd" : "least squares", fit.centroid,
                                          fit.centroid_err, fit.sigma, fit.sigma_err, fit.tail, fit.tail_err, fit.FWHM(),
                                          fit.chi2, fit.ndf, fFlux.UsesFit() ? ": Compute to use it" : ""));
        }
        CXFlux::DrawShape(h.get(), fFlux, Form("Beam shape of %s", fRun.name.c_str()));
        ShowResults();
        return;
    }
    case kShapeMCMC:
    {
        if (!fShapeSampler || !fShapeSampler->DrawDiagnostics("cx_mcmc_beam_shape",
                                                              Form("MCMC: beam shape of %s", fRun.name.c_str())))
            gbash_color->WarningMessage("No Bayesian fit of the beam shape yet: choose the Bayesian method and Fit");
        return;
    }
    case kShapeMethod:
    {
        Bool_t bayes = fFitMethod->GetSelected() == 1;
        fFitSteps->SetState(bayes);
        fFitBurn->SetState(bayes);
        return;
    }
    case kCompute:
    {
        if (!ReadEntries() || !WritePendingShape()) return;
        if (fFlux.run_file.empty() || !fFlux.HasShape()) fFlux.run_file = RunFile();
        string error;
        if (!CXFlux::Compute(fFlux, fCal, fRun.beam_energy, fRun.beam_fwhm, fFWHMTolerance, error, fRun.default_fwhm))
            gbash_color->ErrorMessage(Form("Beam flux not computed: %s", error.c_str()));
        else
        {
            fFlux.computed_at = CXAnalysisSuite::Now();
            gbash_color->InfoMessage(Form("Beam flux of %s: %.4g +- %.2g gammas at the target%s, written to %s:%s/", fRun.name.c_str(),
                                          fFlux.n_gamma, fFlux.n_gamma_err,
                                          fFlux.rate > 0 ? Form(" (%.4g +- %.2g /s)", fFlux.rate, fFlux.rate_err) : "",
                                          fFlux.run_file.c_str(), CXFlux::kDirectory));
            istringstream w(fFlux.warnings);
            string line;
            while (getline(w, line))
                if (!line.empty()) gbash_color->WarningMessage(line.c_str());
        }
        UpdateLabels();
        ShowResults();
        return;
    }
    case kPlot:
    {
        if (!fFlux.computed)
        {
            gbash_color->WarningMessage("Compute the beam flux first");
            return;
        }
        const char *obj = fFlux.rate > 0 ? CXFlux::kGammaPerKeVs : CXFlux::kGammaPerKeV;
        TH1 *g          = CXFlux::ReadRunObject(fFlux.run_file, obj);
        if (g == nullptr)
        {
            gbash_color->ErrorMessage(Form("No flux/%s in %s", obj, fFlux.run_file.c_str()));
            return;
        }
        CXFlux::DrawGammaPerKeV(g, Form("Beam flux of %s", fRun.name.c_str()), fRun.beam_energy, fFlux);
        return;
    }
    case kOK:
    {
        if (!ReadEntries() || !WritePendingShape()) return;
        if (fFlux.run_file.empty() || !fFlux.HasShape()) fFlux.run_file = RunFile();
        Finish(kTRUE);
        return;
    }
    case kCancel: Finish(kFALSE); return;
    default: return;
    }
}
