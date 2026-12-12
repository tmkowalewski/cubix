/********************************************************************************
 *   Dialog to edit and fit the flux calibration of an analysis suite           *
 *                                                                              *
 *   This software is governed by the CeCILL-B license under French law.       *
 ********************************************************************************/

#include "CXFluxCalibrationDialog.h"

#include <algorithm>
#include <cmath>
#include <sstream>

#include "TGButton.h"
#include "TGFileDialog.h"
#include "TGComboBox.h"
#include "TGLabel.h"
#include "TGNumberEntry.h"
#include "TGText.h"
#include "TGTextEdit.h"
#include "TGTextEntry.h"
#include "TGTextView.h"
#include "TSystem.h"

#include "CXBashColor.h"
#include "CXBayesianFitter.h"
#include "CXDialogBox.h"
#include "CXMainWindow.h"

using namespace std;

CXFluxCalibrationDialog::CXFluxCalibrationDialog(const TGWindow *main, const CXFluxCalibration &cal,
                                                 const vector<double> &run_energies, Done done)
    : TGTransientFrame(gClient->GetRoot(), main, 760, 600), fCal(cal), fDone(std::move(done)), fRunEnergies(run_energies)
{
    SetCleanup(kDeepCleanup);
    SetWindowName("Flux calibration");
    fLastFit = fCal;

    auto *head = new TGLabel(this, "Counts in the reference detector per beam-monitor count, C(E), for a beam of centroid E. "
                                   "One polynomial per energy segment (e.g. per mirror setting). "
                                   "A point without dC gets 5 % of C.");
    head->SetTextJustify(kTextLeft);
    AddFrame(head, new TGLayoutHints(kLHintsTop | kLHintsLeft, 10, 10, 10, 5));

    auto *hf = new TGHorizontalFrame(this);
    auto *l  = new TGLabel(hf, "Beam monitor:");
    l->SetTextColor(CXblue);
    hf->AddFrame(l, new TGLayoutHints(kLHintsCenterY | kLHintsLeft, 0, 5, 0, 0));
    fMonitor = new TGTextEntry(hf, fCal.monitor.c_str());
    fMonitor->Resize(120, fMonitor->GetDefaultHeight());
    fMonitor->SetToolTipText("Name of the beam monitor (e.g. MPAD), used in the labels");
    hf->AddFrame(fMonitor, new TGLayoutHints(kLHintsCenterY | kLHintsLeft));
    l = new TGLabel(hf, "Reference detector:");
    l->SetTextColor(CXblue);
    hf->AddFrame(l, new TGLayoutHints(kLHintsCenterY | kLHintsLeft, 20, 5, 0, 0));
    fReference = new TGTextEntry(hf, fCal.reference.c_str());
    fReference->Resize(120, fReference->GetDefaultHeight());
    fReference->SetToolTipText("Detector whose counts C gives (e.g. MOLLY); its efficiency and the absorbers\n"
                               "between the target and it are entered in Flux corrections");
    hf->AddFrame(fReference, new TGLayoutHints(kLHintsCenterY | kLHintsLeft));
    AddFrame(hf, new TGLayoutHints(kLHintsTop | kLHintsLeft, 10, 10, 5, 5));

    // ---- tables
    auto *tables = new TGHorizontalFrame(this);
    auto *gp     = new TGGroupFrame(tables, "Points: E (keV)   C   [dC, default 5 % of C]", kVerticalFrame);
    gp->SetTextColor(CXblue);
    fPoints = new TGTextEdit(gp, 330, 260);
    gp->AddFrame(fPoints, new TGLayoutHints(kLHintsExpandX | kLHintsExpandY));
    auto *imp = new TGTextButton(gp, "Import points...", kImport);
    imp->SetToolTipText("Read E, C [, dC] columns from a text or CSV file (the header lines are skipped);\n"
                        "without dC, 5 % of C is used");
    imp->Connect("Clicked()", "CXFluxCalibrationDialog", this, Form("HandleButtons(=%d)", kImport));
    gp->AddFrame(imp, new TGLayoutHints(kLHintsLeft, 0, 0, 5, 0));
    tables->AddFrame(gp, new TGLayoutHints(kLHintsExpandX | kLHintsExpandY, 0, 5, 0, 0));

    auto *gs = new TGGroupFrame(tables, "Segments: Emin (keV)   Emax (keV)   degree   [label]", kVerticalFrame);
    gs->SetTextColor(CXblue);
    fSegments = new TGTextEdit(gs, 380, 260);
    gs->AddFrame(fSegments, new TGLayoutHints(kLHintsExpandX | kLHintsExpandY));
    auto *sbf = new TGHorizontalFrame(gs);
    auto *fit = new TGTextButton(sbf, "Fit and plot", kFit);
    fit->Connect("Clicked()", "CXFluxCalibrationDialog", this, Form("HandleButtons(=%d)", kFit));
    sbf->AddFrame(fit, new TGLayoutHints(kLHintsLeft, 0, 5, 0, 0));
    auto *draw = new TGTextButton(sbf, "Draw current fit", kDraw);
    draw->SetToolTipText("Plot the last fit (done here, else the one of the suite) without fitting again");
    draw->Connect("Clicked()", "CXFluxCalibrationDialog", this, Form("HandleButtons(=%d)", kDraw));
    sbf->AddFrame(draw, new TGLayoutHints(kLHintsLeft, 5, 0, 0, 0));
    gs->AddFrame(sbf, new TGLayoutHints(kLHintsLeft, 0, 0, 5, 0));
    tables->AddFrame(gs, new TGLayoutHints(kLHintsExpandX | kLHintsExpandY, 5, 0, 0, 0));
    AddFrame(tables, new TGLayoutHints(kLHintsTop | kLHintsExpandX | kLHintsExpandY, 10, 10, 5, 5));

    // ---- fitting method (as in the peak fitter)
    auto *gm = new TGGroupFrame(this, "Fitting Method", kVerticalFrame);
    gm->SetTextColor(CXblue);
    auto *mf = new TGHorizontalFrame(gm);
    mf->AddFrame(new TGLabel(mf, "Method"), new TGLayoutHints(kLHintsCenterY | kLHintsLeft, 0, 5, 0, 0));
    fMethod = new TGComboBox(mf);
    fMethod->AddEntry("Least squares", 0);
    if (CXBayesianFitter::IsAvailable()) fMethod->AddEntry("Bayesian (least squares + MCMC)", 1);
    fMethod->Select(fCal.fit.method == "bayesian" && CXBayesianFitter::IsAvailable() ? 1 : 0, kFALSE);
    fMethod->Resize(240, 22);
    fMethod->Connect("Selected(Int_t)", "CXFluxCalibrationDialog", this, Form("HandleButtons(=%d)", kMethod));
    mf->AddFrame(fMethod, new TGLayoutHints(kLHintsCenterY | kLHintsLeft, 0, 15, 0, 0));
    auto number = [&](const char *label, double value, int digits, TGNumberFormat::EStyle style, const char *tip) {
        mf->AddFrame(new TGLabel(mf, label), new TGLayoutHints(kLHintsCenterY | kLHintsLeft, 5, 5, 0, 0));
        auto *e = new TGNumberEntry(mf, value, digits, -1, style, TGNumberFormat::kNEAPositive);
        if (tip) e->GetNumberEntry()->SetToolTipText(tip);
        mf->AddFrame(e, new TGLayoutHints(kLHintsCenterY | kLHintsLeft, 0, 10, 0, 0));
        return e;
    };
    fSteps  = number("MCMC steps", fCal.fit.steps, 7, TGNumberFormat::kNESInteger, "Metropolis-Hastings steps");
    fBurnIn = number("Burn-in", fCal.fit.burn_in, 6, TGNumberFormat::kNESInteger, "First steps discarded");
    fBandCL = number("Band level (%)", 100. * fCal.fit.cl, 6, TGNumberFormat::kNESReal,
                     "Level of the band: credible interval (Bayesian) or confidence interval (least squares)");
    fBandCL->SetLimits(TGNumberFormat::kNELLimitMinMax, 1., 99.99);
    fMCMCButton = new TGTextButton(mf, "Show MCMC plots", kMCMC);
    fMCMCButton->SetToolTipText("Last Bayesian fit, one row per segment: traces (caterpillar plots) of its\n"
                                "coefficients on one graph, and their posteriors to the right");
    fMCMCButton->Connect("Clicked()", "CXFluxCalibrationDialog", this, Form("HandleButtons(=%d)", kMCMC));
    fMCMCButton->SetEnabled(kFALSE);
    mf->AddFrame(fMCMCButton, new TGLayoutHints(kLHintsCenterY | kLHintsRight, 10, 0, 0, 0));
    gm->AddFrame(mf, new TGLayoutHints(kLHintsTop | kLHintsExpandX, 0, 0, 3, 3));
    AddFrame(gm, new TGLayoutHints(kLHintsTop | kLHintsExpandX, 10, 10, 5, 5));

    // ---- fit results
    auto *gr = new TGGroupFrame(this, "Fit", kVerticalFrame);
    gr->SetTextColor(CXblue);
    fMessages = new TGTextView(gr, 740, 120);
    gr->AddFrame(fMessages, new TGLayoutHints(kLHintsExpandX));
    AddFrame(gr, new TGLayoutHints(kLHintsTop | kLHintsExpandX, 10, 10, 5, 5));

    // ---- buttons
    auto *bf = new TGHorizontalFrame(this);
    auto *ok = new TGTextButton(bf, "OK", kOK);
    ok->SetToolTipText("Fit and keep this calibration in the suite");
    ok->Connect("Clicked()", "CXFluxCalibrationDialog", this, Form("HandleButtons(=%d)", kOK));
    bf->AddFrame(ok, new TGLayoutHints(kLHintsCenterY | kLHintsExpandX, 5, 5, 0, 0));
    auto *cancel = new TGTextButton(bf, "Cancel", kCancel);
    cancel->Connect("Clicked()", "CXFluxCalibrationDialog", this, Form("HandleButtons(=%d)", kCancel));
    bf->AddFrame(cancel, new TGLayoutHints(kLHintsCenterY | kLHintsExpandX, 5, 5, 0, 0));
    bf->Resize(200, ok->GetDefaultHeight());
    AddFrame(bf, new TGLayoutHints(kLHintsBottom | kLHintsCenterX, 0, 0, 5, 10));

    FillTables();
    ShowFit("");
    UpdateMethod();
    // a calibration already fitted is kept by OK if nothing is changed
    if (!fCal.segments.empty() &&
        all_of(fCal.segments.begin(), fCal.segments.end(), [](const CXFluxCalSegment &sg) { return sg.fitted; }))
        fFittedState = State();

    MapSubwindows();
    Resize(GetDefaultWidth(), GetDefaultHeight());
    CenterOnParent();
    MapWindow();
}

