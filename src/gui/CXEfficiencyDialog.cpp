/********************************************************************************
 *   Dialog of the full-energy add-back efficiency of the suite detectors       *
 *                                                                              *
 *   This software is governed by the CeCILL-B license under French law.       *
 ********************************************************************************/

#include "CXEfficiencyDialog.h"

#include <sstream>

#include "TGButton.h"
#include "TGComboBox.h"
#include "TGFileDialog.h"
#include "TGLabel.h"
#include "TGNumberEntry.h"
#include "TGTextEntry.h"
#include "TGTextView.h"
#include "TSystem.h"
#include "TVirtualX.h"

#include "CXBashColor.h"
#include "CXBayesianFitter.h"
#include "CXMainWindow.h"

using namespace std;

namespace
{
TGTextButton *AddButton(TGCompositeFrame *parent, CXEfficiencyDialog *dlg, const char *text, int id, const char *tip)
{
    auto *b = new TGTextButton(parent, text, id);
    if (tip) b->SetToolTipText(tip);
    b->Connect("Clicked()", "CXEfficiencyDialog", dlg, Form("HandleButtons(=%d)", id));
    parent->AddFrame(b, new TGLayoutHints(kLHintsLeft | kLHintsCenterY, 0, 5, 3, 3));
    return b;
}

TGNumberEntry *AddNumber(TGCompositeFrame *f, const char *label, double value, int digits, TGNumberFormat::EStyle style,
                         const char *tip, TGNumberFormat::EAttribute attr = TGNumberFormat::kNEAPositive)
{
    f->AddFrame(new TGLabel(f, label), new TGLayoutHints(kLHintsCenterY | kLHintsLeft, 5, 5, 0, 0));
    auto *e = new TGNumberEntry(f, value, digits, -1, style, attr);
    if (tip) e->GetNumberEntry()->SetToolTipText(tip);
    f->AddFrame(e, new TGLayoutHints(kLHintsCenterY | kLHintsLeft, 0, 5, 0, 0));
    return e;
}

const char *kFileLabels[] = {"Raw counts", "Simulation", "Source exposures", "Capsules (optional)",
                             "Attenuation coeff. (optional)"};
const char *kFileTips[]   = {
    "Peak counts of the source lines: Gamma Energy (keV), Energy Unc. (keV), BR, BR Unc., Intensity (%),\n"
      "σ(I) (%), Source, then a column per detector and its '<detector> Unc.' (e.g. 152Eu-56Co-60Co_RawCounts.csv)",
    "Simulated efficiencies: energy, detector, area_type (addback, sum, single), area, error, efficiency,\n"
      "efficiency_error (e.g. 70Ge_cloverarray.eff.csv)",
    "Source runs: source, activity_bq, activity_uncertainty_bq, elapsed_time_s, live_fraction,\n"
      "live_fraction_uncertainty, status (measured; normalize: scaled to the measured sources)",
    "Source capsules: source, material, density_g_cm3, radius_cm, thickness_cm, axis_theta_deg, axis_phi_deg.\n"
      "With the attenuation coefficients, the counts are corrected for the capsule attenuation toward each\n"
      "detector (its direction is the one of the suite's detector)",
    "Mass attenuation coefficients: material, energy_keV, mass_attenuation_cm2_g (log-log interpolated)"};
} // namespace

