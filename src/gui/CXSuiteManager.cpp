/********************************************************************************
 *   Analysis suite manager: see CXSuiteManager.h                               *
 *                                                                              *
 *   This software is governed by the CeCILL-B license under French law.       *
 ********************************************************************************/

#include "CXSuiteManager.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <fstream>
#include <map>
#include <regex>
#include <sstream>

#include "TCanvas.h"
#include "TF1.h"
#include "TFile.h"
#include "TGButton.h"
#include "TGCanvas.h"
#include "TGComboBox.h"
#include "TGFileDialog.h"
#include "TGLabel.h"
#include "TGListTree.h"
#include "TGMenu.h"
#include "TGMsgBox.h"
#include "TGTextView.h"
#include "TGraph.h"
#include "TH1D.h"
#include "TColor.h"
#include "TH2D.h"
#include "TLatex.h"
#include "TList.h"
#include "TObjString.h"
#include "TStyle.h"
#include "TSystem.h"
#include "TTimer.h"
#include "TVirtualPad.h"

#include "CXBashColor.h"
#include "CXDialogBox.h"
#include "CXFit.h"
#include "CXFluxCalibrationDialog.h"
#include "CXFluxCorrectionsDialog.h"
#include "CXFluxOverlay.h"
#include "CXRunFluxDialog.h"
#include "CXEfficiencyDialog.h"
#include "CXLivetimeDialog.h"
#include "CXTargetDialog.h"
#include "CXHist1DPlayer.h"
#include "CXMainWindow.h"
#include "CXNRFKinematics.h"
#include "CXSuiteDetSums.h"
#include "CXSuiteMarker.h"
#include "CXSuiteSaveDialog.h"

using namespace std;

namespace
{
    enum EMenuEntries
    {
        kM_SuiteSettings = 1,
        kM_SuiteClose,
        kM_AddRun,
        kM_AddDetector,
        kM_AddLevel,
        kM_RunEdit,
        kM_RunDelete,
        kM_DetEdit,
        kM_DetDelete,
        kM_LevelEdit,
        kM_LevelAddTransition,
        kM_LevelDelete,
        kM_TrEdit,
        kM_TrAverage,
        kM_TrDelete,
        kM_ObsShow,
        kM_ObsUseEnergy,
        kM_ObsAssign,
        kM_ObsFeeding,
        kM_ObsExclude,
        kM_ObsNotes,
        kM_ObsDelete,
        kM_LineAdd,
        kM_LineCommon,
        kM_LineEdit,
        kM_LineToggle,
        kM_LineDelete,
        kM_FluxCalibration,
        kM_RunFlux,
        kM_RunFluxPlot,
        kM_RunFluxOverlay,
        kM_TargetAdd,
        kM_TargetEdit,
        kM_TargetCopy,
        kM_TargetPosterior,
        kM_TargetDelete,
        kM_FluxCorrections,
        kM_RunDetSums,
        kM_NucleusAdd,
        kM_NucleusEdit,
        kM_NucleusDelete,
        kM_NucleusAddLevel,
        kM_DetEfficiency,
        kM_RunLivetime
    };

    const char *kNewLevelChoice = "<new level from this peak>";

    bool ParseDouble(const TString &in, double &v)
    {
        TString s = in.Strip(TString::kBoth);
        if (s.IsNull() || !s.IsFloat()) return false;
        v = s.Atof();
        return true;
    }

    TGTextButton *MakeButton(TGCompositeFrame *frame, CXSuiteManager *receiver, const char *text, const char *slot,
                             const char *tip)
    {
        auto *b = new TGTextButton(frame, text);
        b->SetToolTipText(tip);
        b->Connect("Clicked()", "CXSuiteManager", receiver, slot);
        frame->AddFrame(b, new TGLayoutHints(kLHintsCenterY | kLHintsExpandX, 2, 2, 0, 0));
        return b;
    }
} // namespace

// ====================================================================== construction

CXSuiteManager::CXSuiteManager(const TGCompositeFrame *MotherFrame, UInt_t w, UInt_t h)
    : TGVerticalFrame(MotherFrame, w, h)
{
    // ---- suite
    auto *group = new TGGroupFrame(this, "Analysis suite", kVerticalFrame);
    group->SetTextColor(CXblue);
    group->SetTitlePos(TGGroupFrame::kLeft);
    AddFrame(group, new TGLayoutHints(kLHintsTop | kLHintsLeft | kLHintsExpandX, 3, 3, 0, 0));

    fSuiteLabel = new TGLabel(group, "No suite open");
    fSuiteLabel->SetTextJustify(kTextLeft);
    group->AddFrame(fSuiteLabel, new TGLayoutHints(kLHintsTop | kLHintsLeft | kLHintsExpandX, -5, -5, 5, 5));

    auto *hf = new TGHorizontalFrame(group);
    MakeButton(hf, this, "New", "NewSuite()", "Create a new analysis suite (its nuclei: 70Ge, 16O...)");
    MakeButton(hf, this, "Open", "OpenSuite()", "Open an analysis suite (suite.json)");
    MakeButton(hf, this, "Close", "CloseSuite()", "Close the analysis suite");
    MakeButton(hf, this, "Settings", "EditSettings()", "Naming rules, tolerances, recoil correction");
    group->AddFrame(hf, new TGLayoutHints(kLHintsTop | kLHintsLeft | kLHintsExpandX, -10, -10, 0, 5));

    // ---- contents
    group = new TGGroupFrame(this, "Contents", kVerticalFrame);
    group->SetTextColor(CXblue);
    group->SetTitlePos(TGGroupFrame::kLeft);
    AddFrame(group, new TGLayoutHints(kLHintsTop | kLHintsLeft | kLHintsExpandX | kLHintsExpandY, 3, 3, 0, 0));

    hf = new TGHorizontalFrame(group);
    MakeButton(hf, this, "+ Run", "AddRun()", "Add a beam-energy run");
    MakeButton(hf, this, "+ Detector", "AddDetector()", "Add a detector and its position");
    MakeButton(hf, this, "+ Nucleus", "AddNucleus()", "Add a nucleus with its own level scheme (70Ge, 16O, 11B...)");
    MakeButton(hf, this, "+ Level", "AddLevel()", "Add a level to the level scheme of a nucleus");
    MakeButton(hf, this, "+ Line", "AddKnownLine()", "Add a background line (room background, calibration source...)");
    MakeButton(hf, this, "+ Target", "AddTarget()", "Add a target: mass, diameter, composition -> areal density");
    group->AddFrame(hf, new TGLayoutHints(kLHintsTop | kLHintsLeft | kLHintsExpandX, -10, -10, 5, 5));

    fTreeCanvas = new TGCanvas(group, 10, 300);
    fTree       = new TGListTree(fTreeCanvas, kHorizontalFrame);
    fTree->Connect("Clicked(TGListTreeItem*,Int_t,Int_t,Int_t)", "CXSuiteManager", this,
                   "ItemClicked(TGListTreeItem*,Int_t,Int_t,Int_t)");
    fTree->Connect("DoubleClicked(TGListTreeItem*,Int_t)", "CXSuiteManager", this,
                   "ItemDoubleClicked(TGListTreeItem*,Int_t)");
    group->AddFrame(fTreeCanvas, new TGLayoutHints(kLHintsTop | kLHintsLeft | kLHintsExpandX | kLHintsExpandY, -10, -10, 0, 5));

    auto *l = new TGLabel(group, "Right click: actions. Double click: a fit is refitted, a run opens its file");
    l->SetTextJustify(kTextLeft);
    group->AddFrame(l, new TGLayoutHints(kLHintsTop | kLHintsLeft | kLHintsExpandX, -10, -10, 0, 5));

    fDetails = new TGTextView(group, 10, 190);
    group->AddFrame(fDetails, new TGLayoutHints(kLHintsBottom | kLHintsLeft | kLHintsExpandX, -10, -10, 0, 5));

    // ---- spectrum markers
    group = new TGGroupFrame(this, "Spectrum markers", kVerticalFrame);
    group->SetTextColor(CXblue);
    group->SetTitlePos(TGGroupFrame::kLeft);
    AddFrame(group, new TGLayoutHints(kLHintsBottom | kLHintsLeft | kLHintsExpandX, 3, 3, 0, 0));

    hf                = new TGHorizontalFrame(group);
    fMarkTransitions  = new TGCheckButton(hf, "Transitions");
    fMarkEscapes      = new TGCheckButton(hf, "SE/DE");
    fMarkLines        = new TGCheckButton(hf, "Lines");
    fMarkAuto         = new TGCheckButton(hf, "Auto");
    fMarkTransitions->SetToolTipText("Expected position of the transitions of the nuclei in the run's target, for the detectors of the histogram:\n"
                                     "only from the levels the run's beam excites (beam shape >= the threshold of the settings) or feeds");
    fMarkEscapes->SetToolTipText("Also mark the single- and double-escape peaks of the transitions already identified (with a full-energy fit)");
    fMarkLines->SetToolTipText("Mark the background lines (hidden lines are not marked)");
    fMarkAuto->SetToolTipText("Mark each 1D histogram when it is drawn");
    fMarkTransitions->SetState(kButtonDown);
    fMarkLines->SetState(kButtonDown);
    fMarkAuto->SetState(kButtonDown);
    for (auto *b : {fMarkTransitions, fMarkEscapes, fMarkLines, fMarkAuto})
        hf->AddFrame(b, new TGLayoutHints(kLHintsCenterY | kLHintsLeft, 0, 6, 0, 0));
    group->AddFrame(hf, new TGLayoutHints(kLHintsTop | kLHintsLeft | kLHintsExpandX, -10, -10, 5, 2));

    // candidate decays (branches) to the lower levels
    hf            = new TGHorizontalFrame(group);
    fMarkBranches = new TGCheckButton(hf, "Branches of");
    fMarkBranches->SetToolTipText("Mark the possible decays of a level to the lower levels that have no transition yet\n"
                                  "(dotted orange '?Ei->Ef'). Click one to fit it: the save dialog proposes the new transition.");
    hf->AddFrame(fMarkBranches, new TGLayoutHints(kLHintsCenterY | kLHintsLeft, 0, 4, 0, 0));
    fBranchLevel = new TGComboBox(hf);
    fBranchLevel->Resize(170, 22);
    hf->AddFrame(fBranchLevel, new TGLayoutHints(kLHintsCenterY | kLHintsLeft | kLHintsExpandX, 0, 4, 0, 0));
    fBranchENSDF = new TGCheckButton(hf, "ENSDF");
    fBranchENSDF->SetToolTipText("Final levels: also the ENSDF adopted levels not in the suite");
    fBranchJpi = new TGCheckButton(hf, "Jpi rule");
    fBranchJpi->SetToolTipText("Only decays allowed as dipole (E1/M1) or E2 by the spin-parities (unknown J^pi: allowed)");
    fBranchJpi->SetState(kButtonDown);
    for (auto *b : {fBranchENSDF, fBranchJpi}) hf->AddFrame(b, new TGLayoutHints(kLHintsCenterY | kLHintsLeft, 0, 4, 0, 0));
    group->AddFrame(hf, new TGLayoutHints(kLHintsTop | kLHintsLeft | kLHintsExpandX, -10, -10, 2, 2));
    for (auto *b : {fMarkTransitions, fMarkEscapes, fMarkLines, fMarkBranches, fBranchENSDF, fBranchJpi})
        b->Connect("Clicked()", "CXSuiteManager", this, "BranchOptionChanged()");
    fBranchLevel->Connect("Selected(Int_t)", "CXSuiteManager", this, "BranchOptionChanged()");

    hf = new TGHorizontalFrame(group);
    MakeButton(hf, this, "Mark", "DrawMarkers()",
               "Mark the expected peaks on the selected spectrum\n(green: already fitted in this run and these detectors).\n"
               "Click a marker to fit its peak.");
    MakeButton(hf, this, "Clear", "ClearMarkers()", "Remove the markers of the selected spectrum");
    group->AddFrame(hf, new TGLayoutHints(kLHintsTop | kLHintsLeft | kLHintsExpandX, -10, -10, 2, 5));

    // ---- coverage
    group = new TGGroupFrame(this, "Coverage", kVerticalFrame);
    group->SetTextColor(CXblue);
    group->SetTitlePos(TGGroupFrame::kLeft);
    AddFrame(group, new TGLayoutHints(kLHintsBottom | kLHintsLeft | kLHintsExpandX, 3, 3, 0, 0));

    hf               = new TGHorizontalFrame(group);
    fCoverageNucleus = new TGComboBox(hf);
    fCoverageNucleus->Resize(90, 22);
    hf->AddFrame(fCoverageNucleus, new TGLayoutHints(kLHintsCenterY | kLHintsLeft, 2, 2, 0, 0));
    fCoverageRun = new TGComboBox(hf);
    fCoverageRun->Resize(150, 22);
    hf->AddFrame(fCoverageRun, new TGLayoutHints(kLHintsCenterY | kLHintsLeft | kLHintsExpandX, 2, 2, 0, 0));
    MakeButton(hf, this, "Draw", "DrawCoverage()",
               "Transitions versus runs (number of detector groups with a fit),\n"
               "or versus detector groups for one run (number of fits)");
    group->AddFrame(hf, new TGLayoutHints(kLHintsTop | kLHintsLeft | kLHintsExpandX, -10, -10, 5, 5));
    FillCoverageRuns();
    FillCoverageNuclei();
    FillBranchLevels();
}

CXSuiteManager::~CXSuiteManager()
{
    // open flux dialogs must not call back into a deleted manager
    if (fFluxCalDialog) fFluxCalDialog->Detach();
    if (fFluxCorrDialog) fFluxCorrDialog->Detach();
    for (auto &[id, d] : fRunFluxDialogs) d->Detach();
    if (fEfficiencyDialog) fEfficiencyDialog->Detach();
    for (auto &[id, d] : fLivetimeDialogs) d->Detach();
    delete fSuite;
    delete fContextMenu;
}

void CXSuiteManager::CloseFluxDialogs()
{
    if (fFluxCalDialog)
    {
        fFluxCalDialog->Detach();
        fFluxCalDialog->DeleteWindow();
    }
    if (fFluxCorrDialog)
    {
        fFluxCorrDialog->Detach();
        fFluxCorrDialog->DeleteWindow();
    }
    for (auto &[id, d] : fRunFluxDialogs)
    {
        d->Detach();
        d->DeleteWindow();
    }
    if (fEfficiencyDialog)
    {
        fEfficiencyDialog->Detach();
        fEfficiencyDialog->DeleteWindow();
    }
    for (auto &[id, d] : fLivetimeDialogs)
    {
        d->Detach();
        d->DeleteWindow();
    }
    fFluxCalDialog    = nullptr;
    fFluxCorrDialog   = nullptr;
    fEfficiencyDialog = nullptr;
    fRunFluxDialogs.clear();
    fLivetimeDialogs.clear();
}

void CXSuiteManager::UpdateRunFluxDialogs()
{
    if (fSuite == nullptr) return;
    for (auto &[id, d] : fRunFluxDialogs) d->SetCalibration(fSuite->fFluxCalibration);
}

const TGWindow *CXSuiteManager::DialogParent()
{
    if (fMainWindow) return fMainWindow;
    return GetMainFrame();
}

TString CXSuiteManager::FormatValue(double value, double error, int default_decimals)
{
    if (!(error > 0.) || !std::isfinite(error)) return Form("%.*f", default_decimals, value);
    // two significant digits on the uncertainty
    int dec = (int)std::max(0., -std::floor(std::log10(error)) + 1.);
    dec     = std::min(dec, 8);
    long e  = std::lround(error * std::pow(10., dec));
    if (e >= 100 && dec > 0)
    {
        dec--;
        e = std::lround(error * std::pow(10., dec));
    }
    return Form("%.*f(%ld)", dec, value, e);
}

Bool_t CXSuiteManager::Confirm(const TString &title, const TString &message)
{
    Int_t ret = 0;
    new TGMsgBox(gClient->GetRoot(), DialogParent(), title, message, kMBIconQuestion, kMBYes | kMBNo, &ret);
    return ret == kMBYes;
}

// ====================================================================== suite open / close

void CXSuiteManager::UpdateLabels()
{
    TString nuclei;
    if (fSuite)
        for (auto &n : fSuite->fNuclei) nuclei += (nuclei.IsNull() ? "" : ", ") + TString(n.name.c_str());
    TString name = fSuite ? TString::Format("%s (%s)", fSuite->fName.c_str(), nuclei.Data()) : TString("");
    fSuiteLabel->SetText(fSuite ? Form("Active: %s", name.Data()) : "No suite open");
    fSuiteLabel->SetTextColor(fSuite ? CXgreen : CXblack);
    if (fMainWindow && fMainWindow->GetHist1DPlayer()) fMainWindow->GetHist1DPlayer()->SetSuiteLabel(name);
    Layout();
}

TString CXSuiteManager::LastSuiteFile()
{
    TString f = "${HOME}/.cubix_last_suite";
    gSystem->ExpandPathName(f);
    return f;
}

namespace
{
void RememberSuite(const std::string &json)
{
    std::ofstream out(CXSuiteManager::LastSuiteFile().Data());
    if (out) out << json << std::endl;
}
void ForgetSuite() { gSystem->Unlink(CXSuiteManager::LastSuiteFile()); }
} // namespace

Bool_t CXSuiteManager::LoadSuite(const char *path)
{
    TString p = path;
    gSystem->ExpandPathName(p);
    string error;
    CXAnalysisSuite *suite = CXAnalysisSuite::Open(p.Data(), error);
    if (suite == nullptr)
    {
        gbash_color->ErrorMessage(Form("Analysis suite not opened: %s", error.c_str()));
        return false;
    }
    CloseFluxDialogs();
    delete fSuite;
    fSuite = suite;
    fMarkerGeneration++;
    fENSDFCache.clear();
    // runs without a run time: from run_info of their file (saved with the next change of the suite)
    if (int n = fSuite->FillRunTimes()) gbash_color->InfoMessage(Form("Run time read from run_info for %d run(s)", n));
    fRefs.clear();
    fSelected = TreeRef();
    while (TGListTreeItem *it = fTree->GetFirstItem()) fTree->DeleteItem(it);

    UpdateLabels();
    FillCoverageRuns();
    FillCoverageNuclei();
    FillBranchLevels();
    RefreshTree();
    ShowDetails(TreeRef());
    gbash_color->InfoMessage(Form("Analysis suite opened: %s", fSuite->GetJSONFileName().c_str()));
    if (!fSuite->fBackupFile.empty())
        gbash_color->InfoMessage(Form("Suite written in an older format: converted, the original file is kept as %s",
                                      fSuite->fBackupFile.c_str()));
    MigrateTargetLines();
    if (!fSuite->fBackupFile.empty() && fSuite->fLoadedFormat < 2)
    {
        // converted from an older format: written at once in the current one
        string serr;
        if (!fSuite->Save(serr)) gbash_color->ErrorMessage(Form("Converted suite not saved: %s", serr.c_str()));
    }
    RememberSuite(fSuite->GetJSONFileName());
    return true;
}

void CXSuiteManager::MigrateTargetLines()
{
    if (fSuite == nullptr || !fSuite->HasTargetLines()) return;
    vector<string> report;
    fSuite->MigrateTargetLines([this](const string &n) { return ENSDFLevels(n); }, report);
    for (auto &r : report) gbash_color->InfoMessage(Form("Target lines -> nuclei: %s", r.c_str()));
    UpdateLabels();
    FillCoverageNuclei();
    Commit();
}

Bool_t CXSuiteManager::LoadLastSuite()
{
    std::ifstream in(LastSuiteFile().Data());
    std::string path;
    if (!in || !std::getline(in, path) || path.empty()) return false;
    in.close();
    if (gSystem->AccessPathName(path.c_str()))
    {
        gbash_color->WarningMessage(Form("Last analysis suite not found, not reopened: %s", path.c_str()));
        ForgetSuite();
        return false;
    }
    return LoadSuite(path.c_str());
}