CXFluxCalibrationDialog::~CXFluxCalibrationDialog() = default; // kDeepCleanup

void CXFluxCalibrationDialog::Finish(Bool_t accepted)
{
    Done done = std::move(fDone);
    fDone     = nullptr;
    if (done) done(accepted, fCal);
    DeleteWindow();
}

void CXFluxCalibrationDialog::FillTables()
{
    ostringstream p, s;
    p.precision(10);
    s.precision(10);
    for (auto &pt : fCal.points)
    {
        p << pt.energy << "  " << pt.value;
        if (pt.error > 0.) p << "  " << pt.error;
        p << "\n";
    }
    for (auto &sg : fCal.segments) s << sg.emin << "  " << sg.emax << "  " << sg.degree << "  " << sg.label << "\n";
    fPoints->LoadBuffer(p.str().c_str());
    fSegments->LoadBuffer(s.str().c_str());
}

Bool_t CXFluxCalibrationDialog::ReadTables()
{
    CXFluxCalibration c = fCal;
    c.monitor           = fMonitor->GetText();
    if (c.monitor.empty()) c.monitor = "monitor";
    c.reference = fReference->GetText();
    if (c.reference.empty()) c.reference = "reference";
    c.points.clear();
    c.segments.clear();
    c.fit.method  = fMethod->GetSelected() == 1 ? "bayesian" : "least_squares";
    c.fit.steps   = (int)fSteps->GetNumber();
    c.fit.burn_in = (int)fBurnIn->GetNumber();
    c.fit.cl      = fBandCL->GetNumber() / 100.;
    if (c.fit.burn_in >= c.fit.steps)
    {
        gbash_color->ErrorMessage("The burn-in must be shorter than the MCMC steps");
        return kFALSE;
    }

    TString text = fPoints->GetText()->AsString();
    istringstream ps(text.Data());
    string line;
    int n = 0;
    while (getline(ps, line))
    {
        n++;
        for (auto &ch : line)
            if (ch == ',' || ch == ';' || ch == '\t') ch = ' ';
        if (line.find_first_not_of(' ') == string::npos || line[line.find_first_not_of(' ')] == '#') continue;
        istringstream ls(line);
        CXFluxCalPoint p;
        if (!(ls >> p.energy >> p.value))
        {
            gbash_color->ErrorMessage(Form("Points, line %d: expected E (keV), C [, dC]: '%s'", n, line.c_str()));
            return kFALSE;
        }
        double e = 0.;
        if (ls >> e) p.error = fabs(e);
        c.points.push_back(p);
    }
    sort(c.points.begin(), c.points.end(), [](const CXFluxCalPoint &a, const CXFluxCalPoint &b) { return a.energy < b.energy; });

    text = fSegments->GetText()->AsString();
    istringstream ss(text.Data());
    n = 0;
    while (getline(ss, line))
    {
        n++;
        for (auto &ch : line)
            if (ch == ',' || ch == ';' || ch == '\t') ch = ' ';
        if (line.find_first_not_of(' ') == string::npos || line[line.find_first_not_of(' ')] == '#') continue;
        istringstream ls(line);
        CXFluxCalSegment s;
        if (!(ls >> s.emin >> s.emax >> s.degree) || !(s.emax > s.emin) || s.degree < 0)
        {
            gbash_color->ErrorMessage(
                Form("Segments, line %d: expected Emin < Emax (keV), degree >= 0 [, label]: '%s'", n, line.c_str()));
            return kFALSE;
        }
        getline(ls >> ws, s.label);
        c.segments.push_back(s);
    }
    sort(c.segments.begin(), c.segments.end(),
         [](const CXFluxCalSegment &a, const CXFluxCalSegment &b) { return a.emin < b.emin; });
    for (size_t i = 1; i < c.segments.size(); i++)
        if (c.segments[i].emin < c.segments[i - 1].emax)
        {
            gbash_color->ErrorMessage(Form("Segments [%g, %g] and [%g, %g] keV overlap", c.segments[i - 1].emin,
                                           c.segments[i - 1].emax, c.segments[i].emin, c.segments[i].emax));
            return kFALSE;
        }
    fCal = c;
    return kTRUE;
}

