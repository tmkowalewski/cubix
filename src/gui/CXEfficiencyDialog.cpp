/********************************************************************************
 *   Dialog to set the full-energy add-back efficiency of the suite detectors   *
 *                                                                              *
 *   This software is governed by the CeCILL-B license under French law.       *
 ********************************************************************************/

#include "CXEfficiencyDialog.h"

#include <algorithm>
#include <cctype>
#include <sstream>

#include "TGButton.h"
#include "TGComboBox.h"
#include "TGFileDialog.h"
#include "TGLabel.h"
#include "TGTextEntry.h"
#include "TGTextView.h"
#include "TSystem.h"

#include "CXBashColor.h"
#include "CXMainWindow.h"

using namespace std;

namespace
{
string Lower(string s)
{
    for (auto &c : s) c = (char)tolower((unsigned char)c);
    return s;
}

TGTextButton *AddButton(TGCompositeFrame *parent, CXEfficiencyDialog *dlg, const char *text, int id, const char *tip)
{
    auto *b = new TGTextButton(parent, text, id);
    if (tip) b->SetToolTipText(tip);
    b->Connect("Clicked()", "CXEfficiencyDialog", dlg, Form("HandleButtons(=%d)", id));
    parent->AddFrame(b, new TGLayoutHints(kLHintsLeft, 0, 5, 3, 3));
    return b;
}
} // namespace

CXEfficiencyDialog::CXEfficiencyDialog(const TGWindow *main, const string &detector,
                                       const map<string, CXDetectorEfficiency> &efficiencies, Done done)
    : TGTransientFrame(gClient->GetRoot(), main, 760, 600), fDetector(detector), fEfficiency(efficiencies),
      fDone(std::move(done))
{
    SetCleanup(kDeepCleanup);
    SetWindowName(Form("Efficiency of the detector %s", detector.c_str()));

    auto *hl = new TGLabel(this, Form("Detector %s: full-energy add-back efficiency", detector.c_str()));
    hl->SetTextJustify(kTextLeft);
    AddFrame(hl, new TGLayoutHints(kLHintsTop | kLHintsLeft, 10, 10, 10, 5));

    // ---- import
    auto *g = new TGGroupFrame(this, "Import a fit function (TF1) from a ROOT file", kVerticalFrame);
    g->SetTextColor(CXblue);
    auto *hf = new TGHorizontalFrame(g);
    auto *l  = new TGLabel(hf, "File");
    hf->AddFrame(l, new TGLayoutHints(kLHintsCenterY | kLHintsLeft, 0, 5, 0, 0));
    // the file it came from, else the file of another detector's efficiency
    string file = fEfficiency[detector].source_file;
    for (auto &[d, e] : fEfficiency)
        if (file.empty() && !e.source_file.empty()) file = e.source_file;
    fFile = new TGTextEntry(hf, file.c_str());
    fFile->Resize(520, fFile->GetDefaultHeight());
    hf->AddFrame(fFile, new TGLayoutHints(kLHintsCenterY | kLHintsLeft | kLHintsExpandX, 0, 5, 0, 0));
    AddButton(hf, this, "Browse...", kBrowse, "Choose a ROOT file");
    AddButton(hf, this, "List", kList, "List the fit functions (TF1) of the file");
    g->AddFrame(hf, new TGLayoutHints(kLHintsTop | kLHintsLeft | kLHintsExpandX, 0, 0, 3, 3));

    hf = new TGHorizontalFrame(g);
    l  = new TGLabel(hf, "Function");
    hf->AddFrame(l, new TGLayoutHints(kLHintsCenterY | kLHintsLeft, 0, 5, 0, 0));
    fFunctions = new TGComboBox(hf);
    fFunctions->Resize(520, 22);
    hf->AddFrame(fFunctions, new TGLayoutHints(kLHintsCenterY | kLHintsLeft | kLHintsExpandX, 0, 5, 0, 0));
    g->AddFrame(hf, new TGLayoutHints(kLHintsTop | kLHintsLeft | kLHintsExpandX, 0, 0, 3, 3));

    hf = new TGHorizontalFrame(g);
    AddButton(hf, this, "Import", kImport,
              Form("Copy the chosen function as the efficiency of %s, with the covariance of its fit when the file has\n"
                   "its TFitResult (<function>_result) and the range of the fitted data when it has <function>_range",
                   detector.c_str()));
    AddButton(hf, this, "Import for all detectors", kImportAll,
              Form("For every detector of the suite, import the same function of its own folder: the part '%s' of the\n"
                   "function's path replaced by the detector's name (B2/absolute_radware_fit -> C5/absolute_radware_fit)",
                   detector.c_str()));
    AddButton(hf, this, "Remove", kRemove, Form("Remove the efficiency of %s", detector.c_str()));
    g->AddFrame(hf, new TGLayoutHints(kLHintsTop | kLHintsLeft, 0, 0, 3, 3));
    AddFrame(g, new TGLayoutHints(kLHintsTop | kLHintsExpandX, 10, 10, 5, 5));

    // ---- the efficiency
    g        = new TGGroupFrame(this, "Efficiency", kVerticalFrame);
    g->SetTextColor(CXblue);
    fSummary = new TGTextView(g, 720, 260);
    g->AddFrame(fSummary, new TGLayoutHints(kLHintsExpandX | kLHintsExpandY));
    hf = new TGHorizontalFrame(g);
    l  = new TGLabel(hf, "Energy (keV)");
    hf->AddFrame(l, new TGLayoutHints(kLHintsCenterY | kLHintsLeft, 0, 5, 0, 0));
    fEnergy = new TGTextEntry(hf, "1332.5");
    fEnergy->Resize(100, fEnergy->GetDefaultHeight());
    fEnergy->Connect("ReturnPressed()", "CXEfficiencyDialog", this, Form("HandleButtons(=%d)", kEvaluate));
    hf->AddFrame(fEnergy, new TGLayoutHints(kLHintsCenterY | kLHintsLeft, 0, 5, 0, 0));
    AddButton(hf, this, "Evaluate", kEvaluate, "Efficiency and its error at this energy");
    fValue = new TGLabel(hf, "");
    fValue->SetTextJustify(kTextLeft);
    hf->AddFrame(fValue, new TGLayoutHints(kLHintsCenterY | kLHintsLeft | kLHintsExpandX, 5, 0, 0, 0));
    g->AddFrame(hf, new TGLayoutHints(kLHintsTop | kLHintsLeft | kLHintsExpandX, 0, 0, 3, 3));
    AddFrame(g, new TGLayoutHints(kLHintsTop | kLHintsExpandX | kLHintsExpandY, 10, 10, 5, 5));

    // ---- buttons
    auto *bf = new TGHorizontalFrame(this);
    AddButton(bf, this, "Plot", kPlot, "Draw the efficiency with its 1 sigma band and the range of the fitted data");
    AddButton(bf, this, "OK", kOK, "Keep the imported efficiencies in the suite");
    AddButton(bf, this, "Cancel", kCancel, "Close without changing the suite");
    AddFrame(bf, new TGLayoutHints(kLHintsBottom | kLHintsRight, 10, 10, 5, 10));

    if (!file.empty()) ListFunctions(fEfficiency[detector].source_object);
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
    Done done = std::move(fDone);
    fDone     = nullptr;
    if (done) done(accepted, fChanged);
    DeleteWindow();
}