void CXSuiteManager::NewSuite()
{
    TString name    = "";
    TString parent  = gSystem->WorkingDirectory();
    TString nuclei_text = "";

    auto *diag = new CXDialogBox(DialogParent(), "New analysis suite");
    diag->Add("Suite name (name of its folder)", name);
    diag->Add("Parent folder", parent);
    diag->Add("Nuclei (ex: 70Ge, 16O; more later with + Nucleus)", nuclei_text);
    Bool_t ok = kFALSE;
    diag->Popup(&ok);
    if (!ok) return;

    name = name.Strip(TString::kBoth);
    if (name.IsNull() || name.Contains("/"))
    {
        gbash_color->ErrorMessage("Invalid suite name");
        return;
    }
    gSystem->ExpandPathName(parent);

    // masses from the tkn database (editable later: right click a nucleus)
    vector<pair<string, double>> nuclei;
    TString masses;
    std::unique_ptr<TObjArray> tokens(nuclei_text.Tokenize(", ;"));
    if (fMainWindow) fMainWindow->pause_db_loading(true);
    for (TObject *o : *tokens)
    {
        string nuc = CXAnalysisSuite::NormalizeNucleus(static_cast<TObjString *>(o)->GetString().Data());
        if (nuc.empty())
        {
            gbash_color->ErrorMessage(Form("Nucleus '%s' not understood: give it as 70Ge", static_cast<TObjString *>(o)->GetString().Data()));
            if (fMainWindow) fMainWindow->pause_db_loading(false);
            return;
        }
        bool from_db = false;
        double M     = CXAnalysisSuite::NuclearMassFromSymbol(nuc, from_db);
        nuclei.emplace_back(nuc, M);
        masses += Form("%s%s M = %.7f u%s", masses.IsNull() ? "" : ", ", nuc.c_str(), CXAnalysisSuite::MassToU(M), from_db ? "" : " (A x u)");
    }
    if (fMainWindow) fMainWindow->pause_db_loading(false);

    string error;
    CXAnalysisSuite *suite = CXAnalysisSuite::Create(parent.Data(), name.Data(), nuclei, error);
    if (suite == nullptr)
    {
        gbash_color->ErrorMessage(Form("Analysis suite not created: %s", error.c_str()));
        return;
    }
    CloseFluxDialogs();
    delete fSuite;
    fSuite = suite;
    fMarkerGeneration++;
    fENSDFCache.clear();
    // the ground states take their J^pi from ENSDF
    for (auto &n : fSuite->fNuclei)
        for (auto &e : ENSDFLevels(n.name))
            if (e.energy == 0.)
                for (int lid : fSuite->GetLevelsOfNucleus(n.name))
                    if (auto *l = fSuite->GetLevel(lid); l->energy == 0. && l->jpi.empty())
                    {
                        l->jpi          = e.jpi;
                        l->ensdf_energy = 0.;
                    }
    string serr;
    fSuite->Save(serr);
    fRefs.clear();
    fSelected = TreeRef();
    while (TGListTreeItem *it = fTree->GetFirstItem()) fTree->DeleteItem(it);

    UpdateLabels();
    FillCoverageRuns();
    FillCoverageNuclei();
    FillBranchLevels();
    RefreshTree();
    RememberSuite(fSuite->GetJSONFileName());
    gbash_color->InfoMessage(Form("Analysis suite created: %s%s%s", fSuite->GetJSONFileName().c_str(), masses.IsNull() ? "" : ": ",
                                  masses.Data()));
}

void CXSuiteManager::OpenSuite()
{
    static TString dir = gSystem->WorkingDirectory();
    static const char *types[] = {"Analysis suite", "suite.json", "JSON files", "*.json", "All files", "*", nullptr, nullptr};
    TGFileInfo fi;
    fi.fFileTypes = types;
    fi.SetIniDir(dir);
    new TGFileDialog(gClient->GetRoot(), DialogParent(), kFDOpen, &fi);
    if (fi.fFilename == nullptr) return;
    dir = fi.fIniDir;
    LoadSuite(fi.fFilename);
}

void CXSuiteManager::CloseSuite()
{
    if (fSuite == nullptr) return;
    gbash_color->InfoMessage(Form("Analysis suite closed: %s", fSuite->fName.c_str()));
    ForgetSuite(); // closed by hand: not reopened at the next launch
    ClearMarkers();
    CloseFluxDialogs();
    delete fSuite;
    fSuite = nullptr;
    fSelected = TreeRef();
    UpdateLabels();
    FillCoverageRuns();
    FillBranchLevels();
    RefreshTree();
    ShowDetails(TreeRef());
}

Bool_t CXSuiteManager::Commit()
{
    if (fSuite == nullptr) return kFALSE;
    fMarkerGeneration++;
    fSuite->Recompute();
    string error;
    Bool_t ok = fSuite->Save(error);
    if (!ok) gbash_color->ErrorMessage(Form("Analysis suite not saved: %s", error.c_str()));
    RefreshTree();
    FillCoverageRuns();
    FillCoverageNuclei();
    FillBranchLevels();
    ShowDetails(fSelected);
    return ok;
}

void CXSuiteManager::EditSettings()
{
    if (fSuite == nullptr)
    {
        gbash_color->WarningMessage("No analysis suite open");
        return;
    }
    auto &s = fSuite->fSettings;

    TString field     = s.detector_field_regex;
    TString token     = s.detector_token_regex;
    TString beam      = s.beam_energy_regex;
    TString unit      = Form("%g", s.beam_energy_unit);
    TString tolerance = Form("%g", s.match_tolerance);
    TString halfwidth = Form("%g", s.marker_fit_halfwidth);
    TString beamfwhm  = Form("%g", 100. * s.beam_fwhm_rel);
    TString fluxtol   = Form("%g", 100. * s.flux_fwhm_tolerance);
    TString excite    = Form("%g", 100. * s.excitation_threshold);
    TString ltline    = Form("%g", s.livetime_line);
    TString recoil    = s.apply_recoil ? "yes" : "no";
    TString notes     = fSuite->fNotes;

    auto *diag = new CXDialogBox(DialogParent(), "Analysis suite settings");
    diag->Add("Detector part of the histogram name (regex, group 1)", field);
    diag->Add("Detector names in that part (regex)", token);
    diag->Add("Beam energy in the file name (regex, group 1)", beam);
    diag->Add("keV per unit of the captured beam energy", unit);
    diag->Add("Transition suggestion tolerance (keV)", tolerance);
    diag->Add("Half-width of a fit started from a marker (keV)", halfwidth);
    diag->Add("Beam FWHM when a run has neither a FWHM nor a beam shape (% of the beam energy)", beamfwhm);
    diag->Add("A level is excited when the beam shape at its energy reaches (% of its maximum)", excite);
    diag->Add("Warn when the beam-shape FWHM differs from the run's by more than (%)", fluxtol);
    diag->Add("Live time: background line whose rate gives the live fraction (keV)", ltline);
    diag->AddCombo("Recoil + Doppler correction of the level energies", recoil, {"yes", "no"});
    diag->Add("Notes", notes);
    Bool_t ok = kFALSE;
    diag->Popup(&ok);
    if (!ok) return;

    for (auto *re : {&field, &token, &beam})
    {
        try
        {
            std::regex test(re->Data());
        } catch (const std::regex_error &e)
        {
            gbash_color->ErrorMessage(Form("Invalid regular expression '%s': %s", re->Data(), e.what()));
            return;
        }
    }
    double u = s.beam_energy_unit, tol = s.match_tolerance, hw = s.marker_fit_halfwidth, bf = 100. * s.beam_fwhm_rel;
    double ft = 100. * s.flux_fwhm_tolerance, ex = 100. * s.excitation_threshold, lt = s.livetime_line;
    if (!ParseDouble(unit, u) || !ParseDouble(tolerance, tol) || !ParseDouble(halfwidth, hw) || hw <= 0. || !ParseDouble(beamfwhm, bf) || bf <= 0. ||
        !ParseDouble(fluxtol, ft) || ft <= 0. || !ParseDouble(excite, ex) || ex <= 0. || ex >= 100. || !ParseDouble(ltline, lt) || lt <= 0.)
    {
        gbash_color->ErrorMessage("Invalid number in the settings, nothing changed");
        return;
    }
    fSuite->fNotes          = notes.Data();
    s.detector_field_regex  = field.Data();
    s.detector_token_regex  = token.Data();
    s.beam_energy_regex     = beam.Data();
    s.beam_energy_unit      = u;
    s.match_tolerance       = tol;
    s.marker_fit_halfwidth  = hw;
    s.beam_fwhm_rel         = bf / 100.;
    s.flux_fwhm_tolerance   = ft / 100.;
    s.excitation_threshold  = ex / 100.;
    s.livetime_line         = lt;
    s.apply_recoil          = (recoil == "yes");
    UpdateLabels();
    Commit();
}

// ====================================================================== tree

void CXSuiteManager::CollectOpenItems(TGListTreeItem *item, set<string> &open)
{
    for (; item; item = item->GetNextSibling())
    {
        auto *ref = static_cast<TreeRef *>(item->GetUserData());
        if (ref && item->IsOpen()) open.insert(ref->Key());
        CollectOpenItems(item->GetFirstChild(), open);
    }
}

TGListTreeItem *CXSuiteManager::AddTreeItem(TGListTreeItem *parent, const TString &text, const TreeRef &ref,
                                            const set<string> &open, const char *icon)
{
    fRefs.push_back(ref);
    TreeRef *p           = &fRefs.back();
    const TGPicture *pic = icon ? gClient->GetPicture(icon) : nullptr;
    TGListTreeItem *item = fTree->AddItem(parent, text, p, pic, pic);
    if (open.count(ref.Key())) fTree->OpenItem(item);
    if (ref.Key() == fSelected.Key())
    {
        fTree->HighlightItem(item);
        fTree->SetSelected(item);
    }
    return item;
}

vector<int> CXSuiteManager::SortedLevels(const string &nucleus)
{
    vector<int> ids;
    if (fSuite == nullptr) return ids;
    if (!nucleus.empty()) return fSuite->GetLevelsOfNucleus(nucleus);
    for (auto &n : fSuite->fNuclei)
        for (int lid : fSuite->GetLevelsOfNucleus(n.name)) ids.push_back(lid);
    // levels of a nucleus that is not in the list (should not happen): at the end
    for (auto &l : fSuite->fLevels)
        if (find(ids.begin(), ids.end(), l.id) == ids.end()) ids.push_back(l.id);
    return ids;
}

void CXSuiteManager::RefreshTree()
{
    set<string> open;
    CollectOpenItems(fTree->GetFirstItem(), open);
    while (TGListTreeItem *it = fTree->GetFirstItem()) fTree->DeleteItem(it);
    fRefs.clear();

    if (fSuite)
    {
        auto make = [](int kind, int id = -1, const string &name = "") {
            TreeRef r;
            r.kind = kind;
            r.id   = id;
            r.name = name;
            return r;
        };
        if (open.empty())
        {
            open.insert(make(kSuiteItem).Key());
            open.insert(make(kNucleiFolder).Key());
            for (auto &n : fSuite->fNuclei) open.insert(make(kNucleusItem, -1, n.name).Key());
            open.insert(make(kUnassignedFolder).Key());
        }

        auto obsLabel = [this](const CXSuiteObservation &o, bool source) {
            string tag  = CXAnalysisSuite::PeakTypeTag(o.peak_type);
            if (!tag.empty()) tag = "[" + tag + "] ";
            TString s   = Form("%s%s%s#%d  %s | %s | E %s | A %s", source ? "* " : "", tag.c_str(),
                               o.excluded ? "[excl] " : "", o.id, fSuite->RunLabel(o.run_id).c_str(),
                               CXAnalysisSuite::GroupName(o.detectors).c_str(), FormatValue(o.peak.centroid, o.peak.centroid_err).Data(),
                               FormatValue(o.peak.area, o.peak.area_err, 0).Data());
            return s;
        };

        TString nuclei;
        for (auto &n : fSuite->fNuclei) nuclei += (nuclei.IsNull() ? "" : ", ") + TString(n.name.c_str());
        TGListTreeItem *root = AddTreeItem(nullptr, Form("%s  [%s]", fSuite->fName.c_str(), nuclei.Data()), make(kSuiteItem), open);

        // runs
        TGListTreeItem *folder = AddTreeItem(root, Form("Runs (%zu)", fSuite->fRuns.size()), make(kRunsFolder), open);
        for (auto &r : fSuite->fRuns)
        {
            int n = 0;
            for (auto &o : fSuite->fObservations)
                if (o.run_id == r.id) n++;
            auto *tg     = fSuite->GetTarget(r.target_id);
            TString text = Form("%s   (beam %.1f keV, %s%d fits)", r.name.c_str(), r.beam_energy,
                                tg ? Form("target %s, ", tg->name.c_str()) : "", n);
            AddTreeItem(folder, text, make(kRunItem, r.id), open, "h1_t.xpm");
        }

        // lines sorted by energy; a line item lists its fits
        vector<int> lines;
        for (auto &k : fSuite->fKnownLines) lines.push_back(k.id);
        sort(lines.begin(), lines.end(), [this](int a, int b) { return fSuite->GetKnownLine(a)->energy < fSuite->GetKnownLine(b)->energy; });
        auto addLine = [&](TGListTreeItem *parent, int kid) {
            auto *k         = fSuite->GetKnownLine(kid);
            vector<int> obs = fSuite->GetObservationsOfKnownLine(kid);
            TString text    = Form("%s  %s keV  [%s]", k->name.c_str(), FormatValue(k->energy, k->energy_err, 3).Data(), k->kind.c_str());
            if (!obs.empty()) text += Form("  (%zu fits)", obs.size());
            if (!k->shown) text += "  [hidden]";
            if (!k->nucleus.empty()) text += Form("  [line of %s: not moved to the nucleus yet (no ENSDF levels)]", k->nucleus.c_str());
            TGListTreeItem *kitem = AddTreeItem(parent, text, make(kKnownLineItem, kid), open, "arrow_right.xpm");
            for (int oid : obs) AddTreeItem(kitem, obsLabel(*fSuite->GetObservation(oid), false), make(kObservationItem, oid), open, "h1_t.xpm");
        };

        // targets, with the nuclei of the suite they hold
        folder = AddTreeItem(root, Form("Targets (%zu)", fSuite->fTargets.size()), make(kTargetsFolder), open);
        for (auto &t : fSuite->fTargets)
        {
            TString text = Form("%s   (%s", t.name.c_str(), t.Formula().c_str());
            if (t.result.computed)
                text += Form(", %s: %s /mm2", t.result.isotope.c_str(), CXTarget::FormatValue(t.result.mean, t.result.sd).c_str());
            TString held;
            for (auto &n : fSuite->fNuclei)
                if (CXAnalysisSuite::TargetIsotopePercent(t, n.name) != 0.) held += (held.IsNull() ? "" : ", ") + TString(n.name.c_str());
            if (!held.IsNull()) text += Form("; nuclei %s", held.Data());
            text += ")";
            AddTreeItem(folder, text, make(kTargetItem, t.id), open, "bld_radiobutton.xpm");
        }

        // beam flux: calibration and corrections
        {
            const auto &cal = fSuite->fFluxCalibration;
            int nfit        = 0;
            for (auto &sg : cal.segments)
                if (sg.fitted) nfit++;
            folder = AddTreeItem(root, "Beam flux", make(kFluxFolder), open);
            AddTreeItem(folder,
                        Form("Calibration C(E) = %s / %s counts  (%zu points, %d/%zu segments fitted)", cal.reference.c_str(),
                             cal.monitor.c_str(), cal.points.size(), nfit, cal.segments.size()),
                        make(kFluxCalibrationItem), open, "h1_t.xpm");
            TString abs;
            for (auto &a : cal.absorbers) abs += Form("%s%s %g cm", abs.IsNull() ? "" : ", ", a.name.c_str(), a.thickness);
            TString eff = cal.efficiency.empty() ? TString("not given (1)") : TString::Format("%zu points", cal.efficiency.size());
            AddTreeItem(folder,
                        Form("Flux corrections  (%s efficiency: %s; absorbers: %s)", cal.reference.c_str(), eff.Data(),
                             abs.IsNull() ? "none" : abs.Data()),
                        make(kFluxCorrectionsItem), open, "h1_t.xpm");
        }

        // detectors
        folder = AddTreeItem(root, Form("Detectors (%zu)", fSuite->fDetectors.size()), make(kDetectorsFolder), open);
        for (auto &d : fSuite->fDetectors)
            AddTreeItem(folder, Form("%s   theta %.1f  phi %.1f%s", d.name.c_str(), d.theta, d.phi, d.efficiency.Empty() ? "" : "   (efficiency)"),
                        make(kDetectorItem, -1, d.name), open, "bld_radiobutton.xpm");

        // nuclei, each with its level scheme
        folder = AddTreeItem(root, Form("Nuclei (%zu)", fSuite->fNuclei.size()), make(kNucleiFolder), open);
        for (auto &n : fSuite->fNuclei)
        {
        vector<int> nlevels = SortedLevels(n.name);
        size_t ntr = 0;
        for (auto &t : fSuite->fTransitions)
            if (fSuite->TransitionNucleus(t.id) == n.name) ntr++;
        TGListTreeItem *nitem = AddTreeItem(folder, Form("%s   (M = %.6f u, %zu levels, %zu transitions)", n.name.c_str(),
                                                         CXAnalysisSuite::MassToU(n.mass), nlevels.size(), ntr),
                                            make(kNucleusItem, -1, n.name), open, "levelscheme_t.png");
        for (int lid : nlevels)
        {
            auto *l = fSuite->GetLevel(lid);
            TString text = Form("%s keV", l->energy == 0. && l->energy_err == 0. ? "0" : FormatValue(l->energy, l->energy_err).Data());
            if (!l->jpi.empty()) text += Form("  %s", l->jpi.c_str());
            if (l->tentative) text += "  (tentative)";
            if (l->energy_mode != "transition" && l->energy != 0.) text += "  [manual energy]";
            TGListTreeItem *litem = AddTreeItem(nitem, text, make(kLevelItem, lid), open, "levelscheme_t.png");

            vector<int> trs = fSuite->GetTransitionsFromLevel(lid);
            sort(trs.begin(), trs.end(), [this](int a, int b) {
                return fSuite->GetLevel(fSuite->GetTransition(a)->to_level)->energy <
                       fSuite->GetLevel(fSuite->GetTransition(b)->to_level)->energy;
            });
            for (int tid : trs)
            {
                auto *t      = fSuite->GetTransition(tid);
                TString text = Form("-> %s : ", fSuite->LevelLabel(t->to_level).c_str());
                if (t->has_energy)
                {
                    text += Form("%s keV  ", FormatValue(t->energy, t->energy_err).Data());
                    if (t->energy_mode == "observation")
                        text += Form("[fit #%d]", t->energy_observation_id);
                    else
                        text += (t->n_used > 1) ? Form("[mean of %d, chi2r %.2f]", t->n_used, t->chi2r) : TString("[1 fit]");
                } else
                    text += "no fit";
                TGListTreeItem *titem = AddTreeItem(litem, text, make(kTransitionItem, tid), open, "arrow_right.xpm");
                for (int oid : fSuite->GetObservationsOfTransition(tid))
                {
                    auto *o     = fSuite->GetObservation(oid);
                    bool source = (t->energy_mode == "observation" && t->energy_observation_id == oid);
                    AddTreeItem(titem, obsLabel(*o, source), make(kObservationItem, oid), open, "h1_t.xpm");
                }
            }
        }
        }

        // background lines (and format-1 target lines not moved to their nucleus yet)
        folder = AddTreeItem(root, Form("Background Lines (%zu)", lines.size()), make(kKnownLinesFolder), open);
        for (int kid : lines) addLine(folder, kid);

        // unassigned fits
        vector<int> unassigned;
        for (auto &o : fSuite->fObservations)
            if (fSuite->GetTransition(o.transition_id) == nullptr && fSuite->GetKnownLine(o.known_line_id) == nullptr)
                unassigned.push_back(o.id);
        folder = AddTreeItem(root, Form("Unassigned fits (%zu)", unassigned.size()), make(kUnassignedFolder), open);
        for (int oid : unassigned) AddTreeItem(folder, obsLabel(*fSuite->GetObservation(oid), false), make(kObservationItem, oid), open, "h1_t.xpm");
    }

    fTree->ClearViewPort();
    fClient->NeedRedraw(fTree);
    fTreeCanvas->Layout();
}

void CXSuiteManager::FillCoverageRuns()
{
    if (fCoverageRun == nullptr) return;
    Int_t previous = fCoverageRun->GetSelected();
    fCoverageRun->RemoveAll();
    fCoverageRun->AddEntry("All runs", 0);
    bool found = (previous <= 0);
    if (fSuite)
        for (auto &r : fSuite->fRuns)
        {
            fCoverageRun->AddEntry(Form("Run %s", r.name.c_str()), r.id + 1);
            if (r.id + 1 == previous) found = true;
        }
    fCoverageRun->Select(found && previous > 0 ? previous : 0, kFALSE);
}

void CXSuiteManager::FillCoverageNuclei()
{
    if (fCoverageNucleus == nullptr) return;
    TString previous = fCoverageNucleus->GetSelectedEntry() ? fCoverageNucleus->GetSelectedEntry()->GetTitle() : "";
    fCoverageNucleus->RemoveAll();
    fCoverageNucleus->AddEntry("All nuclei", 0);
    int sel = 0;
    if (fSuite)
        for (size_t i = 0; i < fSuite->fNuclei.size(); i++)
        {
            fCoverageNucleus->AddEntry(fSuite->fNuclei[i].name.c_str(), i + 1);
            if (previous == fSuite->fNuclei[i].name.c_str()) sel = i + 1;
        }
    fCoverageNucleus->Select(sel, kFALSE);
}

void CXSuiteManager::FillBranchLevels()
{
    if (fBranchLevel == nullptr) return;
    Int_t previous = fBranchLevel->GetSelected();
    fBranchLevel->RemoveAll();
    fBranchLevel->AddEntry("levels excited by the beam", 0);
    bool found = (previous <= 0);
    if (fSuite)
        for (int lid : SortedLevels())
        {
            auto *l = fSuite->GetLevel(lid);
            if (l->energy <= 0.) continue; // the ground state does not decay
            fBranchLevel->AddEntry(Form("%s level %.1f keV %s", l->nucleus.c_str(), l->energy, l->jpi.c_str()), lid + 1);
            if (lid + 1 == previous) found = true;
        }
    fBranchLevel->Select(found && previous > 0 ? previous : 0, kFALSE);
}