CXEfficiencyDialog::CXEfficiencyDialog(const TGWindow *main, const string &detector, const map<string, pair<double, double>> &angles,
                                       const CXEfficiencyData &data, const map<string, CXDetectorEfficiency> &efficiencies,
                                       Done done)
    : TGTransientFrame(gClient->GetRoot(), main, 800, 700), fDetector(detector), fAngles(angles), fData(data),
      fEfficiency(efficiencies), fDone(std::move(done))
{
    SetCleanup(kDeepCleanup);
    SetWindowName(Form("Efficiency of the detector %s", detector.c_str()));

    auto *hl = new TGLabel(this, Form("Detector %s: full-energy add-back efficiency", detector.c_str()));
    hl->SetTextJustify(kTextLeft);
    AddFrame(hl, new TGLayoutHints(kLHintsTop | kLHintsLeft, 10, 10, 10, 5));

    // ---- calibration data
    auto *g = new TGGroupFrame(this, "Source data and simulation: CSV files of the efficiency toolkit, for every detector",
                               kVerticalFrame);
    g->SetTextColor(CXblue);
    const string current[kNFiles] = {fData.raw_file, fData.simulation_file, fData.exposure_file, fData.capsule_file,
                                     fData.attenuation_file};
    for (int i = 0; i < kNFiles; i++)
    {
        auto *hf = new TGHorizontalFrame(g);
        auto *l  = new TGLabel(hf, kFileLabels[i]);
        l->SetTextJustify(kTextLeft);
        l->SetWidth(190);
        l->ChangeOptions(l->GetOptions() | kFixedWidth);
        hf->AddFrame(l, new TGLayoutHints(kLHintsCenterY | kLHintsLeft, 0, 5, 0, 0));
        fFiles[i] = new TGTextEntry(hf, current[i].c_str());
        fFiles[i]->SetToolTipText(kFileTips[i]);
        fFiles[i]->Resize(480, fFiles[i]->GetDefaultHeight());
        hf->AddFrame(fFiles[i], new TGLayoutHints(kLHintsCenterY | kLHintsLeft | kLHintsExpandX, 0, 5, 0, 0));
        AddButton(hf, this, "Browse...", kBrowse + i, "Choose the CSV file");
        g->AddFrame(hf, new TGLayoutHints(kLHintsTop | kLHintsLeft | kLHintsExpandX, 0, 0, 1, 1));
    }
    auto *hf = new TGHorizontalFrame(g);
    AddButton(hf, this, "Import", kImport,
              "Read the files into the suite (replaces its calibration data; the fits are kept until refitted).\n"
              "The absolute efficiencies are computed from them as the efficiency toolkit does");
    g->AddFrame(hf, new TGLayoutHints(kLHintsTop | kLHintsLeft, 0, 0, 3, 3));
    AddFrame(g, new TGLayoutHints(kLHintsTop | kLHintsExpandX, 10, 10, 5, 5));

    // ---- simulation scale
    g = new TGGroupFrame(this, "Simulation", kVerticalFrame);
    g->SetTextColor(CXblue);
    hf      = new TGHorizontalFrame(g);
    fSimMin = AddNumber(hf, "Scale the simulation to the absolute points at or above (keV)", fData.sim_min_energy, 7,
                        TGNumberFormat::kNESRealOne,
                        "The add-back simulation is scaled by the inverse-variance weighted least-squares factor\n"
                        "to the absolute points at or above this energy (0: all points, as the toolkit)",
                        TGNumberFormat::kNEANonNegative);
    fSimMin->Connect("ValueSet(Long_t)", "CXEfficiencyDialog", this, Form("HandleButtons(=%d)", kCompute));
    g->AddFrame(hf, new TGLayoutHints(kLHintsTop | kLHintsLeft, 0, 0, 3, 3));
    AddFrame(g, new TGLayoutHints(kLHintsTop | kLHintsExpandX, 10, 10, 5, 5));

    // ---- RadWare fit
    g = new TGGroupFrame(this, "RadWare fit of the absolute efficiencies", kVerticalFrame);
    g->SetTextColor(CXblue);
    hf = new TGHorizontalFrame(g);
    fG = AddNumber(hf, "G", fData.radware_g, 5, TGNumberFormat::kNESRealOne, "G of the RadWare function (fixed)");
    fFixB = new TGCheckButton(hf, "Fix B at", kFixB);
    fFixB->SetToolTipText("Fix B (the low-energy slope); else B is fitted from the starts 0.5, 1, 2.5 and 5");
    fFixB->SetState(fData.fix_b ? kButtonDown : kButtonUp);
    fFixB->Connect("Clicked()", "CXEfficiencyDialog", this, Form("HandleButtons(=%d)", kFixB));
    hf->AddFrame(fFixB, new TGLayoutHints(kLHintsCenterY | kLHintsLeft, 15, 5, 0, 0));
    fB = new TGNumberEntry(hf, fData.radware_b, 6, -1, TGNumberFormat::kNESReal);
    hf->AddFrame(fB, new TGLayoutHints(kLHintsCenterY | kLHintsLeft, 0, 5, 0, 0));
    fScale = AddNumber(hf, "Scale", fData.radware_scale, 10, TGNumberFormat::kNESReal,
                       "Fixed scale of the RadWare function (0: 10000 / largest efficiency, as the toolkit)",
                       TGNumberFormat::kNEANonNegative);
    g->AddFrame(hf, new TGLayoutHints(kLHintsTop | kLHintsLeft, 0, 0, 3, 3));

    hf = new TGHorizontalFrame(g);
    hf->AddFrame(new TGLabel(hf, "Method"), new TGLayoutHints(kLHintsCenterY | kLHintsLeft, 5, 5, 0, 0));
    fMethod = new TGComboBox(hf);
    fMethod->AddEntry("Least squares", 0);
    if (CXBayesianFitter::IsAvailable()) fMethod->AddEntry("Bayesian (least squares + MCMC)", 1);
    fMethod->Select(fData.method == "bayesian" && CXBayesianFitter::IsAvailable() ? 1 : 0, kFALSE);
    fMethod->Resize(240, 22);
    fMethod->Connect("Selected(Int_t)", "CXEfficiencyDialog", this, Form("HandleButtons(=%d)", kMethod));
    hf->AddFrame(fMethod, new TGLayoutHints(kLHintsCenterY | kLHintsLeft, 0, 10, 0, 0));
    fSteps = AddNumber(hf, "MCMC steps", fData.steps, 7, TGNumberFormat::kNESInteger, "Metropolis-Hastings steps");
    fBurn  = AddNumber(hf, "Burn-in", fData.burn_in, 6, TGNumberFormat::kNESInteger, "First steps discarded");
    fCL    = AddNumber(hf, "Band level (%)", 100. * fData.cl, 6, TGNumberFormat::kNESReal,
                       "Level of the band: credible interval (Bayesian) or confidence interval (least squares)");
    fCL->SetLimits(TGNumberFormat::kNELLimitMinMax, 1., 99.99);
    g->AddFrame(hf, new TGLayoutHints(kLHintsTop | kLHintsLeft, 0, 0, 3, 3));

    hf = new TGHorizontalFrame(g);
    AddButton(hf, this, "Fit", kFit,
              Form("Fit the absolute efficiencies of %s: least squares as the toolkit (several starts of B, the\n"
                   "lowest chi2 with a usable covariance and positive branches), then MCMC with the Bayesian method",
                   detector.c_str()));
    AddButton(hf, this, "Fit all detectors", kFitAll, "Fit every detector of the suite that has data, with these settings");
    fMCMCButton = AddButton(hf, this, "Show MCMC plots", kMCMC,
                            "Last Bayesian fit of this detector: traces (caterpillar plots) and posteriors of its parameters");
    AddButton(hf, this, "Remove fit", kRemove, Form("Remove the efficiency fit of %s", detector.c_str()));
    g->AddFrame(hf, new TGLayoutHints(kLHintsTop | kLHintsLeft, 0, 0, 3, 3));
    AddFrame(g, new TGLayoutHints(kLHintsTop | kLHintsExpandX, 10, 10, 5, 5));

    // ---- summary and value
    g = new TGGroupFrame(this, Form("Efficiency of %s", detector.c_str()), kVerticalFrame);
    g->SetTextColor(CXblue);
    fSummary = new TGTextView(g, 760, 300);
    g->AddFrame(fSummary, new TGLayoutHints(kLHintsExpandX | kLHintsExpandY));
    hf = new TGHorizontalFrame(g);
    hf->AddFrame(new TGLabel(hf, "Energy (keV)"), new TGLayoutHints(kLHintsCenterY | kLHintsLeft, 0, 5, 0, 0));
    fEnergy = new TGTextEntry(hf, "1332.5");
    fEnergy->Resize(100, fEnergy->GetDefaultHeight());
    fEnergy->Connect("ReturnPressed()", "CXEfficiencyDialog", this, Form("HandleButtons(=%d)", kEvaluate));
    hf->AddFrame(fEnergy, new TGLayoutHints(kLHintsCenterY | kLHintsLeft, 0, 5, 0, 0));
    AddButton(hf, this, "Evaluate", kEvaluate, "Efficiency of the fit and its error at this energy");
    fValue = new TGLabel(hf, "");
    fValue->SetTextJustify(kTextLeft);
    hf->AddFrame(fValue, new TGLayoutHints(kLHintsCenterY | kLHintsLeft | kLHintsExpandX, 5, 0, 0, 0));
    g->AddFrame(hf, new TGLayoutHints(kLHintsTop | kLHintsLeft | kLHintsExpandX, 0, 0, 3, 3));
    AddFrame(g, new TGLayoutHints(kLHintsTop | kLHintsExpandX | kLHintsExpandY, 10, 10, 5, 5));

    auto *bf = new TGHorizontalFrame(this);
    AddButton(bf, this, "Plot", kPlot,
              "Draw the absolute efficiencies by source, the scaled simulation and the fit with its band (200 keV - 10 MeV)");
    AddButton(bf, this, "OK", kOK, "Keep the calibration data, settings and fits in the suite");
    AddButton(bf, this, "Cancel", kCancel, "Close without changing the suite");
    AddFrame(bf, new TGLayoutHints(kLHintsBottom | kLHintsRight, 10, 10, 5, 10));

    HandleButtons(kFixB);
    HandleButtons(kMethod);
    ComputePoints();
    ShowSummary();
    Evaluate();

    MapSubwindows();
    Resize(GetDefaultWidth(), GetDefaultHeight());
    CenterOnParent();
    MapWindow();
}