void CXEfficiencyDialog::ListFunctions(const string &preferred)
{
    fFunctions->RemoveAll();
    string file = fFile->GetText();
    auto funcs  = CXEfficiency::ListFunctions(gSystem->ExpandPathName(file.c_str()));
    if (funcs.empty())
    {
        gbash_color->WarningMessage(Form("No fit function (TF1) in %s", file.c_str()));
        return;
    }
    // preselect: the given one, else the absolute efficiency of this detector, else any function of this detector
    int sel = -1, absolute = -1, mine = -1;
    for (size_t i = 0; i < funcs.size(); i++)
    {
        fFunctions->AddEntry(funcs[i].c_str(), i);
        if (funcs[i] == preferred) sel = i;
        if (!CXEfficiency::PathForDetector(funcs[i], fDetector, fDetector).empty())
        {
            if (mine < 0) mine = i;
            if (absolute < 0 && Lower(funcs[i]).find("absolute") != string::npos) absolute = i;
        }
    }
    if (sel < 0) sel = absolute >= 0 ? absolute : mine >= 0 ? mine : 0;
    fFunctions->Select(sel, kFALSE);
}

string CXEfficiencyDialog::SelectedFunction()
{
    auto *e = dynamic_cast<TGTextLBEntry *>(fFunctions->GetSelectedEntry());
    return e ? e->GetText()->GetString() : "";
}