// ====================================================================== details

void CXSuiteManager::ShowDetails(const TreeRef &ref)
{
    ostringstream s;
    if (fSuite == nullptr)
    {
        s << "No analysis suite open.\n\n"
          << "New: create a suite (its nuclei: 70Ge, 16O...).\n"
          << "Open: open an existing suite.json.\n\n"
          << "With a suite open, 'Save fit result' in the 1D player\n"
          << "saves the fitted peaks in the suite.";
        fDetails->LoadBuffer(s.str().c_str());
        return;
    }

    switch (ref.kind)
    {
    case kRunItem:
    {
        auto *r = fSuite->GetRun(ref.id);
        if (!r) break;
        s << "Run " << r->name << "\n"
          << "Beam energy: " << r->beam_energy << " keV";
        if (r->beam_fwhm > 0.) s << ", FWHM " << r->beam_fwhm << " keV";
        s << "\nFiles:\n";
        for (auto &f : r->files) s << "  " << f << "\n";
        if (!r->notes.empty()) s << "Notes: " << r->notes << "\n";
        if (auto *t = fSuite->GetTarget(r->target_id))
        {
            s << "Target: " << t->name << " (" << t->Formula() << ")";
            if (t->result.computed)
                s << ", " << t->result.isotope << ": " << CXTarget::FormatValue(t->result.mean, t->result.sd) << " /mm2";
            s << "\n";
        } else
            s << "Target: not set (Edit run...)\n";
        s << "\n" << CXFlux::Summary(r->flux, fSuite->fFluxCalibration.monitor, fSuite->fFluxCalibration.reference);
        s << "\nLive fraction of the detectors (Live time...):\n";
        for (auto &lt : fSuite->GetLivetimes(r->id))
        {
            s << Form("  %-4s ", lt.detector.c_str());
            if (lt.Known())
                s << Form("%.4f +- %.4f  (%s)", lt.used, lt.used_err, lt.source == "manual" ? "entered" : "from the fit");
            else
                s << "unknown: " << lt.missing;
            if (!lt.warning.empty()) s << "  -- " << lt.warning;
            s << "\n";
        }
        break;
    }
    case kNucleiFolder:
        s << "Nuclei of the suite, each with its own level scheme.\n"
          << "Markers, suggestions and new transitions only use the nuclei of the run's target\n"
          << "(isotope abundance > 0, given or natural); runs without a target use every nucleus.\n\n";
        for (auto &n : fSuite->fNuclei)
        {
            s << "  " << n.name << ": in targets";
            int k = 0;
            for (auto &t : fSuite->fTargets)
                if (double p = CXAnalysisSuite::TargetIsotopePercent(t, n.name); p != 0.)
                    s << (k++ ? ", " : " ") << t.name << (p > 0. ? Form(" (%.3g %%)", p) : "");
            if (k == 0) s << " none";
            s << "\n";
        }
        break;
    case kNucleusItem:
    {
        auto *n = fSuite->GetNucleus(ref.name);
        if (!n) break;
        s << "Nucleus " << n->name << "\nM = " << Form("%.7f", CXAnalysisSuite::MassToU(n->mass)) << " u (M c2 = " << Form("%.3f", n->mass)
          << " keV)\n"
          << fSuite->GetLevelsOfNucleus(n->name).size() << " levels, " << ENSDFLevels(n->name).size() << " ENSDF adopted levels\n";
        s << "Targets holding it:";
        int k = 0;
        for (auto &t : fSuite->fTargets)
            if (double p = CXAnalysisSuite::TargetIsotopePercent(t, n->name); p != 0.)
                s << (k++ ? ", " : " ") << t.name << (p > 0. ? Form(" (%.3g %%)", p) : "");
        if (k == 0) s << " none (only runs without a target show its markers)";
        s << "\n";
        if (!n->notes.empty()) s << "Notes: " << n->notes << "\n";
        break;
    }
    case kTargetItem:
    {
        auto *t = fSuite->GetTarget(ref.id);
        if (!t) break;
        s << CXTarget::Summary(*t);
        vector<int> runs = fSuite->GetRunsOfTarget(t->id);
        s << "\nRuns with this target:";
        if (runs.empty()) s << " none (Edit run... to choose it)";
        for (int rid : runs) s << " " << fSuite->RunLabel(rid);
        s << "\n";
        break;
    }
    case kFluxFolder:
    case kFluxCalibrationItem:
    {
        const auto &cal = fSuite->fFluxCalibration;
        s << "Flux calibration: C(E) = " << cal.reference << " counts per " << cal.monitor << " count\n"
          << cal.points.size() << " points, fit: " << (cal.fit.method == "bayesian" ? "Bayesian" : "least squares") << "\n";
        for (auto &sg : cal.segments)
        {
            s << Form("%s [%g, %g] keV, pol%d: ", sg.label.empty() ? "segment" : sg.label.c_str(), sg.emin, sg.emax, sg.degree);
            if (!sg.fitted)
                s << "not fitted\n";
            else
                s << Form("%d points, chi2/ndf = %.3g/%d\n", sg.npoints, sg.chi2, sg.ndf);
        }
        s << "\nGammas at the target = C(E) x " << cal.monitor << " counts / " << cal.reference
          << " efficiency / transmission, divided by t x f_L for the flux.\n";
        if (ref.kind == kFluxFolder) s << "\n" << CXFlux::CorrectionsSummary(cal);
        s << "\nClick an item to edit it.";
        break;
    }
    case kFluxCorrectionsItem:
        s << CXFlux::CorrectionsSummary(fSuite->fFluxCalibration) << "\nClick to edit.";
        break;
    case kDetectorItem:
    {
        auto *d = fSuite->GetDetector(ref.name);
        if (!d) break;
        s << "Detector " << d->name << "\n"
          << "theta = " << d->theta << " deg (polar angle to the beam, +z)\n"
          << "phi   = " << d->phi << " deg (azimuth from +x)\n";
        if (d->distance > 0.) s << "distance = " << d->distance << " cm\n";
        if (!d->notes.empty()) s << "Notes: " << d->notes << "\n";
        if (d->livetime_ref_rate > 0.)
            s << Form("Live time reference: %.2f keV rate in the background runs %.5g +- %.2g counts/s\n", fSuite->fSettings.livetime_line,
                      d->livetime_ref_rate, d->livetime_ref_rate_err);
        else
            s << Form("Live time reference: not set (Edit detector...: %.2f keV rate in the background runs)\n", fSuite->fSettings.livetime_line);
        s << "\n" << CXEfficiency::Summary(d->efficiency) << "\nRight-click -> Efficiency... to import the source data, fit or plot it.\n";
        break;
    }
    case kLevelItem:
    {
        auto *l = fSuite->GetLevel(ref.id);
        if (!l) break;
        s << "Level #" << l->id << " of " << l->nucleus << ": " << FormatValue(l->energy, l->energy_err) << " keV";
        if (!l->jpi.empty()) s << "  J^pi = " << l->jpi;
        if (l->tentative) s << " (tentative)";
        s << "\nEnergy source: ";
        if (l->energy_mode == "transition" && fSuite->GetTransition(l->energy_transition_id))
            s << "transition to " << fSuite->LevelLabel(fSuite->GetTransition(l->energy_transition_id)->to_level);
        else
            s << "manual";
        if (l->ensdf_energy >= 0.)
        {
            s << "\nENSDF (adopted): " << FormatValue(l->ensdf_energy, l->ensdf_energy_err) << " keV";
            if (l->energy_mode == "transition")
                s << "   this - ENSDF = "
                  << FormatValue(l->energy - l->ensdf_energy, sqrt(l->energy_err * l->energy_err + l->ensdf_energy_err * l->ensdf_energy_err))
                  << " keV";
        }
        s << "\nDecays to:\n";
        for (int tid : fSuite->GetTransitionsFromLevel(l->id))
            s << "  " << fSuite->LevelLabel(fSuite->GetTransition(tid)->to_level) << "\n";
        s << "Fed by:\n";
        for (int tid : fSuite->GetTransitionsToLevel(l->id))
            s << "  " << fSuite->LevelLabel(fSuite->GetTransition(tid)->from_level) << "\n";
        if (!l->notes.empty()) s << "Notes: " << l->notes << "\n";
        break;
    }
    case kTransitionItem:
    {
        auto *t = fSuite->GetTransition(ref.id);
        if (!t) break;
        s << "Transition #" << t->id << ": " << fSuite->TransitionLabel(t->id) << "\n";
        if (t->has_energy)
        {
            s << "E(level i) - E(level f) = " << FormatValue(t->energy, t->energy_err) << " keV\n"
              << "Initial level from the fits: " << FormatValue(t->level_energy, t->level_energy_err) << " keV\n";
            if (t->energy_mode == "observation")
                s << "Energy from fit #" << t->energy_observation_id << "\n";
            else
                s << "Weighted mean of " << t->n_used << " fit(s), chi2r = " << t->chi2r << "\n";
        }
        if (!t->multipolarity.empty()) s << "Multipolarity: " << t->multipolarity << "\n";
        s << "Fits (Eg measured, E level deduced):\n";
        for (int oid : fSuite->GetObservationsOfTransition(t->id))
        {
            auto *o = fSuite->GetObservation(oid);
            double e = 0., err = 0.;
            bool ok  = fSuite->GetObservationLevelEnergy(*o, e, err);
            string tag = CXAnalysisSuite::PeakTypeTag(o->peak_type);
            s << "  #" << o->id << (tag.empty() ? "" : " [" + tag + "]") << " " << fSuite->RunLabel(o->run_id) << " "
              << CXAnalysisSuite::GroupName(o->detectors) << ": " << FormatValue(o->peak.centroid, o->peak.centroid_err) << " -> "
              << (ok ? FormatValue(e, err).Data() : "?") << (o->excluded ? " [excluded]" : "")
              << (o->peak_type != "full-energy" ? " (not in the mean)" : "") << "\n";
        }
        if (!t->notes.empty()) s << "Notes: " << t->notes << "\n";
        break;
    }
    case kObservationItem:
    {
        auto *o = fSuite->GetObservation(ref.id);
        if (!o) break;
        bool ok_cos = false;
        double cost = fSuite->GetCosTheta(o->detectors, &ok_cos);
        s << "Fit #" << o->id << "  (" << o->date << ")" << (o->excluded ? "  [excluded]" : "") << "\n"
          << "Run: " << fSuite->RunLabel(o->run_id) << "\n"
          << "Detectors: " << CXAnalysisSuite::GroupName(o->detectors);
        if (ok_cos) s << "  <cos theta> = " << Form("%.3f", cost);
        s << "\nHistogram: " << o->hist_name << "\n"
          << "File: " << (o->file_path.empty() ? "unknown" : o->file_path) << "\n"
          << "Object: " << o->object_path << "\n"
          << "Peak of: " << fSuite->ObservationTargetLabel(o->id) << "  (" << o->peak_type << ")\n"
          << "Peak " << o->peak_index + 1 << "/" << o->fit.peaks.size() << " of the fit, range ["
          << o->fit.range_min << ", " << o->fit.range_max << "] keV\n"
          << "Eg        = " << FormatValue(o->peak.centroid, o->peak.centroid_err) << " keV\n"
          << "Area      = " << FormatValue(o->peak.area, o->peak.area_err, 0) << "\n";
        if (o->peak.area_eff > 0.) s << "Eff. area = " << FormatValue(o->peak.area_eff, o->peak.area_eff_err, 0) << "\n";
        s << "FWHM      = " << FormatValue(o->peak.fwhm, o->peak.fwhm_err) << " keV\n"
          << "chi2/ndf  = " << Form("%.1f/%g", o->fit.chi2, o->fit.ndf) << ", p = " << Form("%.3g", o->fit.pvalue)
          << (o->fit.valid ? "" : "  FIT NOT VALID") << "\n";
        double e = 0., err = 0.;
        if (fSuite->GetObservationLevelEnergy(*o, e, err)) s << "Initial level from this fit: " << FormatValue(e, err) << " keV\n";
        s << "Beam-excited level: "
          << (o->feeding_level_id >= 0 ? fSuite->LevelLabel(o->feeding_level_id) : string("the initial level (direct)")) << "\n";
        if (!o->fit.workspace.empty()) s << "Workspace: " << o->fit.workspace << "\n";
        if (auto *k = fSuite->GetKnownLine(o->known_line_id); k && !fSuite->GetTransition(o->transition_id))
        {
            s << "Line " << FormatValue(k->energy, k->energy_err, 3) << " keV: E + escape - line = "
              << FormatValue(o->peak.centroid + CXAnalysisSuite::EscapeEnergy(o->peak_type) - k->energy, o->peak.centroid_err) << " keV\n";
        }
        if (!o->notes.empty()) s << "Notes: " << o->notes << "\n";
        break;
    }
    case kKnownLineItem:
    {
        auto *k = fSuite->GetKnownLine(ref.id);
        if (!k) break;
        s << "Line " << k->name << ": " << FormatValue(k->energy, k->energy_err, 3) << " keV  [" << k->kind << "]"
          << (k->shown ? "" : "  [hidden: not marked]") << "\n";
        s << "Background line (emitted at rest): marked in every run\n";
        if (!k->nucleus.empty())
            s << "Line of " << k->nucleus << " from an older suite, not moved to the level scheme of " << k->nucleus
              << " (no ENSDF levels found for it when the suite was opened)\n";
        s << "Fits (position + escape energy - expected energy):\n";
        double sw = 0., swx = 0.;
        for (int oid : fSuite->GetObservationsOfKnownLine(k->id))
        {
            auto *o   = fSuite->GetObservation(oid);
            double d  = o->peak.centroid + CXAnalysisSuite::EscapeEnergy(o->peak_type) - k->energy;
            double de = sqrt(o->peak.centroid_err * o->peak.centroid_err + k->energy_err * k->energy_err);
            string tag = CXAnalysisSuite::PeakTypeTag(o->peak_type);
            s << "  #" << o->id << (tag.empty() ? "" : " [" + tag + "]") << " " << fSuite->RunLabel(o->run_id) << " "
              << CXAnalysisSuite::GroupName(o->detectors) << ": " << FormatValue(d, de) << " keV" << (o->excluded ? " [excluded]" : "") << "\n";
            if (!o->excluded && de > 0.)
            {
                sw += 1. / (de * de);
                swx += d / (de * de);
            }
        }
        if (sw > 0.) s << "Weighted mean deviation: " << FormatValue(swx / sw, 1. / sqrt(sw)) << " keV (energy calibration check)\n";
        if (!k->notes.empty()) s << "Notes: " << k->notes << "\n";
        break;
    }
    default:
    {
        s << "Suite " << fSuite->fName << "\nNuclei:\n";
        for (auto &n : fSuite->fNuclei)
            s << "  " << n.name << ": M = " << Form("%.7f", CXAnalysisSuite::MassToU(n.mass)) << " u (M c2 = " << Form("%.3f", n.mass)
              << " keV), " << fSuite->GetLevelsOfNucleus(n.name).size() << " levels\n";
        s << "Folder: " << fSuite->fDirectory << "\n"
          << fSuite->fRuns.size() << " runs, " << fSuite->fDetectors.size() << " detectors, " << fSuite->fLevels.size()
          << " levels, " << fSuite->fTransitions.size() << " transitions, " << fSuite->fObservations.size() << " fits\n"
          << "Recoil + Doppler correction: " << (fSuite->fSettings.apply_recoil ? "on" : "off") << "\n"
          << "Detectors from the histogram name: '" << fSuite->fSettings.detector_field_regex << "' then '"
          << fSuite->fSettings.detector_token_regex << "'\n"
          << "Beam energy from the file name: '" << fSuite->fSettings.beam_energy_regex << "' x "
          << fSuite->fSettings.beam_energy_unit << " keV\n";
        if (!fSuite->fNotes.empty()) s << "Notes: " << fSuite->fNotes << "\n";
        break;
    }
    }
    fDetails->LoadBuffer(s.str().c_str());
}

// ====================================================================== tree interactions

void CXSuiteManager::ItemClicked(TGListTreeItem *item, Int_t btn, Int_t x, Int_t y)
{
    if (item == nullptr || fSuite == nullptr) return;
    auto *ref = static_cast<TreeRef *>(item->GetUserData());
    if (ref == nullptr) return;
    fSelected = *ref;
    ShowDetails(*ref);
    // a level clicked in the tree becomes the level of the branch markers (unless the beam-window mode is chosen)
    auto *clicked_level = (ref->kind == kLevelItem) ? fSuite->GetLevel(ref->id) : nullptr;
    if (clicked_level && clicked_level->energy > 0. && btn == kButton1 && fBranchLevel && fBranchLevel->GetSelected() > 0 &&
        fBranchLevel->GetSelected() != ref->id + 1)
    {
        fBranchLevel->Select(ref->id + 1, kFALSE);
        if (fMarkBranches->GetState() == kButtonDown) RedrawMarkers();
    }

    // flux items open their dialog (not modal: it returns at once, its OK applies the result later)
    if (btn == kButton1 && ref->kind == kFluxCalibrationItem)
    {
        EditFluxCalibration();
        return;
    }
    if (btn == kButton1 && ref->kind == kFluxCorrectionsItem)
    {
        EditFluxCorrections();
        return;
    }

    if (btn != kButton3) return;

    fMenuTarget = *ref;
    delete fContextMenu;
    fContextMenu = new TGPopupMenu(gClient->GetRoot());
    auto *m      = fContextMenu;

    switch (ref->kind)
    {
    case kSuiteItem:
        m->AddEntry("Settings...", kM_SuiteSettings);
        m->AddEntry("Add run...", kM_AddRun);
        m->AddEntry("Add detector...", kM_AddDetector);
        m->AddEntry("Add nucleus...", kM_NucleusAdd);
        m->AddEntry("Add level...", kM_AddLevel);
        m->AddEntry("Add target...", kM_TargetAdd);
        m->AddEntry("Flux calibration...", kM_FluxCalibration);
        m->AddSeparator();
        m->AddEntry("Close suite", kM_SuiteClose);
        break;
    case kRunsFolder: m->AddEntry("Add run...", kM_AddRun); break;
    case kFluxFolder:
    case kFluxCalibrationItem:
    case kFluxCorrectionsItem:
        m->AddEntry("Flux calibration...", kM_FluxCalibration);
        m->AddEntry(Form("Flux corrections (%s efficiency, absorbers)...", fSuite->fFluxCalibration.reference.c_str()),
                    kM_FluxCorrections);
        break;
    case kDetectorsFolder: m->AddEntry("Add detector...", kM_AddDetector); break;
    case kTargetsFolder: m->AddEntry("Add target...", kM_TargetAdd); break;
    case kTargetItem:
        m->AddEntry("Edit target...", kM_TargetEdit);
        m->AddEntry("Duplicate target...", kM_TargetCopy);
        m->AddEntry("Plot areal density posterior", kM_TargetPosterior);
        m->AddSeparator();
        m->AddEntry("Delete target", kM_TargetDelete);
        break;
    case kLevelsFolder: m->AddEntry("Add level...", kM_AddLevel); break;
    case kNucleiFolder:
        m->AddEntry("Add nucleus...", kM_NucleusAdd);
        m->AddEntry("Add level...", kM_AddLevel);
        break;
    case kNucleusItem:
        m->AddEntry(Form("Add level of %s...", ref->name.c_str()), kM_NucleusAddLevel);
        m->AddEntry("Edit nucleus...", kM_NucleusEdit);
        m->AddSeparator();
        m->AddEntry(Form("Delete %s and its level scheme", ref->name.c_str()), kM_NucleusDelete);
        break;
    case kKnownLinesFolder:
        m->AddEntry("Add background line...", kM_LineAdd);
        m->AddEntry("Add the common background lines", kM_LineCommon);
        break;
    case kKnownLineItem:
        m->AddEntry("Edit line...", kM_LineEdit);
        if (auto *k = fSuite->GetKnownLine(ref->id)) m->AddEntry(k->shown ? "Hide Line" : "Show Line", kM_LineToggle);
        m->AddSeparator();
        m->AddEntry("Delete line", kM_LineDelete);
        break;
    case kRunItem:
        m->AddEntry("Edit run...", kM_RunEdit);
        m->AddEntry("Beam flux...", kM_RunFlux);
        m->AddEntry("Plot flux", kM_RunFluxPlot);
        m->AddEntry("Overlay beam flux on the selected pad", kM_RunFluxOverlay);
        {
            auto *r = fSuite->GetRun(ref->id);
            if (r == nullptr || !r->flux.computed)
            {
                m->DisableEntry(kM_RunFluxPlot);
                m->DisableEntry(kM_RunFluxOverlay);
            }
        }
        m->AddEntry("Live time...", kM_RunLivetime);
        m->AddEntry("Detector sums...", kM_RunDetSums);
        m->AddSeparator();
        m->AddEntry("Delete run and its fits", kM_RunDelete);
        break;
    case kDetectorItem:
        m->AddEntry("Edit detector...", kM_DetEdit);
        m->AddEntry("Efficiency...", kM_DetEfficiency);
        m->AddSeparator();
        m->AddEntry("Delete detector", kM_DetDelete);
        break;
    case kLevelItem:
        m->AddEntry("Edit level...", kM_LevelEdit);
        m->AddEntry("Add transition from this level...", kM_LevelAddTransition);
        m->AddSeparator();
        m->AddEntry("Delete level", kM_LevelDelete);
        break;
    case kTransitionItem:
    {
        m->AddEntry("Edit transition...", kM_TrEdit);
        m->AddEntry("Energy: weighted mean of the fits", kM_TrAverage);
        auto *t = fSuite->GetTransition(ref->id);
        if (t && t->energy_mode == "average") m->CheckEntry(kM_TrAverage);
        m->AddSeparator();
        m->AddEntry("Delete transition", kM_TrDelete);
        break;
    }
    case kObservationItem:
    {
        auto *o = fSuite->GetObservation(ref->id);
        if (o == nullptr) return;
        auto *t = fSuite->GetTransition(o->transition_id);
        m->AddEntry("Show and refit", kM_ObsShow);
        m->AddEntry("Use this fit for the transition energy", kM_ObsUseEnergy);
        if (t == nullptr || !CXAnalysisSuite::HasEnergyShift(o->peak_type))
            m->DisableEntry(kM_ObsUseEnergy);
        else if (t->energy_mode == "observation" && t->energy_observation_id == o->id)
            m->CheckEntry(kM_ObsUseEnergy);
        m->AddEntry("Peak type and assignment...", kM_ObsAssign);
        m->AddEntry("Beam-excited (feeding) level...", kM_ObsFeeding);
        if (t == nullptr) m->DisableEntry(kM_ObsFeeding);
        m->AddEntry(o->excluded ? "Include in the mean" : "Exclude from the mean", kM_ObsExclude);
        m->AddEntry("Notes...", kM_ObsNotes);
        m->AddSeparator();
        m->AddEntry("Delete fit", kM_ObsDelete);
        break;
    }
    default: return;
    }

    m->Connect("Activated(Int_t)", "CXSuiteManager", this, "HandleContextMenu(Int_t)");
    m->PlaceMenu(x, y, kTRUE, kTRUE);
}