CXEfficiencyDialog::~CXEfficiencyDialog() = default; // kDeepCleanup

void CXEfficiencyDialog::Finish(Bool_t accepted)
{
    ReadSettings();
    Done done = std::move(fDone);
    fDone     = nullptr;
    if (done) done(accepted, fData, fChanged);
    DeleteWindow();
}

void CXEfficiencyDialog::ReadSettings()
{
    fData.sim_min_energy = fSimMin->GetNumber();
    fData.radware_g      = fG->GetNumber();
    fData.fix_b          = fFixB->IsDown();
    fData.radware_b      = fB->GetNumber();
    fData.radware_scale  = fScale->GetNumber();
    fData.method         = fMethod->GetSelected() == 1 ? "bayesian" : "least_squares";
    fData.steps          = (int)fSteps->GetIntNumber();
    fData.burn_in        = (int)fBurn->GetIntNumber();
    fData.cl             = fCL->GetNumber() / 100.;
}

void CXEfficiencyDialog::ComputePoints()
{
    ReadSettings();
    fPoints      = CXEfficiencyPoints();
    fPointsError.clear();
    if (fData.Empty()) return;
    auto a = fAngles.count(fDetector) ? fAngles[fDetector] : make_pair(90., 0.);
    if (!CXEfficiency::Compute(fData, fDetector, a.first, a.second, fPoints, fPointsError)) fPoints = CXEfficiencyPoints();
}