void CXFluxCalibrationDialog::ShowFit(const std::string &messages)
{
    ostringstream out;
    if (!messages.empty()) out << messages;
    for (size_t i = 0; i < fCal.segments.size(); i++)
    {
        const auto &s = fCal.segments[i];
        out << (s.label.empty() ? Form("segment %zu", i + 1) : s.label) << Form(" [%g, %g] keV, pol%d: ", s.emin, s.emax, s.degree);
        if (!s.fitted)
        {
            out << "not fitted\n";
            continue;
        }
        out << s.npoints << " points";
        if (s.nassumed) out << " (" << s.nassumed << " with 5 % errors)";
        out << Form(", chi2/ndf = %.3g/%d", s.chi2, s.ndf);
        if (s.bayesian)
            out << Form(", Bayesian: posterior mean +- sd, MCMC acceptance %.0f %%", 100. * s.acceptance);
        else
            out << ", least squares";
        out << "\n   C(E) =";
        for (size_t k = 0; k < s.params.size(); k++)
        {
            double err = sqrt(max(0., s.cov.size() == s.params.size() * s.params.size() ? s.cov[k * s.params.size() + k] : 0.));
            out << Form(" %s(%.5g +- %.2g)%s", k ? "+ " : "", s.params[k], err, k == 0 ? "" : (k == 1 ? " x" : Form(" x^%zu", k)));
        }
        out << "   (x = E/MeV)\n";
    }
    if (fCal.segments.empty()) out << "No segment: add one line per energy range, e.g. '3000 6200 2 mirror set A'\n";
    fMessages->LoadBuffer(out.str().c_str());
}