void CXSuiteManager::ItemDoubleClicked(TGListTreeItem *item, Int_t /*btn*/)
{
    if (item == nullptr || fSuite == nullptr) return;
    auto *ref = static_cast<TreeRef *>(item->GetUserData());
    if (ref && ref->kind == kObservationItem) ShowObservationFit(ref->id);
    if (ref && ref->kind == kTargetItem && EditTarget(ref->id)) Commit();
    if (ref && ref->kind == kRunItem && fMainWindow)
    {
        // the run's histogram file becomes the file of the file list
        auto *r = fSuite->GetRun(ref->id);
        if (r == nullptr) return;
        string file = !r->files.empty() ? r->files.front() : r->flux.run_file;
        if (file.empty())
            gbash_color->WarningMessage(Form("Run %s has no histogram file: set one with Edit run...", r->name.c_str()));
        else if (gSystem->AccessPathName(file.c_str()))
            gbash_color->ErrorMessage(Form("Run %s: file not found: %s", r->name.c_str(), file.c_str()));
        else
        {
            fMainWindow->OpenFile(file.c_str());
            // the histograms open in the tabs are replaced by this run's ones
            Int_t kept = 0, n = fMainWindow->ReplaceHistogramsFromFile(file.c_str(), &kept);
            if (n || kept)
                gbash_color->InfoMessage(Form("Run %s: %d histogram(s) in the tabs replaced by this run's%s", r->name.c_str(), n,
                                              kept ? Form(", %d kept (not in its file)", kept) : ""));
        }
    }
}

void CXSuiteManager::HandleContextMenu(Int_t id)
{
    if (fSuite == nullptr) return;
    TreeRef target = fMenuTarget;

    switch (id)
    {
    case kM_SuiteSettings: EditSettings(); return;
    case kM_SuiteClose: CloseSuite(); return;
    case kM_FluxCalibration: EditFluxCalibration(); return;
    case kM_FluxCorrections: EditFluxCorrections(); return;
    case kM_RunFlux: EditRunFlux(target.id); return;
    case kM_RunFluxPlot: PlotRunFlux(target.id); return;
    case kM_RunDetSums: CreateDetectorSums(target.id); return;
    case kM_RunLivetime: EditLivetime(target.id); return;
    case kM_RunFluxOverlay:
        if (fMainWindow) ToggleFluxOverlay(fMainWindow->GetSelectedPad(), nullptr, target.id);
        return;
    case kM_AddRun: AddRun(); return;
    case kM_TargetAdd: AddTarget(); return;
    case kM_TargetEdit:
        if (EditTarget(target.id)) Commit();
        return;
    case kM_TargetCopy:
        if (EditTarget(-1, target.id)) Commit();
        return;
    case kM_TargetPosterior:
        if (auto *t = fSuite->GetTarget(target.id)) CXTarget::DrawPosterior(*t);
        return;
    case kM_TargetDelete:
        if (auto *t = fSuite->GetTarget(target.id))
        {
            size_t n = fSuite->GetRunsOfTarget(t->id).size();
            if (Confirm("Delete target", Form("Delete the target %s?%s", t->name.c_str(),
                                              n ? Form("\n%zu run(s) use it and will have no target.", n) : "")))
            {
                fSuite->RemoveTarget(target.id);
                Commit();
            }
        }
        return;
    case kM_AddDetector: AddDetector(); return;
    case kM_AddLevel: AddLevel(); return;
    case kM_RunEdit:
        if (EditRun(target.id)) Commit();
        return;
    case kM_RunDelete:
    {
        auto *r = fSuite->GetRun(target.id);
        if (!r) return;
        int n = 0;
        for (auto &o : fSuite->fObservations)
            if (o.run_id == r->id) n++;
        if (Confirm("Delete run", Form("Delete the run %s and its %d fit(s)?", r->name.c_str(), n)))
        {
            if (auto it = fLivetimeDialogs.find(target.id); it != fLivetimeDialogs.end())
            {
                it->second->Detach();
                it->second->DeleteWindow();
                fLivetimeDialogs.erase(it);
            }
            fSuite->RemoveRun(target.id);
            Commit();
        }
        return;
    }
    case kM_DetEdit:
        if (EditDetector(target.name, kFALSE)) Commit();
        return;
    case kM_DetEfficiency: EditEfficiency(target.name); return;
    case kM_DetDelete:
    {
        for (auto &o : fSuite->fObservations)
            for (auto &d : o.detectors)
                if (TString(d.c_str()).EqualTo(target.name.c_str(), TString::kIgnoreCase))
                {
                    gbash_color->WarningMessage(Form("Detector %s is used by fit #%d: not deleted", target.name.c_str(), o.id));
                    return;
                }
        fSuite->RemoveDetector(target.name);
        Commit();
        return;
    }
    case kM_LevelEdit:
        if (EditLevel(target.id)) Commit();
        return;
    case kM_LevelAddTransition:
        if (NewTransitionDialog(0., {}, target.id) >= 0) Commit();
        return;
    case kM_LevelDelete:
    {
        auto *l = fSuite->GetLevel(target.id);
        if (!l) return;
        size_t ntr = fSuite->GetTransitionsFromLevel(l->id).size() + fSuite->GetTransitionsToLevel(l->id).size();
        if (Confirm("Delete level", Form("Delete the level %s and its %zu transition(s)?\nTheir fits become unassigned.",
                                         fSuite->LevelLabel(l->id).c_str(), ntr)))
        {
            fSuite->RemoveLevel(target.id);
            Commit();
        }
        return;
    }
    case kM_TrEdit:
        if (EditTransition(target.id)) Commit();
        return;
    case kM_TrAverage:
        if (auto *t = fSuite->GetTransition(target.id))
        {
            t->energy_mode           = "average";
            t->energy_observation_id = -1;
            Commit();
        }
        return;
    case kM_TrDelete:
        if (Confirm("Delete transition",
                    Form("Delete the transition %s?\nIts fits become unassigned.", fSuite->TransitionLabel(target.id).c_str())))
        {
            fSuite->RemoveTransition(target.id);
            Commit();
        }
        return;
    case kM_ObsShow: ShowObservationFit(target.id); return;
    case kM_ObsUseEnergy:
        if (auto *o = fSuite->GetObservation(target.id))
            if (auto *t = fSuite->GetTransition(o->transition_id))
            {
                t->energy_mode           = "observation";
                t->energy_observation_id = o->id;
                Commit();
            }
        return;
    case kM_ObsAssign:
        if (AssignObservation(target.id)) Commit();
        return;
    case kM_ObsFeeding:
        if (SetFeedingLevel(target.id)) Commit();
        return;
    case kM_ObsExclude:
        if (auto *o = fSuite->GetObservation(target.id))
        {
            o->excluded = !o->excluded;
            Commit();
        }
        return;
    case kM_ObsNotes:
        if (EditObservationNotes(target.id)) Commit();
        return;
    case kM_ObsDelete:
        if (Confirm("Delete fit", Form("Delete the fit #%d?", target.id)))
        {
            fSuite->RemoveObservation(target.id);
            Commit();
        }
        return;
    case kM_LineAdd: AddKnownLine(); return;
    case kM_LineCommon:
    {
        int n = fSuite->AddCommonBackgroundLines();
        gbash_color->InfoMessage(Form("%d background line(s) added", n));
        if (n) Commit();
        return;
    }
    case kM_LineEdit:
        if (EditKnownLine(target.id)) Commit();
        return;
    case kM_LineToggle:
        if (auto *k = fSuite->GetKnownLine(target.id))
        {
            k->shown = !k->shown;
            Commit();
        }
        return;
    case kM_NucleusAdd: AddNucleus(); return;
    case kM_NucleusAddLevel: AddLevelTo(target.name); return;
    case kM_NucleusEdit:
        if (EditNucleus(target.name)) Commit();
        return;
    case kM_NucleusDelete:
        if (fSuite->GetNucleus(target.name))
        {
            if (fSuite->fNuclei.size() == 1)
            {
                gbash_color->WarningMessage("The last nucleus of the suite cannot be deleted");
                return;
            }
            vector<int> lv = fSuite->GetLevelsOfNucleus(target.name);
            size_t nobs = 0;
            for (auto &o : fSuite->fObservations)
                if (o.transition_id >= 0 && fSuite->TransitionNucleus(o.transition_id) == target.name) nobs++;
            if (Confirm("Delete nucleus", Form("Delete the nucleus %s, its %zu level(s) and their transitions?\n%zu fit(s) become unassigned.",
                                               target.name.c_str(), lv.size(), nobs)))
            {
                fSuite->RemoveNucleus(target.name);
                fENSDFCache.erase(target.name);
                UpdateLabels();
                Commit();
            }
        }
        return;
    case kM_LineDelete:
        if (auto *k = fSuite->GetKnownLine(target.id))
            if (Confirm("Delete line", Form("Delete the line %s?\nIts %zu fit(s) become unassigned.",
                                                  fSuite->KnownLineLabel(k->id).c_str(), fSuite->GetObservationsOfKnownLine(k->id).size())))
            {
                fSuite->RemoveKnownLine(target.id);
                Commit();
            }
        return;
    default: return;
    }
}

// ====================================================================== add buttons

void CXSuiteManager::AddRun()
{
    if (fSuite == nullptr)
    {
        gbash_color->WarningMessage("No analysis suite open");
        return;
    }
    int id = fSuite->AddRun("", 0.).id;
    if (!EditRun(id))
    {
        fSuite->RemoveRun(id);
        return;
    }
    Commit();
}

void CXSuiteManager::AddDetector()
{
    if (fSuite == nullptr)
    {
        gbash_color->WarningMessage("No analysis suite open");
        return;
    }
    if (EditDetector("", kTRUE)) Commit();
}

void CXSuiteManager::AddTarget()
{
    if (fSuite == nullptr)
    {
        gbash_color->WarningMessage("No analysis suite open");
        return;
    }
    if (EditTarget(-1)) Commit();
}

Bool_t CXSuiteManager::EditTarget(int target_id, int copy_from)
{
    CXSuiteTarget t;
    if (auto *old = fSuite->GetTarget(target_id))
        t = *old;
    else if (auto *src = fSuite->GetTarget(copy_from))
    {
        t      = *src;
        t.name = src->name + " (copy)";
    } else
    {
        target_id = -1;
        // the first nucleus of the suite as the isotope of interest
        if (!fSuite->fNuclei.empty()) t.isotope = fSuite->fNuclei.front().name;
    }
    vector<string> taken;
    for (auto &o : fSuite->fTargets)
        if (o.id != target_id) taken.push_back(o.name);
    Bool_t ok = kFALSE;
    new CXTargetDialog(DialogParent(), &t, taken, &ok);
    if (!ok) return kFALSE;
    int id = -1;
    if (auto *old = fSuite->GetTarget(target_id))
    {
        t.id = old->id;
        *old = t;
        id   = t.id;
    } else
        id = fSuite->AddTarget(t).id;
    OfferTargetNuclei(id);
    return kTRUE;
}

void CXSuiteManager::OfferTargetNuclei(int target_id)
{
    auto *t = fSuite->GetTarget(target_id);
    if (t == nullptr) return;
    if (fMainWindow) fMainWindow->pause_db_loading(true);
    vector<pair<string, double>> isotopes = CXAnalysisSuite::TargetIsotopes(*t, 1.);
    if (fMainWindow) fMainWindow->pause_db_loading(false);
    vector<pair<string, double>> missing;
    for (auto &iso : isotopes)
        if (fSuite->GetNucleus(iso.first) == nullptr) missing.push_back(iso);
    if (missing.empty()) return;

    vector<TString> answers(missing.size(), "yes");
    auto *diag = new CXDialogBox(DialogParent(), "Nuclei of the target");
    for (size_t i = 0; i < missing.size(); i++)
        diag->AddCombo(Form("Add the nucleus %s (%.3g %% of its element in the target)?", missing[i].first.c_str(), missing[i].second), answers[i],
                       {"yes", "no"});
    Bool_t ok = kFALSE;
    diag->Popup(&ok);
    if (!ok) return;
    for (size_t i = 0; i < missing.size(); i++)
        if (answers[i] == "yes") AddNucleusNamed(missing[i].first);
    UpdateLabels();
    FillCoverageNuclei();
}

string CXSuiteManager::AddNucleusNamed(const string &name_in)
{
    string name = CXAnalysisSuite::NormalizeNucleus(name_in);
    if (name.empty() || fSuite->GetNucleus(name)) return "";
    bool from_db = false;
    if (fMainWindow) fMainWindow->pause_db_loading(true);
    double M = CXAnalysisSuite::NuclearMassFromSymbol(name, from_db);
    if (fMainWindow) fMainWindow->pause_db_loading(false);
    string gs_jpi;
    for (auto &e : ENSDFLevels(name))
        if (e.energy == 0.) gs_jpi = e.jpi;
    auto &n = fSuite->AddNucleus(name, M, gs_jpi);
    for (int lid : fSuite->GetLevelsOfNucleus(n.name))
        if (auto *l = fSuite->GetLevel(lid); l->energy == 0. && !gs_jpi.empty()) l->ensdf_energy = 0.;
    gbash_color->InfoMessage(Form("Nucleus %s added: M = %.7f u%s, ground state %s", n.name.c_str(), CXAnalysisSuite::MassToU(M),
                                  from_db ? "" : " (A x u: not in the tkn database)", gs_jpi.empty() ? "(J^pi unknown)" : gs_jpi.c_str()));
    return n.name;
}

void CXSuiteManager::AddNucleus()
{
    if (fSuite == nullptr)
    {
        gbash_color->WarningMessage("No analysis suite open");
        return;
    }
    TString name = "";
    auto *diag   = new CXDialogBox(DialogParent(), "Add nucleus");
    diag->Add("Nucleus (ex: 16O)", name);
    Bool_t ok = kFALSE;
    diag->Popup(&ok);
    if (!ok) return;
    string n = CXAnalysisSuite::NormalizeNucleus(name.Strip(TString::kBoth).Data());
    if (n.empty())
    {
        gbash_color->ErrorMessage(Form("Nucleus '%s' not understood: give it as 16O", name.Data()));
        return;
    }
    if (fSuite->GetNucleus(n))
    {
        gbash_color->WarningMessage(Form("%s is already a nucleus of the suite", n.c_str()));
        return;
    }
    AddNucleusNamed(n);
    UpdateLabels();
    FillCoverageNuclei();
    Commit();
}

Bool_t CXSuiteManager::EditNucleus(const string &name)
{
    auto *n = fSuite->GetNucleus(name);
    if (n == nullptr) return kFALSE;
    TString mass  = Form("%.7f", CXAnalysisSuite::MassToU(n->mass));
    TString notes = n->notes;
    auto *diag    = new CXDialogBox(DialogParent(), Form("Nucleus %s", n->name.c_str()));
    diag->Add("Nuclear mass M (u)", mass);
    diag->Add("Notes", notes);
    Bool_t ok = kFALSE;
    diag->Popup(&ok);
    if (!ok) return kFALSE;
    double M = 0.;
    if (!ParseDouble(mass, M) || M <= 0.)
    {
        gbash_color->ErrorMessage("Invalid nuclear mass, nothing changed");
        return kFALSE;
    }
    n = fSuite->GetNucleus(name);
    if (fabs(CXAnalysisSuite::MassToU(n->mass) - M) > 5e-8) n->mass = CXAnalysisSuite::MassFromU(M);
    n->notes = notes.Data();
    return kTRUE;
}

void CXSuiteManager::AddLevel()
{
    if (fSuite == nullptr)
    {
        gbash_color->WarningMessage("No analysis suite open");
        return;
    }
    // a nucleus (or one of its items) selected in the tree: its levels only
    string nucleus;
    if (fSelected.kind == kNucleusItem) nucleus = fSelected.name;
    else if (fSelected.kind == kLevelItem) nucleus = fSuite->LevelNucleus(fSelected.id);
    else if (fSelected.kind == kTransitionItem) nucleus = fSuite->TransitionNucleus(fSelected.id);
    AddLevelTo(nucleus);
}

void CXSuiteManager::AddLevelTo(const string &only_nucleus)
{
    if (fSuite == nullptr || fSuite->fNuclei.empty()) return;
    vector<string> nuclei;
    for (auto &n : fSuite->fNuclei)
        if (only_nucleus.empty() || n.name == only_nucleus) nuclei.push_back(n.name);
    if (nuclei.empty()) nuclei.push_back(fSuite->fNuclei.front().name);

    const TString none = "<none: energy given below>";
    vector<TString> choices = {none};
    map<TString, pair<string, size_t>> ensdf_ids;
    for (auto &nuc : nuclei)
    {
        const auto &ensdf = ENSDFLevels(nuc);
        if (ensdf.empty()) gbash_color->WarningMessage(Form("No ENSDF level found for '%s'", nuc.c_str()));
        for (size_t i = 0; i < ensdf.size(); i++)
        {
            if (IsENSDFLinked(nuc, ensdf[i])) continue;
            TString lab = Form("%s: %s", nuc.c_str(), ENSDFLabel(ensdf[i]).Data());
            choices.push_back(lab);
            ensdf_ids[lab] = {nuc, i};
        }
    }
    vector<TString> nuc_choices;
    for (auto &n : nuclei) nuc_choices.push_back(n.c_str());
    TString sel = none, energy = "", jpi = "", nuc_sel = nuc_choices.front();

    auto *diag = new CXDialogBox(DialogParent(), nuclei.size() == 1 ? Form("Add level of %s", nuclei[0].c_str()) : "Add level");
    if (choices.size() > 1) diag->AddCombo("ENSDF adopted level", sel, choices);
    if (nuclei.size() > 1) diag->AddCombo("Nucleus, when no ENSDF level is selected", nuc_sel, nuc_choices);
    diag->Add("Energy (keV), when no ENSDF level is selected", energy);
    diag->Add("Spin-parity (ex: 1-, (2+)), empty: from ENSDF", jpi);
    Bool_t ok = kFALSE;
    diag->Popup(&ok);
    if (!ok) return;

    jpi = jpi.Strip(TString::kBoth);
    if (sel != none && ensdf_ids.count(sel))
    {
        auto &id = ensdf_ids[sel];
        AddENSDFLevel(id.first, ENSDFLevels(id.first)[id.second], jpi.Data());
        Commit();
        return;
    }
    double e = 0.;
    if (!ParseDouble(energy, e) || e < 0.)
    {
        gbash_color->ErrorMessage("Invalid level energy");
        return;
    }
    fSuite->AddLevel(nuc_sel.Data(), e, jpi.Data());
    Commit();
}

// ====================================================================== ENSDF

const vector<CXENSDFLevel> &CXSuiteManager::ENSDFLevels(const string &nucleus)
{
    auto it = fENSDFCache.find(nucleus);
    if (it != fENSDFCache.end()) return it->second;

    // the database is loaded by a background thread: pause it while reading the level scheme
    bool paused = (fMainWindow && !fMainWindow->is_db_loaded());
    if (paused)
    {
        fMainWindow->pause_db_loading(true);
        gSystem->Sleep(100);
    }
    auto &levels = fENSDFCache[nucleus];
    levels       = CXAnalysisSuite::GetENSDFLevels(nucleus);
    if (paused) fMainWindow->pause_db_loading(false);
    return levels;
}