bool CXEfficiencyDialog::FitDetector(const string &det, string &error, string &messages, bool keep_sampler)
{
    CXEfficiencyPoints p;
    auto a = fAngles.count(det) ? fAngles[det] : make_pair(90., 0.);
    if (!CXEfficiency::Compute(fData, det, a.first, a.second, p, error)) return false;
    CXDetectorEfficiency e;
    shared_ptr<CXBayesianFitter> sampler;
    if (!CXEfficiency::Fit(p.All(), fData, e, messages, error, keep_sampler ? &sampler : nullptr)) return false;
    fEfficiency[det] = fChanged[det] = e;
    if (keep_sampler) fSampler = sampler;
    return true;
}

void CXEfficiencyDialog::ShowSummary()
{
    ostringstream s;
    s << CXEfficiency::DataSummary(fData) << "\n";
    if (!fData.Empty())
    {
        if (!fPointsError.empty())
            s << "No absolute efficiency: " << fPointsError << "\n";
        else
        {
            auto a = fAngles.count(fDetector) ? fAngles[fDetector] : make_pair(90., 0.);
            if (fData.HasAttenuation()) s << Form("Direction of %s: theta %g deg, phi %g deg\n", fDetector.c_str(), a.first, a.second);
            s << CXEfficiency::PointsSummary(fPoints, fData);
        }
        s << "\n";
    }
    s << CXEfficiency::Summary(fEfficiency[fDetector]);
    if (!fReport.empty()) s << "\nFit all detectors:\n" << fReport;
    fSummary->LoadBuffer(s.str().c_str());
    fMCMCButton->SetEnabled(fSampler != nullptr);
}