void CXFluxCalibrationDialog::HandleButtons(Int_t id)
{
    switch (id)
    {
    case kImport:
    {
        static TString dir = gSystem->WorkingDirectory();
        // one pattern per entry: TGFileDialog does not split "*.csv *.txt"
        static const char *types[] = {"CSV files", "*.csv", "Text files", "*.txt", "Data files", "*.dat",
                                      "All files", "*",     nullptr,      nullptr};
        TGFileInfo fi;
        fi.fFileTypes = types;
        fi.SetIniDir(dir);
        new TGFileDialog(gClient->GetRoot(), this, kFDOpen, &fi);
        if (fi.fFilename == nullptr) return;
        dir = fi.fIniDir;
        TString unit = "MeV";
        auto *diag   = new CXDialogBox(this, "Energy unit of the file");
        diag->AddCombo("Unit of the energy column", unit, {"MeV", "keV"});
        Bool_t ok = kFALSE;
        diag->Popup(&ok);
        if (!ok) return;
        if (!ReadTables()) return;
        string error;
        vector<CXFluxCalPoint> pts;
        if (!CXFluxCalibration::ReadPoints(fi.fFilename, unit == "MeV" ? 1000. : 1., pts, error))
        {
            gbash_color->ErrorMessage(error.c_str());
            return;
        }
        fCal.points = pts;
        FillTables();
        gbash_color->InfoMessage(Form("%zu flux calibration points read from %s", pts.size(), fi.fFilename));
        return;
    }
    case kMethod: UpdateMethod(); return;
    case kDraw:
        if (none_of(fLastFit.segments.begin(), fLastFit.segments.end(), [](const CXFluxCalSegment &sg) { return sg.fitted; }))
        {
            gbash_color->WarningMessage("No fit yet: Fit and plot");
            return;
        }
        CXFlux::DrawCalibration(fLastFit, fRunEnergies);
        return;
    case kMCMC:
    {
        // one window, one row per segment (like the peaks of a peak fit)
        vector<const CXBayesianFitter *> fitters;
        for (auto &p : fSamplers)
            if (p) fitters.push_back(p.get());
        if (fitters.empty() ||
            !CXBayesianFitter::DrawDiagnostics(fitters, "cx_mcmc_flux", Form("MCMC: flux calibration (%s)", fCal.monitor.c_str())))
            gbash_color->WarningMessage("No Bayesian fit yet: choose the Bayesian method and Fit");
        return;
    }
    case kFit:
    case kOK:
    {
        CXFluxCalibration last = fCal;
        if (!ReadTables()) return;
        // OK keeps the last fit when nothing changed since (a new MCMC chain would differ slightly from the plot)
        if (id == kOK && !fFittedState.empty() && State() == fFittedState)
        {
            string monitor = fCal.monitor, reference = fCal.reference;
            fCal           = last;
            fCal.monitor   = monitor;
            fCal.reference = reference;
        } else
            DoFit();
        if (id == kFit)
        {
            CXFlux::DrawCalibration(fCal, fRunEnergies);
            return;
        }
        Finish(kTRUE);
        return;
    }
    case kCancel: Finish(kFALSE); return;
    default: return;
    }
}

string CXFluxCalibrationDialog::State()
{
    ostringstream o;
    o.precision(10);
    o << fCal.fit.method << " " << fCal.fit.steps << " " << fCal.fit.burn_in << " " << fCal.fit.cl << "\n";
    for (auto &p : fCal.points) o << p.energy << " " << p.value << " " << p.error << "\n";
    for (auto &sg : fCal.segments) o << sg.emin << " " << sg.emax << " " << sg.degree << " " << sg.label << "\n";
    return o.str();
}

void CXFluxCalibrationDialog::DoFit()
{
    string messages;
    fSamplers.clear();
    gSystem->ProcessEvents();
    fCal.Fit(messages, &fSamplers);
    fLastFit = fCal;
    fFittedState = State();
    ShowFit(messages);
    bool bayes = any_of(fSamplers.begin(), fSamplers.end(), [](const shared_ptr<CXBayesianFitter> &p) { return p != nullptr; });
    fMCMCButton->SetEnabled(bayes);
}

void CXFluxCalibrationDialog::UpdateMethod()
{
    Bool_t bayes = fMethod->GetSelected() == 1;
    fSteps->SetState(bayes);
    fBurnIn->SetState(bayes);
}