bool CXSuiteManager::IsENSDFLinked(const string &nucleus, const CXENSDFLevel &e, int except_level)
{
    for (int lid : fSuite->GetLevelsOfNucleus(nucleus))
    {
        auto *l = fSuite->GetLevel(lid);
        if (l->id == except_level) continue;
        if (l->ensdf_energy >= 0. && fabs(l->ensdf_energy - e.energy) < 1e-4) return true;
        if (e.energy == 0. && l->energy == 0.) return true; // ground state
    }
    return false;
}

TString CXSuiteManager::ENSDFLabel(const CXENSDFLevel &e)
{
    TString val = e.energy_err > 0. ? FormatValue(e.energy, e.energy_err) : TString::Format("%g", e.energy);
    TString lab = "ENSDF " + val + " keV";
    if (!e.jpi.empty()) lab += Form(" %s", e.jpi.c_str());
    if (e.uncertain) lab += " (uncertain)";
    return lab;
}

int CXSuiteManager::AddENSDFLevel(const string &nucleus, const CXENSDFLevel &e, const string &jpi)
{
    auto &l            = fSuite->AddLevel(nucleus, e.energy, jpi.empty() ? e.jpi : jpi);
    l.energy_err       = e.energy_err;
    l.tentative        = e.uncertain;
    l.ensdf_energy     = e.energy;
    l.ensdf_energy_err = e.energy_err;
    return l.id;
}

// ====================================================================== edit dialogs

Bool_t CXSuiteManager::EditRun(int run_id)
{
    auto *r = fSuite->GetRun(run_id);
    if (r == nullptr) return kFALSE;
    TString name   = r->name;
    TString energy = Form("%g", r->beam_energy);
    TString fwhm   = Form("%g", r->beam_fwhm);
    TString notes  = r->notes;
    // histogram file of the run: its first file; a new run proposes the file open in the file list
    TString file = !r->files.empty() ? TString(r->files.front().c_str())
                                     : (fMainWindow ? fMainWindow->GetCurrentFileName() : TString());

    auto *diag = new CXDialogBox(DialogParent(), "Run");
    diag->Add("Name", name);
    diag->Add("Beam energy (keV)", energy);
    diag->Add("Beam FWHM (keV, 0 = unknown)", fwhm);
    diag->AddFile("Histogram file of the run (ROOT)", file, {"ROOT files", "*.root"});
    const TString kNoTarget = "<none>";
    vector<TString> targets = {kNoTarget};
    for (auto &t : fSuite->fTargets) targets.push_back(t.name.c_str());
    TString target = fSuite->GetTarget(r->target_id) ? TString(fSuite->GetTarget(r->target_id)->name.c_str()) : kNoTarget;
    bool is_new = r->name.empty() && r->beam_energy == 0.; // AddRun() creates an empty run, then edits it
    if (is_new && fSuite->fTargets.size() == 1) target = targets[1]; // a new run: the only target
    diag->AddCombo("Target", target, targets);
    diag->Add("Notes", notes);
    Bool_t ok = kFALSE;
    diag->Popup(&ok);
    if (!ok) return kFALSE;

    double e = 0., w = 0.;
    if (!ParseDouble(energy, e) || !ParseDouble(fwhm, w))
    {
        gbash_color->ErrorMessage("Invalid beam energy or FWHM");
        return kFALSE;
    }
    file = file.Strip(TString::kBoth);
    if (!file.IsNull())
    {
        if (!file.BeginsWith("/")) file = Form("%s/%s", gSystem->WorkingDirectory(), file.Data());
        if (gSystem->AccessPathName(file))
        {
            gbash_color->ErrorMessage(Form("File not found: %s", file.Data()));
            return kFALSE;
        }
    }
    name = name.Strip(TString::kBoth);
    if (name.IsNull()) name = Form("%.2f MeV", e / 1000.);
    r = fSuite->GetRun(run_id);
    if (!file.IsNull())
    {
        // the chosen file becomes the first file of the run
        auto it = find(r->files.begin(), r->files.end(), file.Data());
        if (it != r->files.end()) r->files.erase(it);
        r->files.insert(r->files.begin(), file.Data());
    }
    auto *tg       = fSuite->GetTargetByName(target.Data());
    r->target_id   = tg ? tg->id : -1;
    r->name        = name.Data();
    r->beam_energy = e;
    fSuite->FillRunTime(r->id); // a new file: its run_info gives the run time
    r->beam_fwhm   = w;
    r->notes       = notes.Data();
    sort(fSuite->fRuns.begin(), fSuite->fRuns.end(),
         [](const CXSuiteRun &a, const CXSuiteRun &b) { return a.beam_energy < b.beam_energy; });
    return kTRUE;
}

Bool_t CXSuiteManager::EditDetector(const string &name_in, Bool_t is_new)
{
    CXSuiteDetector det;
    det.name = name_in;
    if (!is_new)
    {
        auto *d = fSuite->GetDetector(name_in);
        if (d == nullptr) return kFALSE;
        det = *d;
    }
    TString name     = det.name;
    TString theta    = Form("%g", det.theta);
    TString phi      = Form("%g", det.phi);
    TString distance = Form("%g", det.distance);
    TString ref_rate = Form("%g", det.livetime_ref_rate);
    TString ref_err  = Form("%g", det.livetime_ref_rate_err);
    TString notes    = det.notes;

    auto *diag = new CXDialogBox(DialogParent(), is_new ? Form("New detector %s", name_in.c_str()) : "Detector");
    diag->Add("Name", name);
    diag->Add("Theta: polar angle to the beam axis +z (deg)", theta);
    diag->Add("Phi: azimuth from +x (deg)", phi);
    diag->Add("Distance to the target (cm, 0 = unknown)", distance);
    diag->Add(Form("Live time: %.2f keV rate in the background runs (counts/s, 0 = not set)", fSuite->fSettings.livetime_line), ref_rate);
    diag->Add("Live time: error of that rate (counts/s)", ref_err);
    diag->Add("Notes", notes);
    Bool_t ok = kFALSE;
    diag->Popup(&ok);
    if (!ok) return kFALSE;

    double th = 0., ph = 0., dist = 0., rate = 0., rate_err = 0.;
    if (!ParseDouble(ref_rate, rate) || !ParseDouble(ref_err, rate_err) || rate < 0. || rate_err < 0.)
    {
        gbash_color->ErrorMessage("Invalid reference rate: it must be >= 0 (0: not set)");
        return kFALSE;
    }
    name = name.Strip(TString::kBoth);
    name.ToUpper();
    if (name.IsNull() || name.Contains("+") || !ParseDouble(theta, th) || !ParseDouble(phi, ph) || !ParseDouble(distance, dist))
    {
        gbash_color->ErrorMessage("Invalid detector name or position");
        return kFALSE;
    }
    if (th < 0. || th > 180.)
    {
        gbash_color->ErrorMessage("Theta must be in [0, 180] deg");
        return kFALSE;
    }

    TString old = det.name;
    old.ToUpper();
    if ((is_new || name != old) && fSuite->GetDetector(name.Data()))
    {
        gbash_color->ErrorMessage(Form("Detector %s already defined", name.Data()));
        return kFALSE;
    }
    if (!is_new && name != old)
    {
        // renamed: update the fits that use it
        for (auto &o : fSuite->fObservations)
            for (auto &d : o.detectors)
                if (TString(d.c_str()).EqualTo(old, TString::kIgnoreCase)) d = name.Data();
        // ... and the live times entered for it
        for (auto &r : fSuite->fRuns)
        {
            map<string, pair<double, double>> moved;
            for (auto &[k, v] : r.livetime_override) moved[TString(k.c_str()).EqualTo(old, TString::kIgnoreCase) ? name.Data() : k] = v;
            r.livetime_override = moved;
        }
        fSuite->RemoveDetector(old.Data());
    }
    auto &d                 = fSuite->AddDetector(name.Data(), th, ph);
    d.distance              = dist;
    d.notes                 = notes.Data();
    d.efficiency            = det.efficiency; // kept when the detector is renamed
    d.livetime_ref_rate     = rate;
    d.livetime_ref_rate_err = rate_err;
    return kTRUE;
}

Bool_t CXSuiteManager::EditLevel(int level_id)
{
    auto *l = fSuite->GetLevel(level_id);
    if (l == nullptr) return kFALSE;

    TString energy    = Form("%.4f", l->energy);
    TString err       = Form("%g", l->energy_err);
    TString jpi       = l->jpi;
    TString tentative = l->tentative ? "yes" : "no";
    TString notes     = l->notes;

    vector<TString> sources = {"manual"};
    map<TString, int> source_ids;
    TString source = "manual";
    for (int tid : fSuite->GetTransitionsFromLevel(level_id))
    {
        TString lab = Form("transition to %s [#%d]", fSuite->LevelLabel(fSuite->GetTransition(tid)->to_level).c_str(), tid);
        sources.push_back(lab);
        source_ids[lab] = tid;
        if (l->energy_mode == "transition" && l->energy_transition_id == tid) source = lab;
    }

    auto *diag = new CXDialogBox(DialogParent(), Form("Level %s", fSuite->LevelLabel(level_id, true).c_str()));
    const TString no_ensdf = "none";
    vector<TString> ensdf_choices = {no_ensdf};
    map<TString, size_t> ensdf_ids;
    TString ensdf_sel = no_ensdf;
    const string nucleus = l->nucleus;
    const auto &ensdf    = ENSDFLevels(nucleus);
    for (size_t i = 0; i < ensdf.size(); i++)
    {
        if (IsENSDFLinked(nucleus, ensdf[i], level_id)) continue;
        TString lab = ENSDFLabel(ensdf[i]);
        ensdf_choices.push_back(lab);
        ensdf_ids[lab] = i;
        if (l->ensdf_energy >= 0. && fabs(l->ensdf_energy - ensdf[i].energy) < 1e-4) ensdf_sel = lab;
    }
    if (l->ensdf_energy >= 0. && ensdf_sel == no_ensdf)
    {
        // linked to a level that is not in the database anymore: keep it
        TString lab = Form("ENSDF %s keV (stored)", FormatValue(l->ensdf_energy, l->ensdf_energy_err).Data());
        ensdf_choices.push_back(lab);
        ensdf_sel = lab;
    }
    TString ensdf_ini = ensdf_sel;

    diag->AddCombo("Energy from", source, sources);
    if (ensdf_choices.size() > 1) diag->AddCombo("ENSDF reference level", ensdf_sel, ensdf_choices);
    diag->Add("Energy (keV, used when manual)", energy);
    diag->Add("Energy uncertainty (keV, used when manual)", err);
    diag->Add("Spin-parity (ex: 1-, (2+))", jpi);
    diag->AddCombo("Tentative level", tentative, {"no", "yes"});
    diag->Add("Notes", notes);
    Bool_t ok = kFALSE;
    diag->Popup(&ok);
    if (!ok) return kFALSE;

    double e = l->energy, de = l->energy_err;
    if (source == "manual" && (!ParseDouble(energy, e) || !ParseDouble(err, de) || e < 0.))
    {
        gbash_color->ErrorMessage("Invalid level energy");
        return kFALSE;
    }
    l = fSuite->GetLevel(level_id);
    if (source == "manual")
    {
        l->energy_mode          = "manual";
        l->energy_transition_id = -1;
        l->energy               = e;
        l->energy_err           = de;
    } else
    {
        l->energy_mode          = "transition";
        l->energy_transition_id = source_ids[source];
    }
    l->jpi       = jpi.Strip(TString::kBoth).Data();
    l->tentative = (tentative == "yes");
    l->notes     = notes.Data();
    if (ensdf_sel != ensdf_ini)
    {
        if (ensdf_ids.count(ensdf_sel))
        {
            auto &e             = ensdf[ensdf_ids[ensdf_sel]];
            l->ensdf_energy     = e.energy;
            l->ensdf_energy_err = e.energy_err;
            if (l->jpi.empty()) l->jpi = e.jpi;
        } else if (ensdf_sel == no_ensdf)
        {
            l->ensdf_energy     = -1.;
            l->ensdf_energy_err = 0.;
        }
    }
    return kTRUE;
}

Bool_t CXSuiteManager::EditTransition(int transition_id)
{
    auto *t = fSuite->GetTransition(transition_id);
    if (t == nullptr) return kFALSE;

    const TString average = "weighted mean of the fits";
    vector<TString> sources = {average};
    map<TString, int> source_ids;
    TString source = average;
    for (int oid : fSuite->GetObservationsOfTransition(transition_id))
    {
        auto *o     = fSuite->GetObservation(oid);
        TString lab = Form("fit #%d: %s %s Eg %s", oid, fSuite->RunLabel(o->run_id).c_str(),
                           CXAnalysisSuite::GroupName(o->detectors).c_str(), FormatValue(o->peak.centroid, o->peak.centroid_err).Data());
        sources.push_back(lab);
        source_ids[lab] = oid;
        if (t->energy_mode == "observation" && t->energy_observation_id == oid) source = lab;
    }
    TString mult  = t->multipolarity;
    TString notes = t->notes;

    auto *diag = new CXDialogBox(DialogParent(), Form("Transition %s", fSuite->TransitionLabel(transition_id).c_str()));
    diag->AddCombo("Energy from", source, sources);
    diag->Add("Multipolarity", mult);
    diag->Add("Notes", notes);
    Bool_t ok = kFALSE;
    diag->Popup(&ok);
    if (!ok) return kFALSE;

    t = fSuite->GetTransition(transition_id);
    if (source == average)
    {
        t->energy_mode           = "average";
        t->energy_observation_id = -1;
    } else
    {
        t->energy_mode           = "observation";
        t->energy_observation_id = source_ids[source];
    }
    t->multipolarity = mult.Strip(TString::kBoth).Data();
    t->notes         = notes.Data();
    return kTRUE;
}

CXBeamProfile CXSuiteManager::BeamProfileOf(int run_id, double beam)
{
    if (fSuite->GetRun(run_id) == nullptr) return fSuite->MakeBeamProfile(beam);
    const CXBeamProfile &p = fSuite->GetBeamProfile(run_id);
    if (!p.warning.empty() && fProfileWarnings.insert(Form("%d:%s", run_id, p.warning.c_str())).second)
        gbash_color->WarningMessage(Form("Run %s: beam shape not usable (%s): levels excited by the beam from a %s",
                                         fSuite->RunLabel(run_id).c_str(), p.warning.c_str(), p.source.c_str()));
    return p;
}

vector<CXSuiteManager::Suggestion> CXSuiteManager::SuggestTargets(double e, const vector<string> &dets, const CXBeamProfile *profile,
                                                                  int run_id)
{
    // run_id >= 0: only the transitions of the nuclei of its target (background lines: in every run)
    vector<Suggestion> v;
    const auto &types = CXAnalysisSuite::PeakTypes();
    // full-energy, single- and double-escape peaks: keep the type that matches best
    // escapes only for identified transitions (full-energy fit saved); known lines are a complete list, with their
    // seen escape peaks as lines of their own
    auto best = [&](int choice, double eg, bool escapes) {
        Suggestion sg{choice, 0, 1e30, true};
        for (int t = 0; t < (escapes ? 3 : 1); t++)
        {
            double d = e - (eg - CXAnalysisSuite::EscapeEnergy(types[t]));
            if (fabs(d) < fabs(sg.diff)) sg.type = t, sg.diff = d;
        }
        v.push_back(sg);
    };
    const bool known = profile && profile->known;
    const set<int> populated = known ? fSuite->PopulatedLevels(*profile, fSuite->NucleiInRun(run_id)) : set<int>();
    for (auto &t : fSuite->fTransitions)
    {
        if (!fSuite->RunHoldsNucleus(run_id, fSuite->TransitionNucleus(t.id))) continue;
        // a transition from a level above the top of the beam cannot be in this run
        auto *li = fSuite->GetLevel(t.from_level);
        if (known && li && li->energy > profile->top) continue;
        double eg = 0.;
        if (!fSuite->GetExpectedGammaEnergy(t, dets, eg)) continue;
        best(t.id, eg, fSuite->IsIdentified(t.id));
        v.back().populated = !known || populated.count(t.from_level) > 0;
    }
    for (auto &k : fSuite->fKnownLines)
        best(CXSuiteSaveDialog::LineChoice(k.id), k.energy, false);
    // populated first (the first one within the tolerance is preselected), then by distance
    sort(v.begin(), v.end(), [](const Suggestion &a, const Suggestion &b) {
        if (a.populated != b.populated) return a.populated;
        return fabs(a.diff) < fabs(b.diff);
    });
    return v;
}

TString CXSuiteManager::SuggestionLabel(const Suggestion &sg)
{
    string tag    = CXAnalysisSuite::PeakTypeTag(CXAnalysisSuite::PeakTypes()[sg.type]);
    TString target = CXSuiteSaveDialog::IsLineChoice(sg.choice)
                         ? TString(Form("line %s", fSuite->KnownLineLabel(CXSuiteSaveDialog::LineFromChoice(sg.choice)).c_str()))
                         : TString(fSuite->TransitionLabel(sg.choice).c_str());
    return Form("%s  (%s%+.2f keV)%s", target.Data(), tag.empty() ? "" : (tag + ": ").c_str(), sg.diff,
                sg.populated ? "" : "  [level not populated in this run]");
}

Int_t CXSuiteManager::AskDuplicates(const vector<int> &duplicates, const TString &what, const TString &yes_text)
{
    if (duplicates.empty()) return kMBNo;
    TString ids;
    for (int d : duplicates) ids += Form(" #%d", d);
    Int_t ret = 0;
    new TGMsgBox(gClient->GetRoot(), DialogParent(), "Fit already saved",
                 Form("%s already has %zu fit(s) (%s ).\n\nYes: %s      No: keep both      Cancel: skip", what.Data(),
                      duplicates.size(), ids.Data(), yes_text.Data()),
                 kMBIconQuestion, kMBYes | kMBNo | kMBCancel, &ret);
    return (ret == kMBYes || ret == kMBNo) ? ret : kMBCancel;
}

void CXSuiteManager::AddKnownLine()
{
    if (fSuite == nullptr)
    {
        gbash_color->WarningMessage("No analysis suite open");
        return;
    }
    if (NewKnownLineDialog(0.) >= 0) Commit();
}

int CXSuiteManager::NewKnownLineDialog(double e)
{
    int id = fSuite->AddKnownLine("", e).id;
    if (!EditKnownLine(id))
    {
        fSuite->RemoveKnownLine(id);
        return -1;
    }
    return id;
}

Bool_t CXSuiteManager::EditKnownLine(int line_id)
{
    auto *k = fSuite->GetKnownLine(line_id);
    if (k == nullptr) return kFALSE;
    TString name   = k->name;
    TString energy = Form("%g", k->energy);
    TString err    = Form("%g", k->energy_err);
    TString kind   = k->kind;
    TString notes  = k->notes;
    TString shown  = k->shown ? "yes" : "no";

    vector<TString> kinds = {"background", "calibration", "other"};
    if (find(kinds.begin(), kinds.end(), kind) == kinds.end()) kinds.push_back(kind); // "contaminant" of an older suite
    auto *diag = new CXDialogBox(DialogParent(), k->name.empty() ? "New background line" : Form("Line %s", k->name.c_str()));
    diag->Add("Name (ex: 40K, 60Co)", name);
    diag->Add("Energy (keV, at rest)", energy);
    diag->Add("Energy uncertainty (keV)", err);
    diag->AddCombo("Kind", kind, kinds);
    diag->AddCombo("Shown as a spectrum marker", shown, {"yes", "no"});
    diag->Add("Notes", notes);
    Bool_t ok = kFALSE;
    diag->Popup(&ok);
    if (!ok) return kFALSE;

    double e = 0., de = 0.;
    name = name.Strip(TString::kBoth);
    if (name.IsNull() || !ParseDouble(energy, e) || e <= 0. || !ParseDouble(err, de) || de < 0.)
    {
        gbash_color->ErrorMessage("Invalid name or energy of the line");
        return kFALSE;
    }
    k             = fSuite->GetKnownLine(line_id);
    k->name       = name.Data();
    k->energy     = e;
    k->energy_err = de;
    k->kind       = kind.Data();
    k->notes      = notes.Data();
    k->shown      = (shown != "no");
    return kTRUE;
}