void CXEfficiencyDialog::Evaluate()
{
    const auto &e = fEfficiency[fDetector];
    TString t     = TString(fEnergy->GetText()).Strip(TString::kBoth);
    if (e.Empty() || !t.IsFloat())
    {
        fValue->SetText(e.Empty() ? "no fit" : "not a number");
        return;
    }
    double x = t.Atof(), v = 0., err = 0.;
    e.Eval(x, v, err);
    string w = e.RangeWarning(x);
    fValue->SetText(Form("eff = %.5g +- %.2g (%.1f %%)%s%s", v, err, v > 0. ? 100. * err / v : 0., w.empty() ? "" : "  -- ", w.c_str()));
    Layout();
}

void CXEfficiencyDialog::HandleButtons(Int_t id)
{
    if (id >= kBrowse && id < kBrowse + kNFiles)
    {
        static TString dir         = gSystem->WorkingDirectory();
        static const char *types[] = {"CSV files", "*.csv", "All files", "*", nullptr, nullptr};
        TGFileInfo fi;
        fi.fFileTypes  = types;
        string current = fFiles[id - kBrowse]->GetText();
        if (current.empty())
            for (auto *f : fFiles)
                if (current.empty() && *f->GetText()) current = f->GetText();
        if (!current.empty()) dir = gSystem->GetDirName(current.c_str());
        fi.SetIniDir(dir);
        new TGFileDialog(gClient->GetRoot(), this, kFDOpen, &fi);
        if (fi.fFilename == nullptr) return;
        dir = fi.fIniDir;
        fFiles[id - kBrowse]->SetText(fi.fFilename);
        return;
    }
    switch (id)
    {
    case kImport:
    {
        ReadSettings();
        string f[kNFiles];
        for (int i = 0; i < kNFiles; i++)
            f[i] = *fFiles[i]->GetText() ? gSystem->ExpandPathName(TString(fFiles[i]->GetText()).Strip(TString::kBoth).Data()) : "";
        if (f[0].empty() || f[1].empty() || f[2].empty())
        {
            gbash_color->WarningMessage("The raw counts, simulation and source exposure files are needed");
            return;
        }
        string error;
        if (!CXEfficiency::Import(f[0], f[1], f[2], f[3], f[4], fData, error))
        {
            gbash_color->ErrorMessage(("Calibration data not imported: " + error).c_str());
            return;
        }
        gbash_color->InfoMessage(Form("Calibration data imported: %zu lines, detectors of the raw counts: %zu (kept in the suite at OK)",
                                      fData.lines.size(), fData.detectors.size()));
        ComputePoints();
        ShowSummary();
        return;
    }
    case kCompute:
        ComputePoints();
        ShowSummary();
        return;
    case kFixB: fB->SetState(fFixB->IsDown()); return;
    case kMethod:
    {
        const bool b = fMethod->GetSelected() == 1;
        fSteps->SetState(b);
        fBurn->SetState(b);
        return;
    }
    case kFit:
    {
        ReadSettings();
        string error, messages;
        gVirtualX->SetCursor(GetId(), gVirtualX->CreateCursor(kWatch));
        gSystem->ProcessEvents();
        bool ok = FitDetector(fDetector, error, messages, true);
        gVirtualX->SetCursor(GetId(), kNone);
        if (!ok)
            gbash_color->ErrorMessage(Form("%s not fitted: %s", fDetector.c_str(), error.c_str()));
        else if (!messages.empty())
            gbash_color->WarningMessage(Form("%s: %s", fDetector.c_str(), messages.c_str()));
        fReport.clear();
        ComputePoints();
        ShowSummary();
        Evaluate();
        return;
    }
    case kFitAll:
    {
        ReadSettings();
        if (fData.Empty())
        {
            gbash_color->WarningMessage("No calibration data: import the CSV files first");
            return;
        }
        ostringstream report;
        int n = 0;
        gVirtualX->SetCursor(GetId(), gVirtualX->CreateCursor(kWatch));
        for (auto &[det, eff] : fEfficiency)
        {
            gSystem->ProcessEvents();
            string error, messages;
            if (FitDetector(det, error, messages, det == fDetector))
            {
                n++;
                const auto &e = fEfficiency[det];
                report << Form("  %-4s chi2/ndf %.4g/%d", det.c_str(), e.chi2, e.ndf);
                if (e.method == "bayesian") report << Form(", acceptance %.2f", e.acceptance);
                report << "\n";
                istringstream m(messages);
                for (string line; getline(m, line);) report << "       " << line << "\n";
            } else
                report << "  " << det << ": not fitted, " << error << "\n";
        }
        gVirtualX->SetCursor(GetId(), kNone);
        fReport = report.str();
        gbash_color->InfoMessage(Form("Efficiency fitted for %d of %zu detectors (kept in the suite at OK)", n, fEfficiency.size()));
        ComputePoints();
        ShowSummary();
        Evaluate();
        return;
    }
    case kMCMC:
        if (!fSampler || !fSampler->DrawDiagnostics(Form("cx_mcmc_efficiency_%s", fDetector.c_str()),
                                                    Form("MCMC: efficiency of %s", fDetector.c_str())))
            gbash_color->WarningMessage("No Bayesian fit of this detector yet: choose the Bayesian method and Fit");
        return;
    case kRemove:
        fEfficiency[fDetector] = fChanged[fDetector] = CXDetectorEfficiency();
        fSampler.reset();
        fReport.clear();
        ShowSummary();
        Evaluate();
        return;
    case kEvaluate: Evaluate(); return;
    case kPlot:
    {
        ComputePoints();
        const auto &e = fEfficiency[fDetector];
        if (fPoints.absolute.empty() && e.Empty())
        {
            gbash_color->WarningMessage(Form("%s has no data and no fit", fDetector.c_str()));
            return;
        }
        CXEfficiency::Draw(fPoints, e, Form("Full-energy add-back efficiency of %s", fDetector.c_str()),
                           Form("cx_efficiency_%s", fDetector.c_str()));
        return;
    }
    case kOK: Finish(kTRUE); return;
    case kCancel: Finish(kFALSE); return;
    default: return;
    }
}