void CXEfficiencyDialog::ShowSummary()
{
    string text = CXEfficiency::Summary(fEfficiency[fDetector]);
    if (!fReport.empty()) text += "\nImport for all detectors:\n" + fReport;
    fSummary->LoadBuffer(text.c_str());
}

void CXEfficiencyDialog::Evaluate()
{
    const auto &e = fEfficiency[fDetector];
    TString t     = TString(fEnergy->GetText()).Strip(TString::kBoth);
    if (e.Empty() || !t.IsFloat())
    {
        fValue->SetText(e.Empty() ? "no efficiency" : "not a number");
        return;
    }
    double x = t.Atof(), v = 0., err = 0.;
    e.Eval(x, v, err);
    string w = e.RangeWarning(x);
    fValue->SetText(Form("eff = %.5g +- %.2g (%.1f %%)%s%s", v, err, v > 0. ? 100. * err / v : 0., w.empty() ? "" : "  -- ",
                         w.c_str()));
    Layout();
}

void CXEfficiencyDialog::HandleButtons(Int_t id)
{
    switch (id)
    {
    case kBrowse:
    {
        static TString dir = gSystem->WorkingDirectory();
        static const char *types[] = {"ROOT files", "*.root", "All files", "*", nullptr, nullptr};
        TGFileInfo fi;
        fi.fFileTypes = types;
        string current = fFile->GetText();
        if (!current.empty()) dir = gSystem->GetDirName(current.c_str());
        fi.SetIniDir(dir);
        new TGFileDialog(gClient->GetRoot(), this, kFDOpen, &fi);
        if (fi.fFilename == nullptr) return;
        dir = fi.fIniDir;
        fFile->SetText(fi.fFilename);
        ListFunctions();
        return;
    }
    case kList: ListFunctions(); return;
    case kImport:
    {
        string path = SelectedFunction();
        if (path.empty())
        {
            gbash_color->WarningMessage("Choose a function first (List)");
            return;
        }
        CXDetectorEfficiency e;
        string error;
        if (!CXEfficiency::Import(gSystem->ExpandPathName(fFile->GetText()), path, e, error))
        {
            gbash_color->ErrorMessage(Form("Efficiency of %s not imported: %s", fDetector.c_str(), error.c_str()));
            return;
        }
        fEfficiency[fDetector] = fChanged[fDetector] = e;
        fReport.clear();
        ShowSummary();
        Evaluate();
        return;
    }
    case kImportAll:
    {
        string path = SelectedFunction();
        if (path.empty())
        {
            gbash_color->WarningMessage("Choose a function first (List)");
            return;
        }
        if (CXEfficiency::PathForDetector(path, fDetector, fDetector).empty())
        {
            gbash_color->ErrorMessage(Form("The path %s has no part named %s: it cannot be applied to the other detectors",
                                           path.c_str(), fDetector.c_str()));
            return;
        }
        string file = gSystem->ExpandPathName(fFile->GetText());
        ostringstream report;
        int n = 0;
        for (auto &[det, eff] : fEfficiency)
        {
            string p = CXEfficiency::PathForDetector(path, fDetector, det);
            CXDetectorEfficiency e;
            string error;
            if (CXEfficiency::Import(file, p, e, error))
            {
                eff = fChanged[det] = e;
                n++;
                report << "  " << det << ": " << p << (e.HasCovariance() ? "" : " (no covariance)") << "\n";
            } else
                report << "  " << det << ": not imported, " << error << "\n";
        }
        fReport = report.str();
        gbash_color->InfoMessage(Form("Efficiency imported for %d of %zu detectors (kept in the suite at OK)", n, fEfficiency.size()));
        ShowSummary();
        Evaluate();
        return;
    }
    case kRemove:
        fEfficiency[fDetector] = fChanged[fDetector] = CXDetectorEfficiency();
        fReport.clear();
        ShowSummary();
        Evaluate();
        return;
    case kEvaluate: Evaluate(); return;
    case kPlot:
    {
        const auto &e = fEfficiency[fDetector];
        if (e.Empty())
        {
            gbash_color->WarningMessage(Form("%s has no efficiency", fDetector.c_str()));
            return;
        }
        if (!CXEfficiency::Draw(e, Form("Full-energy add-back efficiency of %s", fDetector.c_str()),
                                Form("cx_efficiency_%s", fDetector.c_str())))
            gbash_color->ErrorMessage("The efficiency function cannot be rebuilt");
        return;
    }
    case kOK: Finish(kTRUE); return;
    case kCancel: Finish(kFALSE); return;
    default: return;
    }
}