int CXSuiteManager::NewTransitionDialog(double eg, const vector<string> &dets, int initial_level, double final_energy, double emax,
                                        int run_id)
{
    // nuclei offered: of the run (all when unknown), only that of the given initial level
    vector<string> nuclei;
    if (fSuite->GetLevel(initial_level))
        nuclei.push_back(fSuite->LevelNucleus(initial_level));
    else
        nuclei = fSuite->NucleiInRun(run_id);
    if (nuclei.empty())
    {
        gbash_color->WarningMessage("No nucleus of the suite is in the target of this run: add it with + Nucleus");
        return -1;
    }

    bool ok_cos = false;
    double cost = fSuite->GetCosTheta(dets, &ok_cos);
    if (!ok_cos) cost = 0.;
    // initial-level energy deduced from the peak for a given final level of a nucleus
    auto initial_energy = [&](const string &nuc, double ef) {
        double M = fSuite->NucleusMass(nuc);
        return (fSuite->fSettings.apply_recoil && M > 0.) ? CXNRF::InitialLevelEnergy(eg, ef, cost, M) : ef + eg;
    };

    // a choice: new level from the peak (level < 0, ensdf < 0), a suite level, or an ENSDF level of a nucleus
    struct Choice
    {
        string nucleus;
        int level   = -1;
        int ensdf   = -1;
        bool is_new = false;
    };
    map<TString, Choice> choices;
    vector<TString> finals, initials;
    TString final_sel, initial_sel;
    if (eg > 0.)
        for (auto &nuc : nuclei)
        {
            TString lab = Form("%s: %s", nuc.c_str(), kNewLevelChoice);
            initials.push_back(lab);
            choices[lab] = {nuc, -1, -1, true};
            if (initial_sel.IsNull()) initial_sel = lab;
        }
    for (auto &nuc : nuclei)
        for (int lid : SortedLevels(nuc))
        {
            auto *l     = fSuite->GetLevel(lid);
            TString lab = Form("%s: %s keV %s [#%d]", nuc.c_str(), FormatValue(l->energy, l->energy_err).Data(), l->jpi.c_str(), lid);
            finals.push_back(lab);
            initials.push_back(lab);
            choices[lab] = {nuc, lid, -1, false};
            if (final_sel.IsNull()) final_sel = lab; // ground state of the first nucleus
            if (lid == initial_level) initial_sel = lab;
        }
    if (finals.empty()) return -1;
    if (initial_sel.IsNull()) initial_sel = initials.back();

    // ENSDF levels: as final levels, and as initial levels sorted by how well the peak connects them to a suite level
    struct Candidate
    {
        double mismatch;
        string nucleus;
        size_t index;
        int to;
    };
    vector<Candidate> candidates;
    for (auto &nuc : nuclei)
    {
        const auto &ensdf = ENSDFLevels(nuc);
        vector<int> levels = SortedLevels(nuc);
        for (size_t i = 0; i < ensdf.size(); i++)
        {
            if (IsENSDFLinked(nuc, ensdf[i])) continue;
            TString lab = Form("%s: %s", nuc.c_str(), ENSDFLabel(ensdf[i]).Data());
            finals.push_back(lab);
            choices[lab] = {nuc, -1, (int)i, false};
            if (eg <= 0.) continue;
            if (emax >= 0. && ensdf[i].energy > emax) continue; // above the top of the beam: never suggested
            double best = 1e30;
            int to      = -1;
            for (int lid : levels)
            {
                double ef = fSuite->GetLevel(lid)->energy;
                if (ef >= ensdf[i].energy) continue;
                double d = ensdf[i].energy - initial_energy(nuc, ef);
                if (fabs(d) < fabs(best)) best = d, to = lid;
            }
            if (to >= 0) candidates.push_back({best, nuc, i, to});
        }
    }
    sort(candidates.begin(), candidates.end(), [](const Candidate &a, const Candidate &b) { return fabs(a.mismatch) < fabs(b.mismatch); });
    map<TString, int> candidate_to; // initial ENSDF label -> final suite level of the best match
    for (auto &c : candidates)
    {
        TString lab = Form("%s: %s  (%+.2f keV to %s)", c.nucleus.c_str(), ENSDFLabel(ENSDFLevels(c.nucleus)[c.index]).Data(), c.mismatch,
                           fSuite->LevelLabel(c.to, true).c_str());
        initials.push_back(lab);
        choices[lab]      = {c.nucleus, -1, (int)c.index, false};
        candidate_to[lab] = c.to;
    }
    // final level given (branch marker): the suite or ENSDF level of the initial level's nucleus at that energy
    if (final_energy >= 0.)
    {
        bool found = false; // a suite level first, an ENSDF level only when no suite level has this energy
        for (auto &kv : choices)
            if (kv.second.level >= 0 && fabs(fSuite->GetLevel(kv.second.level)->energy - final_energy) < 1e-6)
                final_sel = kv.first, found = true;
        if (!found)
            for (auto &kv : choices)
                if (kv.second.ensdf >= 0 && !candidate_to.count(kv.first) &&
                    fabs(ENSDFLevels(kv.second.nucleus)[kv.second.ensdf].energy - final_energy) < 1e-6)
                    final_sel = kv.first;
    }
    // a matching ENSDF level: preselect it (and its final level)
    if (eg > 0. && initial_level < 0 && !candidates.empty() && fabs(candidates.front().mismatch) <= fSuite->fSettings.match_tolerance)
    {
        auto &c = candidates.front();
        for (auto &kv : candidate_to)
            if (choices[kv.first].nucleus == c.nucleus && choices[kv.first].ensdf == (int)c.index) initial_sel = kv.first;
        for (auto &kv : choices)
            if (kv.second.level == c.to) final_sel = kv.first;
    }

    TString jpi = "";
    auto *diag  = new CXDialogBox(DialogParent(), eg > 0. ? Form("New transition for Eg = %.2f keV", eg) : "New transition");
    diag->AddCombo("Initial level", initial_sel, initials);
    diag->AddCombo("Final level", final_sel, finals);
    if (eg > 0.) diag->Add("Spin-parity of a new initial level (empty: ENSDF)", jpi);
    Bool_t ok = kFALSE;
    diag->Popup(&ok);
    if (!ok || !choices.count(initial_sel) || !choices.count(final_sel)) return -1;
    jpi = jpi.Strip(TString::kBoth);
    Choice ci = choices[initial_sel], cf = choices[final_sel];

    if (ci.nucleus != cf.nucleus)
    {
        gbash_color->ErrorMessage(Form("The initial level (%s) and the final level (%s) are not of the same nucleus", ci.nucleus.c_str(),
                                       cf.nucleus.c_str()));
        return -1;
    }
    if (ci.ensdf >= 0 && ci.ensdf == cf.ensdf)
    {
        gbash_color->ErrorMessage("The initial and final levels are the same");
        return -1;
    }
    const string nuc = ci.nucleus;

    // final level: create it first when it comes from ENSDF
    int to = cf.level;
    if (cf.ensdf >= 0) to = AddENSDFLevel(nuc, ENSDFLevels(nuc)[cf.ensdf]);

    int from     = -1;
    bool created = false; // new initial level: its energy comes from this transition
    if (ci.is_new)
    {
        auto *lf = fSuite->GetLevel(to);
        if (fSuite->fSettings.apply_recoil && !ok_cos)
            gbash_color->WarningMessage("Detector position unknown: cos(theta) = 0 used for the new level energy");
        from    = fSuite->AddLevel(nuc, initial_energy(nuc, lf->energy), jpi.Data()).id;
        created = true;
    } else if (ci.ensdf >= 0)
    {
        from    = AddENSDFLevel(nuc, ENSDFLevels(nuc)[ci.ensdf], jpi.Data());
        created = true;
    } else
        from = ci.level;

    if (created)
    {
        int tid                 = fSuite->AddTransition(from, to).id;
        auto *l                 = fSuite->GetLevel(from);
        l->energy_mode          = "transition";
        l->energy_transition_id = tid;
        return tid;
    }

    if (from == to)
    {
        gbash_color->ErrorMessage("The initial and final levels are the same");
        return -1;
    }
    if (fSuite->GetLevel(from)->energy <= fSuite->GetLevel(to)->energy &&
        !Confirm("New transition", "The initial level is below the final level. Create the transition anyway?"))
        return -1;
    for (auto &t : fSuite->fTransitions)
        if (t.from_level == from && t.to_level == to) return t.id; // already defined
    return fSuite->AddTransition(from, to).id;
}

Bool_t CXSuiteManager::AssignObservation(int obs_id)
{
    auto *o = fSuite->GetObservation(obs_id);
    if (o == nullptr) return kFALSE;

    const TString unassigned = "unassigned", newtr = "<new transition...>", newline = "<new line...>";
    vector<TString> choices = {unassigned, newtr, newline};
    map<TString, int> ids; // transition id or CXSuiteSaveDialog::LineChoice(line id)
    TString sel = unassigned;
    int current = fSuite->GetTransition(o->transition_id)  ? o->transition_id
                  : fSuite->GetKnownLine(o->known_line_id) ? CXSuiteSaveDialog::LineChoice(o->known_line_id)
                                                           : CXSuiteSaveDialog::kUnassigned;
    const CXBeamProfile profile = BeamProfileOf(o->run_id);
    const double emax           = profile.known ? profile.top : -1.; // top of the beam: no new initial level above it
    auto suggestions = SuggestTargets(o->peak.centroid, o->detectors, &profile, o->run_id);
    bool has_current = false;
    for (auto &sg : suggestions)
        if (sg.choice == current) has_current = true;
    if (!has_current && current >= 0) // keep the current target, even above the top of the beam
        for (auto &sg : SuggestTargets(o->peak.centroid, o->detectors))
            if (sg.choice == current) suggestions.insert(suggestions.begin(), sg);
    for (auto &sg : suggestions)
    {
        TString lab = SuggestionLabel(sg);
        choices.push_back(lab);
        ids[lab] = sg.choice;
        if (sg.choice == current) sel = lab;
    }
    TString type = o->peak_type;
    vector<TString> types;
    for (auto &t : CXAnalysisSuite::PeakTypes()) types.push_back(t.c_str());

    auto *diag = new CXDialogBox(DialogParent(), Form("Fit #%d (E = %.2f keV)", obs_id, o->peak.centroid));
    diag->AddCombo("Peak type", type, types);
    diag->AddCombo("Peak of", sel, choices);
    Bool_t ok = kFALSE;
    diag->Popup(&ok);
    if (!ok) return kFALSE;

    double e_gamma = o->peak.centroid + CXAnalysisSuite::EscapeEnergy(type.Data()); // gamma energy for a new target
    vector<string> dets = o->detectors;
    int tid = -1, kid = -1;
    if (sel == newtr)
    {
        if ((tid = NewTransitionDialog(e_gamma, dets, -1, -1., emax, o->run_id)) < 0) return kFALSE;
    } else if (sel == newline)
    {
        if ((kid = NewKnownLineDialog(e_gamma)) < 0) return kFALSE;
    } else if (sel != unassigned)
    {
        int c = ids[sel];
        if (CXSuiteSaveDialog::IsLineChoice(c))
            kid = CXSuiteSaveDialog::LineFromChoice(c);
        else
            tid = c;
    }

    // other fits of the same target, type, run and detectors
    o                 = fSuite->GetObservation(obs_id);
    vector<int> dups  = fSuite->FindDuplicates(tid, o->run_id, o->detectors, type.Data(), kid);
    dups.erase(remove(dups.begin(), dups.end(), obs_id), dups.end());
    string what       = (type == "full-energy" ? string() : string(type.Data()) + " of ") +
                  (tid >= 0 ? fSuite->TransitionLabel(tid) : "line " + fSuite->KnownLineLabel(kid)) + " in run " +
                  fSuite->RunLabel(o->run_id) + " for " + CXAnalysisSuite::GroupName(o->detectors);
    Int_t answer = AskDuplicates(dups, what.c_str(), "delete the other fit(s)");
    if (answer == kMBCancel) return kFALSE;
    if (answer == kMBYes)
        for (int d : dups) fSuite->RemoveObservation(d);

    o = fSuite->GetObservation(obs_id);
    if (auto *old = fSuite->GetTransition(o->transition_id))
        if (old->energy_mode == "observation" && old->energy_observation_id == obs_id &&
            (o->transition_id != tid || !CXAnalysisSuite::HasEnergyShift(type.Data())))
        {
            old->energy_mode           = "average";
            old->energy_observation_id = -1;
        }
    o->transition_id = tid;
    o->known_line_id = kid;
    o->peak_type     = type.Data();
    if (tid < 0) o->feeding_level_id = -1;
    return kTRUE;
}

Bool_t CXSuiteManager::SetFeedingLevel(int obs_id)
{
    auto *o = fSuite->GetObservation(obs_id);
    if (o == nullptr) return kFALSE;
    auto *t = fSuite->GetTransition(o->transition_id);
    if (t == nullptr) return kFALSE;

    const TString direct = "the initial level itself (direct excitation)";
    vector<TString> choices = {direct};
    map<TString, int> ids;
    TString sel = direct;
    double Ei   = fSuite->GetLevel(t->from_level)->energy;
    for (int lid : SortedLevels(fSuite->LevelNucleus(t->from_level))) // levels of the same nucleus
    {
        auto *l = fSuite->GetLevel(lid);
        if (lid == t->from_level || l->energy <= Ei) continue;
        TString lab = Form("%s [#%d]", fSuite->LevelLabel(lid).c_str(), lid);
        choices.push_back(lab);
        ids[lab] = lid;
        if (o->feeding_level_id == lid) sel = lab;
    }

    auto *diag = new CXDialogBox(DialogParent(), Form("Fit #%d: level excited by the beam", obs_id));
    diag->AddCombo("Level excited by the beam (recoil momentum)", sel, choices);
    Bool_t ok = kFALSE;
    diag->Popup(&ok);
    if (!ok) return kFALSE;

    fSuite->GetObservation(obs_id)->feeding_level_id = (sel == direct) ? -1 : ids[sel];
    return kTRUE;
}

Bool_t CXSuiteManager::EditObservationNotes(int obs_id)
{
    auto *o = fSuite->GetObservation(obs_id);
    if (o == nullptr) return kFALSE;
    TString notes = o->notes;
    auto *diag    = new CXDialogBox(DialogParent(), Form("Fit #%d", obs_id));
    diag->Add("Notes", notes);
    Bool_t ok = kFALSE;
    diag->Popup(&ok);
    if (!ok) return kFALSE;
    o        = fSuite->GetObservation(obs_id);
    o->notes = notes.Data();
    return kTRUE;
}

// ====================================================================== saving fits

void CXSuiteManager::SaveFits(const vector<CXFit *> &fits)
{
    if (fSuite == nullptr || fits.empty()) return;

    TH1 *hist = fits.front()->GetHistogram();
    if (hist == nullptr) return;

    TString file, object_path;
    CXMainWindow::GetHistSource(hist, file, object_path);
    string hist_name = hist->GetName();
    if (object_path.IsNull()) object_path = hist_name.c_str();

    // detectors and run from the naming rules
    vector<string> dets = fSuite->ParseDetectors(hist_name);
    double beam         = 0.;
    bool has_beam       = fSuite->ParseBeamEnergy(file.Data(), beam);
    int run_guess       = CXSuiteSaveDialog::kNewRun;
    if (auto *r = fSuite->GetRunFromFile(file.Data()))
        run_guess = r->id;
    else if (has_beam)
        if (auto *r = fSuite->GetRunFromBeamEnergy(beam)) run_guess = r->id;

    // beam profile of the guessed run (or of the beam energy of the file): which levels the suggestions come from
    const CXBeamProfile guess_profile = BeamProfileOf(run_guess, has_beam ? beam : 0.);

    CXSuiteSaveDialog::Options runs;
    for (auto &r : fSuite->fRuns) runs.emplace_back(r.id, Form("%s  (%.1f keV)", r.name.c_str(), r.beam_energy));

    // one row per fitted peak
    struct PeakRef
    {
        CXFit *fit;
        int index;
    };
    vector<PeakRef> peaks;
    vector<CXSuiteSaveDialog::PeakRow> rows;
    for (auto *fit : fits)
    {
        auto &rec = fit->GetRecord();
        for (size_t i = 0; i < rec.peaks.size(); i++)
        {
            auto &p = rec.peaks[i];
            CXSuiteSaveDialog::PeakRow row;
            row.label = Form("Eg %s keV   area %s", FormatValue(p.centroid, p.centroid_err).Data(), FormatValue(p.area, p.area_err, 0).Data());
            // fitted from a branch marker: propose the new transition first
            bool branch = fBranchHint.set && fabs(p.centroid - fBranchHint.energy) <= fSuite->fSettings.match_tolerance;
            if (branch)
            {
                row.preselect      = CXSuiteSaveDialog::kNewTransition;
                row.type_preselect = 0;
            }
            for (auto &sg : SuggestTargets(p.centroid, dets, &guess_profile, run_guess))
            {
                row.options.emplace_back(sg.choice, SuggestionLabel(sg).Data());
                if (row.preselect == CXSuiteSaveDialog::kUnassigned && fabs(sg.diff) <= fSuite->fSettings.match_tolerance)
                {
                    row.preselect      = sg.choice;
                    row.type_preselect = sg.type;
                }
            }
            rows.push_back(row);
            peaks.push_back({fit, (int)i});
        }
    }

    TString header = Form("Histogram: %s\nFile: %s", hist_name.c_str(),
                          file.IsNull() ? "unknown (not read from a ROOT file)" : file.Data());
    if (has_beam) header += Form("\nBeam energy from the file name: %.1f keV", beam);

    CXSuiteSaveDialog::Result res;
    new CXSuiteSaveDialog(DialogParent(), header.Data(), runs, run_guess, CXAnalysisSuite::GroupName(dets), rows, &res);
    if (!res.accepted) return;

    // ---- detectors
    dets = CXAnalysisSuite::SplitGroupName(res.detectors);
    if (dets.empty())
    {
        gbash_color->ErrorMessage("No detector given: fits not saved");
        return;
    }
    for (auto &d : dets)
        if (fSuite->GetDetector(d) == nullptr && !EditDetector(d, kTRUE))
        {
            gbash_color->WarningMessage(Form("Detector %s not defined: fits not saved", d.c_str()));
            Commit();
            return;
        }

    // ---- run
    int run_id = res.run;
    if (run_id == CXSuiteSaveDialog::kNewRun)
    {
        run_id = fSuite->AddRun(has_beam ? Form("%.2f MeV", beam / 1000.) : "", has_beam ? beam : 0.).id;
        if (!EditRun(run_id))
        {
            fSuite->RemoveRun(run_id);
            Commit();
            return;
        }
    }
    auto *run = fSuite->GetRun(run_id);
    if (run == nullptr) return;
    // top of the beam of the run (it may differ from the guessed one): no new initial level above it
    const CXBeamProfile run_profile = BeamProfileOf(run_id);
    const double run_emax           = run_profile.known ? run_profile.top : -1.;
    if (!file.IsNull() && find(run->files.begin(), run->files.end(), file.Data()) == run->files.end())
        run->files.push_back(file.Data());
    fSuite->FillRunTime(run_id);

    // ---- peaks
    int nsaved = 0;
    for (size_t k = 0; k < peaks.size(); k++)
    {
        int choice = res.transitions[k];
        if (choice == CXSuiteSaveDialog::kSkipPeak) continue;

        auto &rec  = peaks[k].fit->GetRecord();
        auto &peak = rec.peaks[peaks[k].index];

        string type    = CXAnalysisSuite::PeakTypes()[res.types[k]];
        double e_gamma = peak.centroid + CXAnalysisSuite::EscapeEnergy(type); // gamma energy for a new target
        int tid = -1, kid = -1;
        if (choice >= 0)
            tid = choice;
        else if (CXSuiteSaveDialog::IsLineChoice(choice))
            kid = CXSuiteSaveDialog::LineFromChoice(choice);
        else if (choice == CXSuiteSaveDialog::kNewTransition)
        {
            bool branch = fBranchHint.set && type == "full-energy" && fabs(peak.centroid - fBranchHint.energy) <= fSuite->fSettings.match_tolerance;
            tid = branch ? NewTransitionDialog(e_gamma, dets, fBranchHint.from_level, fBranchHint.final_energy)
                         : NewTransitionDialog(e_gamma, dets, -1, -1., run_emax, run_id);
        }
        else if (choice == CXSuiteSaveDialog::kNewKnownLine)
            kid = NewKnownLineDialog(e_gamma);

        // same target and peak type already fitted in this run and detector group
        vector<int> duplicates = fSuite->FindDuplicates(tid, run_id, dets, type, kid);
        string what = (type == "full-energy" ? string() : type + " of ") +
                      (tid >= 0 ? fSuite->TransitionLabel(tid) : "line " + fSuite->KnownLineLabel(kid)) + " in run " + run->name +
                      " for " + CXAnalysisSuite::GroupName(dets);
        Int_t answer = AskDuplicates(duplicates, what.c_str(), "replace it");
        if (answer == kMBCancel) continue;
        bool replace = (answer == kMBYes);

        CXSuiteObservation obs;
        obs.transition_id = tid;
        obs.known_line_id = kid;
        obs.peak_type     = type;
        obs.run_id        = run_id;
        obs.detectors     = dets;
        obs.peak_index    = peaks[k].index;
        obs.peak          = peak;
        obs.fit           = rec;
        obs.hist_name     = hist_name;
        obs.file_path     = file.Data();
        obs.object_path   = object_path.Data();
        int oid           = fSuite->AddObservation(obs).id;
        WriteSnapshot(oid, peaks[k].fit, peaks[k].index);

        if (replace)
        {
            auto *t      = fSuite->GetTransition(tid);
            bool  source = false;
            for (int d : duplicates)
            {
                if (t && t->energy_mode == "observation" && t->energy_observation_id == d) source = true;
                // the new fit keeps the exclusion, feeding level and notes of the replaced one
                if (auto *old = fSuite->GetObservation(d))
                {
                    auto *nw             = fSuite->GetObservation(oid);
                    nw->feeding_level_id = old->feeding_level_id;
                    nw->excluded         = old->excluded;
                    if (nw->notes.empty()) nw->notes = old->notes;
                }
                fSuite->RemoveObservation(d);
            }
            if (source && (t = fSuite->GetTransition(tid)))
            {
                t->energy_mode           = "observation";
                t->energy_observation_id = oid;
            }
        }
        nsaved++;
    }

    fBranchHint.set = false;
    Commit();
    gbash_color->InfoMessage(Form("%d peak(s) saved in the analysis suite %s", nsaved, fSuite->fName.c_str()));
    if (nsaved > 0) RedrawMarkers(); // fitted markers turn green, a saved branch becomes a transition
}

void CXSuiteManager::WriteSnapshot(int obs_id, CXFit *fit, int peak_index)
{
    TH1 *h    = fit->GetHistogram();
    auto &rec = fit->GetRecord();
    if (h == nullptr || rec.range_max <= rec.range_min) return;

    double w  = rec.range_max - rec.range_min;
    int b1    = std::max(1, h->FindBin(rec.range_min - 0.25 * w));
    int b2    = std::min(h->GetNbinsX(), h->FindBin(rec.range_max + 0.25 * w));
    if (b2 < b1) return;

    vector<double> edges;
    for (int b = b1; b <= b2; b++) edges.push_back(h->GetXaxis()->GetBinLowEdge(b));
    edges.push_back(h->GetXaxis()->GetBinUpEdge(b2));
    TH1D sub(Form("obs%d_hist", obs_id), Form("%s, fit #%d", h->GetName(), obs_id), (int)edges.size() - 1, edges.data());
    sub.SetDirectory(nullptr);
    for (int b = b1; b <= b2; b++)
    {
        sub.SetBinContent(b - b1 + 1, h->GetBinContent(b));
        sub.SetBinError(b - b1 + 1, h->GetBinError(b));
    }

    auto sample = [&rec](TF1 *f, const char *name) -> TGraph * {
        if (f == nullptr) return nullptr;
        auto *g = new TGraph(401);
        g->SetName(name);
        for (int i = 0; i <= 400; i++)
        {
            double x = rec.range_min + i * (rec.range_max - rec.range_min) / 400.;
            g->SetPoint(i, x, f->Eval(x));
        }
        return g;
    };
    TGraph *total = sample(fit->GetFitFunction(), Form("obs%d_fit", obs_id));
    TGraph *bkg   = sample(fit->GetBackFunction(), Form("obs%d_bkg", obs_id));
    TGraph *peak  = nullptr;
    if (fit->GetListOfPeaks() && peak_index < fit->GetListOfPeaks()->GetEntries())
        peak = sample(dynamic_cast<TF1 *>(fit->GetListOfPeaks()->At(peak_index)), Form("obs%d_peak", obs_id));

    if (!fSuite->WriteSnapshot(obs_id, &sub, total, bkg, peak))
        gbash_color->WarningMessage(Form("Could not write the fit snapshot in %s", fSuite->GetROOTFileName().c_str()));
    delete total;
    delete bkg;
    delete peak;
}

// ====================================================================== show / refit

void CXSuiteManager::ShowObservationFit(int obs_id)
{
    if (fMainWindow == nullptr) return;
    auto *o = fSuite->GetObservation(obs_id);
    if (o == nullptr) return;
    if (o->fit.peaks.empty())
    {
        gbash_color->WarningMessage("No fit information stored for this observation");
        return;
    }
    CXHist1DPlayer *player = fMainWindow->GetHist1DPlayer();

    TH1 *hist = nullptr;
    if (!o->file_path.empty() && !gSystem->AccessPathName(o->file_path.c_str()))
    {
        TDirectory *sav = gDirectory;
        TFile *f        = TFile::Open(o->file_path.c_str());
        if (f && !f->IsZombie())
        {
            TString path = o->object_path;
            while (path.BeginsWith("/")) path.Remove(0, 1);
            if (auto *h = dynamic_cast<TH1 *>(f->Get(path)))
            {
                CXMainWindow::SetHistSource(h, o->file_path.c_str(), o->object_path.c_str());
                player->ClearFits();
                fMainWindow->DoDraw(h, ""); // detaches it from the file and records its source
                hist = h;
            }
        }
        if (f)
        {
            f->Close();
            delete f;
        }
        gDirectory = sav;
    }

    if (hist == nullptr)
    {
        TH1 *h = nullptr;
        TGraph *a = nullptr, *b = nullptr, *c = nullptr;
        if (!fSuite->ReadSnapshot(obs_id, h, a, b, c))
        {
            gbash_color->ErrorMessage(Form("Histogram %s not found in %s, and no snapshot stored", o->object_path.c_str(),
                                           o->file_path.c_str()));
            return;
        }
        delete a;
        delete b;
        delete c;
        gbash_color->WarningMessage(Form("%s not found: the snapshot stored in the suite is used", o->file_path.c_str()));
        CXMainWindow::SetHistSource(h, o->file_path.c_str(), o->object_path.c_str());
        h->SetName(o->hist_name.c_str());
        player->ClearFits();
        fMainWindow->DoDraw(h, "");
        hist = h;
    }

    double w = o->fit.range_max - o->fit.range_min;
    hist->GetXaxis()->SetRangeUser(o->fit.range_min - 0.5 * w, o->fit.range_max + 0.5 * w);
    player->RestoreFit(hist, fMainWindow->GetSelectedPad(), o->fit);
    fMainWindow->RefreshPads();
    gbash_color->InfoMessage(Form("Fit #%d redone: 'Save fit result' to replace it in the suite", obs_id));
}

// ====================================================================== spectrum markers

void CXSuiteManager::ClearMarkersOnPad(TVirtualPad *pad)
{
    if (pad == nullptr) return;
    vector<TObject *> markers;
    TIter next(pad->GetListOfPrimitives());
    while (TObject *o = next())
        if (o->InheritsFrom(CXSuiteMarker::Class())) markers.push_back(o);
    for (auto *m : markers)
    {
        pad->GetListOfPrimitives()->Remove(m);
        delete m;
    }
    if (!markers.empty()) pad->Modified();
}

void CXSuiteManager::ClearMarkers()
{
    if (fMainWindow == nullptr) return;
    TVirtualPad *pad = fMainWindow->GetSelectedPad();
    ClearMarkersOnPad(pad);
    if (pad) pad->Update();
}

void CXSuiteManager::DrawMarkers()
{
    if (fSuite == nullptr || fMainWindow == nullptr)
    {
        gbash_color->WarningMessage("No analysis suite open");
        return;
    }
    TVirtualPad *pad = fMainWindow->GetSelectedPad();
    if (fMainWindow->GetHisto(pad) == nullptr)
    {
        gbash_color->WarningMessage("No histogram in the selected pad");
        return;
    }
    DrawMarkersOnPad(pad);
}

void CXSuiteManager::AutoMarkers(TVirtualPad *pad)
{
    if (fSuite == nullptr || fMarkAuto == nullptr || fMarkAuto->GetState() != kButtonDown) return;
    DrawMarkersOnPad(pad);
}

void CXSuiteManager::DrawMarkersOnPad(TVirtualPad *pad)
{
    if (fSuite == nullptr || fMainWindow == nullptr || pad == nullptr) return;
    TH1 *h = fMainWindow->GetHisto(pad);
    if (h == nullptr || h->GetDimension() != 1) return;
    ClearMarkersOnPad(pad);

    // detectors (Doppler shift) and run (already fitted or not) of this histogram
    vector<string> dets = fSuite->ParseDetectors(h->GetName());
    string group        = CXAnalysisSuite::GroupName(dets);
    TString file, path;
    CXMainWindow::GetHistSource(h, file, path);
    int run_id = -1;
    double beam = 0.;
    if (auto *r = fSuite->GetRunFromFile(file.Data()))
        run_id = r->id;
    else if (fSuite->ParseBeamEnergy(file.Data(), beam))
        if (auto *r = fSuite->GetRunFromBeamEnergy(beam)) run_id = r->id;
    // beam profile of the run (or of the beam energy of the file): the levels it excites (beam shape at their energy
    // >= the threshold) or feeds through the known transitions, and its top (no background line marked above it)
    const CXBeamProfile profile = BeamProfileOf(run_id, beam);
    const double emax           = profile.known ? profile.top : -1.;
    bool known_dets = !dets.empty();
    for (auto &d : dets)
        if (fSuite->GetDetector(d) == nullptr) known_dets = false;

    auto fitted = [&](int tid, int kid, const string &type) {
        if (run_id < 0) return false;
        return !fSuite->FindDuplicates(tid, run_id, dets, type, kid).empty();
    };

    const double xmin = h->GetXaxis()->GetXmin(), xmax = h->GetXaxis()->GetXmax();
    vector<string> types = {"full-energy"};
    if (fMarkEscapes->GetState() == kButtonDown)
    {
        types.push_back("single-escape");
        types.push_back("double-escape");
    }

    TVirtualPad *save = gPad;
    pad->cd();
    int n = 0;
    auto draw = [&](int kind, int id, const string &type, double e, const TString &label, const TString &info, bool done, Color_t color) {
        if (e < xmin || e > xmax) return;
        // pair production (escape peaks) needs E > 2 m_e c2
        if (type != "full-energy" && e + CXAnalysisSuite::EscapeEnergy(type) < 2. * CXAnalysisSuite::EscapeEnergy("single-escape")) return;
        auto *m = new CXSuiteMarker(this, kind, id, type.c_str(), e, label, info);
        m->SetLineColor(done ? kGreen + 2 : color);
        m->SetFillColor(done ? kGreen + 2 : color);
        if (type != "full-energy") m->SetLineStyle(2);
        m->Draw();
        n++;
    };

    // only the nuclei of the run's target (every nucleus when the run or its target is unknown)
    const vector<string> nuclei = fSuite->NucleiInRun(run_id);
    set<int> direct;
    const set<int> populated = fSuite->PopulatedLevels(profile, nuclei, &direct);
    auto fitted_in_run = [&](int tid) {
        if (run_id < 0) return false;
        for (auto &o : fSuite->fObservations)
            if (o.transition_id == tid && o.run_id == run_id) return true;
        return false;
    };
    if (fMarkTransitions->GetState() == kButtonDown)
        for (auto &t : fSuite->fTransitions)
            for (auto &type : types)
            {
                const string nuc = fSuite->TransitionNucleus(t.id);
                if (find(nuclei.begin(), nuclei.end(), nuc) == nuclei.end()) break;
                // from a level the beam excites or feeds (a transition already fitted in this run: always)
                if (!populated.count(t.from_level) && !fitted_in_run(t.id)) break;
                // escape peaks only for transitions already identified by a full-energy fit
                if (type != "full-energy" && !fSuite->IsIdentified(t.id)) continue;
                double e = 0.;
                if (!fSuite->GetExpectedPeakEnergy(t, dets, type, e)) continue;
                string tag  = CXAnalysisSuite::PeakTypeTag(type);
                double ei   = t.has_energy ? t.level_energy : fSuite->GetLevel(t.from_level)->energy;
                TString lab = Form("%s%s %.0f#rightarrow%.0f", tag.empty() ? "" : (tag + " ").c_str(), nuc.c_str(), ei,
                                   fSuite->GetLevel(t.to_level)->energy);
                bool done   = fitted(t.id, -1, type);
                TString why;
                if (profile.known)
                    why = direct.count(t.from_level)
                              ? Form("; level excited (beam at %.0f %% of its maximum)", 100. * fSuite->ExcitationWeight(t.from_level, profile))
                          : populated.count(t.from_level) ? "; level fed from a higher one"
                                                          : "; level not populated, fitted in this run";
                TString info = Form("%s%s: expected at %.2f keV for %s%s%s -- click to fit", tag.empty() ? "" : (tag + " of ").c_str(),
                                    fSuite->TransitionLabel(t.id).c_str(), e, group.empty() ? "?" : group.c_str(),
                                    done ? " (already fitted in this run)" : "", why.Data());
                draw(CXSuiteMarker::kTransition, t.id, type, e, lab, info, done, kAzure + 2);
            }
    if (fMarkLines->GetState() == kButtonDown)
        for (auto &k : fSuite->fKnownLines)
            for (auto &type : {string("full-energy")}) // the known lines list their seen escapes themselves
            {
                if (emax >= 0. && k.energy > emax) continue; // above the top of the beam
                if (!k.shown) continue;
                // background lines are emitted at rest
                double e    = k.energy - CXAnalysisSuite::EscapeEnergy(type);
                string tag  = CXAnalysisSuite::PeakTypeTag(type);
                TString lab = Form("%s%s %.7g", tag.empty() ? "" : (tag + " ").c_str(), k.name.c_str(), e);
                bool done   = fitted(-1, k.id, type);
                TString info = Form("%sline %s: %.2f keV -- click to fit", tag.empty() ? "" : (tag + " of ").c_str(),
                                    fSuite->KnownLineLabel(k.id).c_str(), e);
                draw(CXSuiteMarker::kKnownLine, k.id, type, e, lab, info, done, kGray + 2);
            }
    if (fMarkBranches->GetState() == kButtonDown) n += DrawBranchMarkers(pad, h, dets, run_id);
    if (save) save->cd();
    pad->Modified();
    pad->Update();

    fPadGeneration[pad] = fMarkerGeneration;

    if ((fMarkTransitions->GetState() == kButtonDown || fMarkBranches->GetState() == kButtonDown) && !known_dets)
        gbash_color->WarningMessage(Form("Detectors of '%s' not known in the suite: markers without Doppler correction (cos theta = 0)",
                                         h->GetName()));
}

int CXSuiteManager::DrawBranchMarkers(TVirtualPad *pad, TH1 *h, const vector<string> &dets, int run_id)
{
    // initial levels: the chosen one, or the suite levels the run's beam excites
    vector<int> initials;
    const CXBeamProfile profile = BeamProfileOf(run_id);
    const bool has_window       = profile.known;
    const vector<string> nuclei = fSuite->NucleiInRun(run_id);
    set<int> excited;
    fSuite->PopulatedLevels(profile, nuclei, &excited);
    auto in_run = [&](int lid) { return find(nuclei.begin(), nuclei.end(), fSuite->LevelNucleus(lid)) != nuclei.end(); };
    Int_t choice = fBranchLevel->GetSelected();
    if (choice > 0)
    {
        auto *l = fSuite->GetLevel(choice - 1);
        if (l && !in_run(l->id))
            gbash_color->WarningMessage(Form("Branch markers: %s is not in the target of this run", l->nucleus.c_str()));
        else if (l && has_window && l->energy > profile.top)
            gbash_color->WarningMessage(Form("Branch markers: level %.1f keV is above the top of the beam of this run (%.0f keV)", l->energy,
                                             profile.top));
        else if (l)
            initials.push_back(choice - 1);
    } else
    {
        if (!has_window)
        {
            gbash_color->WarningMessage("Branch markers: run or beam energy unknown for this histogram, choose a level");
            return 0;
        }
        for (int lid : SortedLevels())
            if (excited.count(lid)) initials.push_back(lid);
        if (initials.empty())
            gbash_color->InfoMessage(Form("Branch markers: no level of the run's nuclei excited by its beam (%s, %.0f %% of the maximum)",
                                          profile.source.c_str(), 100. * profile.threshold));
    }

    // final levels: the suite levels, and optionally the ENSDF levels not in the suite
    struct Final
    {
        double energy;
        string jpi;
        int level_id; ///< -1: ENSDF
    };
    map<string, vector<Final>> finals_of; // by nucleus
    auto finals_for = [&](const string &nuc) -> const vector<Final> & {
        auto it = finals_of.find(nuc);
        if (it != finals_of.end()) return it->second;
        auto &finals = finals_of[nuc];
        for (int lid : SortedLevels(nuc))
        {
            auto *l = fSuite->GetLevel(lid);
            finals.push_back({l->energy, l->jpi, lid});
        }
        if (fBranchENSDF->GetState() == kButtonDown)
            for (auto &e : ENSDFLevels(nuc))
                if (!IsENSDFLinked(nuc, e)) finals.push_back({e.energy, e.jpi, -1});
        return finals;
    };

    const bool jpi_rule = (fBranchJpi->GetState() == kButtonDown);
    const double xmin = h->GetXaxis()->GetXmin(), xmax = h->GetXaxis()->GetXmax();
    int n = 0;
    for (int from : initials)
    {
        auto *li          = fSuite->GetLevel(from);
        const string nuc  = li->nucleus;
        for (auto &f : finals_for(nuc))
        {
            if (f.energy >= li->energy || f.level_id == from) continue;
            if (has_window && profile.Weight(f.energy) >= profile.threshold) continue; // between two beam-excited levels: not seen
            if (f.level_id >= 0)
            {
                bool exists = false; // already a transition: marked as such
                for (auto &t : fSuite->fTransitions)
                    if (t.from_level == from && t.to_level == f.level_id) exists = true;
                if (exists) continue;
            }
            if (jpi_rule && !CXAnalysisSuite::DecayAllowed(li->jpi, f.jpi)) continue;
            double e = fSuite->ExpectedGammaEnergy(nuc, li->energy, f.energy, dets);
            if (e < xmin || e > xmax) continue;

            TString lab  = Form("?%s %.0f#rightarrow%.0f%s", nuc.c_str(), li->energy, f.energy, f.level_id < 0 ? " (ENSDF)" : "");
            TString info = Form("Possible decay of %s %.1f (%s) -> %.1f (%s)%s: expected at %.2f keV -- click to fit", nuc.c_str(), li->energy,
                                li->jpi.c_str(), f.energy, f.jpi.c_str(), f.level_id < 0 ? " [ENSDF level]" : "", e);
            auto *m      = new CXSuiteMarker(this, CXSuiteMarker::kBranch, from, "full-energy", e, lab, info);
            m->SetFinalEnergy(f.energy);
            Color_t color = f.level_id < 0 ? kMagenta + 1 : kOrange + 7;
            m->SetLineColor(color);
            m->SetFillColor(color);
            m->SetLineStyle(3);
            m->Draw();
            n++;
        }
    }
    return n;
}

void CXSuiteManager::RefreshStaleMarkers(TVirtualPad *pad)
{
    if (fSuite == nullptr || fMainWindow == nullptr || pad == nullptr) return;
    // the pad and its sub-pads
    vector<TVirtualPad *> pads = {pad};
    for (size_t i = 0; i < pads.size(); i++)
    {
        TIter next(pads[i]->GetListOfPrimitives());
        while (TObject *o = next())
            if (o->InheritsFrom(TVirtualPad::Class())) pads.push_back(static_cast<TVirtualPad *>(o));
    }
    for (auto *p : pads)
    {
        bool has = false;
        TIter next(p->GetListOfPrimitives());
        while (TObject *o = next())
            if (o->InheritsFrom(CXSuiteMarker::Class())) has = true;
        if (!has) continue;
        auto it = fPadGeneration.find(p);
        if (it != fPadGeneration.end() && it->second == fMarkerGeneration) continue;
        DrawMarkersOnPad(p);
    }
}

void CXSuiteManager::RedrawMarkers()
{
    if (fSuite == nullptr || fMainWindow == nullptr) return;
    TVirtualPad *pad = fMainWindow->GetSelectedPad();
    if (pad == nullptr) return;
    bool has = false;
    TIter next(pad->GetListOfPrimitives());
    while (TObject *o = next())
        if (o->InheritsFrom(CXSuiteMarker::Class())) has = true;
    if (has) DrawMarkersOnPad(pad);
}

void CXSuiteManager::MarkerClicked(CXSuiteMarker *marker, TVirtualPad *pad)
{
    if (fSuite == nullptr || fMainWindow == nullptr || marker == nullptr) return;
    CXHist1DPlayer *player = fMainWindow->GetHist1DPlayer();
    if (player == nullptr || player->IsCurrentFit()) return; // a fit is being defined: the click places an arrow

    fPendingMarker.set    = true;
    fPendingMarker.kind   = marker->GetKind();
    fPendingMarker.id     = marker->GetTargetId();
    fPendingMarker.type   = marker->GetPeakType().Data();
    fPendingMarker.energy = marker->GetEnergy();
    fPendingMarker.final_energy = marker->GetFinalEnergy();
    fPendingMarker.pad    = pad;
    // the marker is still handling the event: fit once it is done
    TTimer::SingleShot(0, "CXSuiteManager", this, "FitPendingMarker()");
}

void CXSuiteManager::FitPendingMarker()
{
    if (!fPendingMarker.set || fSuite == nullptr || fMainWindow == nullptr) return;
    PendingMarker pm   = fPendingMarker;
    fPendingMarker.set = false;

    TVirtualPad *pad = fMainWindow->GetSelectedPad();
    if (pad != pm.pad) return; // the pad changed meanwhile
    TH1 *h = fMainWindow->GetHisto(pad);
    if (h == nullptr) return;
    bool is_line   = (pm.kind == CXSuiteMarker::kKnownLine);
    bool is_branch = (pm.kind == CXSuiteMarker::kBranch);
    bool exists    = is_branch ? fSuite->GetLevel(pm.id) != nullptr
                               : (is_line ? fSuite->GetKnownLine(pm.id) != nullptr : fSuite->GetTransition(pm.id) != nullptr);
    if (!exists)
    {
        gbash_color->WarningMessage("This marker does not belong to the open suite: redraw the markers");
        return;
    }

    // start from a previous fit of the same peak, the same detectors first, then the latest
    string group                  = CXAnalysisSuite::GroupName(fSuite->ParseDetectors(h->GetName()));
    const CXSuiteObservation *tpl = nullptr;
    for (auto &o : fSuite->fObservations)
    {
        if (is_branch) break; // a new transition: no previous fit
        bool same = is_line ? (o.transition_id < 0 && o.known_line_id == pm.id) : (o.transition_id == pm.id);
        if (!same || o.peak_type != pm.type || o.fit.peaks.empty() || o.peak_index >= (int)o.fit.peaks.size()) continue;
        bool same_group = (CXAnalysisSuite::GroupName(o.detectors) == group);
        if (tpl == nullptr || same_group || CXAnalysisSuite::GroupName(tpl->detectors) != group) tpl = &o;
    }

    CXHist1DPlayer *player = fMainWindow->GetHist1DPlayer();
    CXFitRecord rec;
    if (tpl)
    {
        rec          = tpl->fit;
        double shift = pm.energy - tpl->peak.centroid;
        rec.range_min += shift;
        rec.range_max += shift;
        for (auto &p : rec.peaks) p.seed += shift;
    } else
    {
        rec.settings  = player->GetFitSettings();
        double hw     = fSuite->fSettings.marker_fit_halfwidth;
        rec.range_min = pm.energy - hw;
        rec.range_max = pm.energy + hw;
        CXPeakResult p;
        p.seed = pm.energy;
        rec.peaks.push_back(p);
    }

    player->ClearFits();
    player->RestoreFit(h, pad, rec);
    fMainWindow->RefreshPads();
    fBranchHint.set = false;
    if (is_branch)
    {
        fBranchHint = {true, pm.id, pm.final_energy, pm.energy};
        gbash_color->InfoMessage(Form("Fit of the possible decay %.1f -> %.1f keV at %.2f keV: 'Save fit result' proposes the new transition",
                                      fSuite->GetLevel(pm.id)->energy, pm.final_energy, pm.energy));
        return;
    }
    string what = is_line ? "line " + fSuite->KnownLineLabel(pm.id) : fSuite->TransitionLabel(pm.id);
    string tag  = CXAnalysisSuite::PeakTypeTag(pm.type);
    string from = tpl ? " (settings of fit #" + to_string(tpl->id) + ")" : "";
    gbash_color->InfoMessage(Form("Fit of %s%s at %.2f keV%s: 'Save fit result' to store it", tag.empty() ? "" : (tag + " of ").c_str(),
                                  what.c_str(), pm.energy, from.c_str()));
}

// ====================================================================== coverage

void CXSuiteManager::DrawCoverage()
{
    if (fSuite == nullptr || fMainWindow == nullptr)
    {
        gbash_color->WarningMessage("No analysis suite open");
        return;
    }
    if (fSuite->fTransitions.empty())
    {
        gbash_color->WarningMessage("No transition defined in the suite");
        return;
    }

    // one nucleus (combo) or all, in the order of the suite's nuclei
    Int_t nsel = fCoverageNucleus ? fCoverageNucleus->GetSelected() : 0;
    string only = (nsel > 0 && nsel <= (Int_t)fSuite->fNuclei.size()) ? fSuite->fNuclei[nsel - 1].name : string();
    map<string, size_t> order;
    for (size_t i = 0; i < fSuite->fNuclei.size(); i++) order[fSuite->fNuclei[i].name] = i;
    vector<int> trs;
    for (auto &t : fSuite->fTransitions)
        if (only.empty() || fSuite->TransitionNucleus(t.id) == only) trs.push_back(t.id);
    if (trs.empty())
    {
        gbash_color->WarningMessage(Form("No transition of %s defined in the suite", only.c_str()));
        return;
    }
    sort(trs.begin(), trs.end(), [this, &order](int a, int b) {
        string na = fSuite->TransitionNucleus(a), nb = fSuite->TransitionNucleus(b);
        if (na != nb) return order[na] < order[nb];
        auto *ta = fSuite->GetTransition(a), *tb = fSuite->GetTransition(b);
        double ea = fSuite->GetLevel(ta->from_level)->energy, eb = fSuite->GetLevel(tb->from_level)->energy;
        if (ea != eb) return ea < eb;
        return fSuite->GetLevel(ta->to_level)->energy < fSuite->GetLevel(tb->to_level)->energy;
    });

    int selection = fCoverageRun->GetSelected(); // 0: all runs, else run id + 1
    vector<string> columns;
    vector<int> run_ids;
    TString title;
    if (selection <= 0)
    {
        for (auto &r : fSuite->fRuns)
        {
            columns.push_back(r.name);
            run_ids.push_back(r.id);
        }
        title = Form("%s%s%s: number of detector groups with a fit", fSuite->fName.c_str(), only.empty() ? "" : ", ", only.c_str());
    } else
    {
        columns = fSuite->GetDetectorGroups();
        title   = Form("%s%s%s, run %s: number of fits", fSuite->fName.c_str(), only.empty() ? "" : ", ", only.c_str(),
                           fSuite->RunLabel(selection - 1).c_str());
    }
    if (columns.empty())
    {
        gbash_color->WarningMessage("Nothing to show yet (no run or no fit)");
        return;
    }

    static int counter = 0;
    if (fCoverageHist && !CXMainWindow::IsDrawn(fCoverageHist)) delete fCoverageHist;
    fCoverageHist = new TH2D(Form("SuiteCoverage_%d", counter++), title, columns.size(), 0, columns.size(), trs.size(), 0, trs.size());
    fCoverageHist->SetDirectory(nullptr);
    fCoverageHist->SetStats(false);
    for (size_t ix = 0; ix < columns.size(); ix++) fCoverageHist->GetXaxis()->SetBinLabel(ix + 1, columns[ix].c_str());
    for (size_t iy = 0; iy < trs.size(); iy++)
    {
        fCoverageHist->GetYaxis()->SetBinLabel(iy + 1, fSuite->TransitionLabel(trs[iy]).c_str());
        for (size_t ix = 0; ix < columns.size(); ix++)
        {
            int n = 0;
            if (selection <= 0)
            {
                set<string> groups;
                for (auto &o : fSuite->fObservations)
                    if (o.transition_id == trs[iy] && o.run_id == run_ids[ix] && !o.excluded && o.peak_type == "full-energy")
                        groups.insert(CXAnalysisSuite::GroupName(o.detectors));
                n = groups.size();
            } else
            {
                for (auto &o : fSuite->fObservations)
                    if (o.transition_id == trs[iy] && o.run_id == selection - 1 && !o.excluded && o.peak_type == "full-energy" &&
                        CXAnalysisSuite::GroupName(o.detectors) == columns[ix])
                        n++;
            }
            fCoverageHist->SetBinContent(ix + 1, iy + 1, n);
        }
    }

    fMainWindow->NewTab(1, 1, "Coverage");
    TCanvas *c = fMainWindow->GetCanvas();
    c->cd();
    c->SetLeftMargin(0.28);
    c->SetBottomMargin(0.12);
    c->SetRightMargin(0.08);
    c->SetTopMargin(0.1);
    gStyle->SetPaintTextFormat("g");
    fCoverageHist->GetXaxis()->SetLabelSize(0.035);
    fCoverageHist->GetYaxis()->SetLabelSize(std::min(0.035, 0.6 / trs.size()));
    fCoverageHist->SetMarkerSize(1.5);
    fCoverageHist->SetTitle("");
    fCoverageHist->Draw("col text");
    auto *caption = new TLatex(0.02, 0.95, title);
    caption->SetNDC();
    caption->SetTextSize(0.035);
    caption->SetBit(kCanDelete);
    caption->Draw();
    c->Modified();
    c->Update();
}

// ====================================================================== beam flux

void CXSuiteManager::EditFluxCalibration()
{
    if (fSuite == nullptr) return;
    if (fFluxCalDialog)
    {
        fFluxCalDialog->RaiseWindow();
        return;
    }
    vector<double> energies;
    for (auto &r : fSuite->fRuns) energies.push_back(r.beam_energy);
    fFluxCalDialog = new CXFluxCalibrationDialog(DialogParent(), fSuite->fFluxCalibration, energies,
                                                 [this](Bool_t ok, const CXFluxCalibration &cal) {
                                                     fFluxCalDialog = nullptr;
                                                     if (!ok || fSuite == nullptr) return;
                                                     // only the calibration: the corrections have their own dialog
                                                     auto &c     = fSuite->fFluxCalibration;
                                                     c.monitor   = cal.monitor;
                                                     c.reference = cal.reference;
                                                     c.notes     = cal.notes;
                                                     c.points    = cal.points;
                                                     c.segments  = cal.segments;
                                                     c.fit       = cal.fit;
                                                     UpdateRunFluxDialogs();
                                                     Commit();
                                                 });
}

void CXSuiteManager::EditFluxCorrections()
{
    if (fSuite == nullptr) return;
    if (fFluxCorrDialog)
    {
        fFluxCorrDialog->RaiseWindow();
        return;
    }
    vector<double> energies;
    for (auto &r : fSuite->fRuns) energies.push_back(r.beam_energy);
    fFluxCorrDialog = new CXFluxCorrectionsDialog(DialogParent(), fSuite->fFluxCalibration, energies,
                                                  [this](Bool_t ok, const CXFluxCalibration &cal) {
                                                      fFluxCorrDialog = nullptr;
                                                      if (!ok || fSuite == nullptr) return;
                                                      fSuite->fFluxCalibration.efficiency = cal.efficiency;
                                                      fSuite->fFluxCalibration.absorbers  = cal.absorbers;
                                                      // the fluxes computed with the old corrections are out of date
                                                      int n = 0;
                                                      for (auto &r : fSuite->fRuns)
                                                          if (r.flux.computed)
                                                          {
                                                              string error;
                                                              if (fSuite->ComputeRunFlux(r.id, error))
                                                                  n++;
                                                              else
                                                                  gbash_color->WarningMessage(
                                                                      Form("Run %s: flux not recomputed: %s", r.name.c_str(), error.c_str()));
                                                          }
                                                      if (n)
                                                          gbash_color->InfoMessage(
                                                              Form("Flux recomputed for %d run(s) with the new corrections", n));
                                                      UpdateRunFluxDialogs();
                                                      Commit();
                                                  });
}

void CXSuiteManager::EditLivetime(int run_id)
{
    auto *r = fSuite ? fSuite->GetRun(run_id) : nullptr;
    if (r == nullptr) return;
    if (auto it = fLivetimeDialogs.find(run_id); it != fLivetimeDialogs.end())
    {
        it->second->RaiseWindow();
        return;
    }
    if (fSuite->fDetectors.empty())
    {
        gbash_color->WarningMessage("The suite has no detectors: add them first (Add detector...)");
        return;
    }
    // the run time is read from run_info when the run has none yet (as for the flux)
    if (fSuite->FillRunTime(run_id)) Commit();
    fLivetimeDialogs[run_id] = new CXLivetimeDialog(
        DialogParent(), r->name, fSuite->fSettings.livetime_line, r->livetime_override,
        [this, run_id]() { return fSuite ? fSuite->GetLivetimes(run_id) : vector<CXDetectorLivetime>(); },
        [this, run_id](Bool_t ok, const CXLivetimeDialog::Overrides &overrides) {
            fLivetimeDialogs.erase(run_id);
            auto *run = fSuite ? fSuite->GetRun(run_id) : nullptr;
            if (!ok || run == nullptr || run->livetime_override == overrides) return;
            run->livetime_override = overrides;
            Commit();
        });
}

void CXSuiteManager::EditRunFlux(int run_id)
{
    auto *r = fSuite ? fSuite->GetRun(run_id) : nullptr;
    if (r == nullptr) return;
    auto open = fRunFluxDialogs.find(run_id);
    if (open != fRunFluxDialogs.end())
    {
        open->second->RaiseWindow();
        return;
    }
    CXRunFluxDialog::RunInfo info;
    info.name         = r->name;
    info.beam_energy  = r->beam_energy;
    info.beam_fwhm    = r->beam_fwhm;
    info.default_fwhm = fSuite->fSettings.beam_fwhm_rel * r->beam_energy;
    info.files        = r->files;
    if (fMainWindow) info.preferred_file = fMainWindow->GetCurrentFileName().Data();

    fRunFluxDialogs[run_id] = new CXRunFluxDialog(
        DialogParent(), info, fSuite->fFluxCalibration, fSuite->fSettings.flux_fwhm_tolerance, r->flux,
        [this, run_id](Bool_t ok, const CXRunFlux &flux) {
            fRunFluxDialogs.erase(run_id);
            // the dialog may have added objects to the run file (even when cancelled): refresh the file list showing it
            if (fMainWindow && !flux.run_file.empty() && fMainWindow->GetCurrentFileName() == flux.run_file.c_str())
                fMainWindow->OpenFile(flux.run_file.c_str());
            if (!ok || fSuite == nullptr) return;
            auto *run = fSuite->GetRun(run_id);
            if (run == nullptr)
            {
                gbash_color->WarningMessage("The run was deleted while its beam flux was edited: flux not saved");
                return;
            }
            run->flux = flux;
            Commit();
        });
}

void CXSuiteManager::EditEfficiency(const string &detector)
{
    if (fSuite == nullptr || fSuite->GetDetector(detector) == nullptr) return;
    if (fEfficiencyDialog)
    {
        fEfficiencyDialog->RaiseWindow();
        gbash_color->InfoMessage("The efficiency window is already open: close it first to edit another detector");
        return;
    }
    map<string, CXDetectorEfficiency> all;
    map<string, pair<double, double>> angles;
    for (auto &d : fSuite->fDetectors)
    {
        all[d.name]    = d.efficiency;
        angles[d.name] = {d.theta, d.phi};
    }
    fEfficiencyDialog = new CXEfficiencyDialog(
        DialogParent(), fSuite->GetDetector(detector)->name, angles, fSuite->fEfficiencyData, all,
        [this](Bool_t ok, const CXEfficiencyData &data, const map<string, CXDetectorEfficiency> &changed) {
            fEfficiencyDialog = nullptr;
            if (!ok || fSuite == nullptr) return;
            fSuite->fEfficiencyData = data;
            for (auto &[name, eff] : changed)
                if (auto *d = fSuite->GetDetector(name))
                    d->efficiency = eff;
                else
                    gbash_color->WarningMessage(Form("Detector %s was deleted while its efficiency was edited: not saved", name.c_str()));
            Commit();
        });
}

void CXSuiteManager::CreateDetectorSums(int run_id)
{
    auto *r = fSuite->GetRun(run_id);
    if (r == nullptr) return;
    if (fSuite->fDetectors.empty())
    {
        gbash_color->WarningMessage("The suite has no detectors: add them first (Add detector...)");
        return;
    }
    string registered;
    for (auto &d : fSuite->fDetectors) registered += (registered.empty() ? "" : " ") + d.name;

    TString sums = fSuite->fSettings.det_sums;
    const TString kThisRun = Form("this run (%s)", r->name.c_str()), kAllRuns = "every run of the suite";
    TString runs = kThisRun;
    auto *diag   = new CXDialogBox(DialogParent(), Form("Detector sums: run %s", r->name.c_str()));
    diag->Add(Form("Sums: '+' joins detectors, ',' separates sums (detectors: %s)", registered.c_str()), sums);
    diag->AddCombo("Runs", runs, {kThisRun, kAllRuns});
    Bool_t ok = kFALSE;
    diag->Popup(&ok);
    if (!ok || fSuite == nullptr) return;

    vector<vector<string>> parsed;
    string error;
    if (!CXDetSums::ParseSums(sums.Data(), parsed, error))
    {
        gbash_color->ErrorMessage(Form("Detector sums: %s", error.c_str()));
        return;
    }
    for (auto &s : parsed)
        for (auto &d : s)
        {
            auto *det = fSuite->GetDetector(d);
            if (det == nullptr)
            {
                gbash_color->ErrorMessage(Form("Detector sums: %s is not a detector of the suite (%s)", d.c_str(),
                                               registered.c_str()));
                return;
            }
            d = det->name; // the suite's spelling ("c1" -> "C1")
        }

    vector<CXSuiteRun *> targets;
    if (runs == kAllRuns)
        for (auto &run : fSuite->fRuns) targets.push_back(&run);
    else if ((r = fSuite->GetRun(run_id)))
        targets.push_back(r);

    TString current = fMainWindow ? fMainWindow->GetCurrentFileName() : TString();
    bool current_changed = false;
    int n_ok = 0, n_failed = 0;
    for (auto *run : targets)
    {
        if (run->files.empty())
        {
            gbash_color->WarningMessage(Form("Run %s has no histogram file: no sums", run->name.c_str()));
            continue;
        }
        for (auto &file : run->files)
        {
            vector<string> written;
            if (!CXDetSums::Create(file, parsed, written, error))
            {
                gbash_color->ErrorMessage(Form("Run %s, %s: %s (file not changed)", run->name.c_str(),
                                               gSystem->BaseName(file.c_str()), error.c_str()));
                n_failed++;
                continue;
            }
            string names;
            for (auto &w : written) names += (names.empty() ? "" : ", ") + w;
            gbash_color->InfoMessage(Form("Run %s, %s: %s/ %s", run->name.c_str(), gSystem->BaseName(file.c_str()),
                                          CXDetSums::kDirectory, names.c_str()));
            n_ok++;
            if (current == file.c_str()) current_changed = true;
        }
    }
    if (n_failed) gbash_color->WarningMessage(Form("Detector sums: %d file(s) failed, %d written", n_failed, n_ok));
    // the file list shows the new det_sums/ once the file is read again
    if (current_changed && fMainWindow) fMainWindow->OpenFile(current);

    fSuite->fSettings.det_sums = CXDetSums::FormatSums(parsed);
    Commit();
}

void CXSuiteManager::PlotRunFlux(int run_id)
{
    auto *r = fSuite ? fSuite->GetRun(run_id) : nullptr;
    if (r == nullptr) return;
    // per second when the run time is known, else over the whole run
    const char *obj = r->flux.rate > 0 ? CXFlux::kGammaPerKeVs : CXFlux::kGammaPerKeV;
    TH1 *g = !r->flux.run_file.empty() ? CXFlux::ReadRunObject(r->flux.run_file, obj) : nullptr;
    if (g == nullptr)
    {
        gbash_color->ErrorMessage(Form("Run %s: no %s/%s in its run file; compute the beam flux first", r->name.c_str(),
                                       CXFlux::kDirectory, obj));
        return;
    }
    CXFlux::DrawGammaPerKeV(g, "Beam flux, run " + r->name, r->beam_energy, r->flux);
}

void CXSuiteManager::ToggleFluxOverlay(TVirtualPad *pad, TH1 *hist, int run_id)
{
    if (fSuite == nullptr || pad == nullptr) return;

    // a second call removes the overlay
    TList *prims = pad->GetListOfPrimitives();
    bool removed = false;
    while (TObject *o = prims->FindObject(CXFluxOverlay::kName))
    {
        if (auto *ov = dynamic_cast<CXFluxOverlay *>(o)) ov->RestorePad(pad);
        prims->Remove(o);
        delete o;
        removed = true;
    }
    if (removed)
    {
        pad->Modified();
        pad->Update();
        return;
    }

    if (hist == nullptr && fMainWindow) hist = fMainWindow->GetHisto(pad);
    if (hist == nullptr || hist->GetDimension() != 1)
    {
        gbash_color->WarningMessage("Beam flux overlay: no 1D histogram in the selected pad");
        return;
    }

    // the run: given, else the one of the histogram's file, else of the open file, else the one selected in the tree
    CXSuiteRun *run = run_id >= 0 ? fSuite->GetRun(run_id) : nullptr;
    if (run == nullptr)
    {
        TString file, path;
        if (CXMainWindow::GetHistSource(hist, file, path)) run = fSuite->GetRunFromFile(file.Data());
    }
    // (projections of 2D histograms do not keep their file: the file open in the file list)
    if (run == nullptr && fMainWindow && !fMainWindow->GetCurrentFileName().IsNull())
        run = fSuite->GetRunFromFile(fMainWindow->GetCurrentFileName().Data());
    if (run == nullptr && fSelected.kind == kRunItem) run = fSuite->GetRun(fSelected.id);
    if (run == nullptr)
    {
        gbash_color->WarningMessage("Beam flux overlay: the histogram belongs to no run of the suite; select the run "
                                    "in the suite tree");
        return;
    }
    const bool per_s = run->flux.rate > 0;
    unique_ptr<TH1> g(!run->flux.run_file.empty()
                          ? CXFlux::ReadRunObject(run->flux.run_file, per_s ? CXFlux::kGammaPerKeVs : CXFlux::kGammaPerKeV)
                          : nullptr);
    if (g == nullptr)
    {
        gbash_color->WarningMessage(Form("Run %s: no beam flux computed", run->name.c_str()));
        return;
    }
    // drawn after the histogram, at a fixed scale in its units (peak = 1.25x its tallest bin in the beam range)
    auto *overlay = new CXFluxOverlay(g.get(), Form("Beam flux, run %s%s (#gamma/keV%s)", run->name.c_str(), run->flux.UsesFit() ? ", fitted shape" : "", per_s ? "/s" : ""),
                                      TColor::GetColor("#2b8a3e"));
    overlay->SetBit(kCanDelete);
    overlay->PreparePad(pad);
    TVirtualPad *sav = gPad;
    pad->cd();
    overlay->Draw();
    if (sav) sav->cd();
    pad->Modified();
    pad->Update();
}
