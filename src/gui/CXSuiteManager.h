/********************************************************************************
 *   Analysis suite manager: GUI tab to create/open an analysis suite, browse   *
 *   its runs, detectors, level scheme and saved fits, and to save the fits of  *
 *   the 1D peak fitter into it.                                                *
 *                                                                              *
 *   This software is governed by the CeCILL-B license under French law.       *
 ********************************************************************************/

#ifndef CXSuiteManager_H
#define CXSuiteManager_H

#include "RQ_OBJECT.h"
#include "TGFrame.h"

#include <deque>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "CXAnalysisSuite.h"

class CXMainWindow;
class CXFluxCalibrationDialog;
class CXFluxCorrectionsDialog;
class CXRunFluxDialog;
class CXEfficiencyDialog;
class CXLivetimeDialog;
class CXFit;
class TGLabel;
class TGListTree;
class TGListTreeItem;
class TGCanvas;
class TGTextView;
class TGComboBox;
class TGCheckButton;
class TVirtualPad;
class TH1;
class CXSuiteMarker;
class TGPopupMenu;
class TH2;

class CXSuiteManager : public TGVerticalFrame
{
    RQ_OBJECT("CXSuiteManager");

  public:
    enum EItemKind
    {
        kSuiteItem,
        kRunsFolder,
        kRunItem,
        kDetectorsFolder,
        kDetectorItem,
        kLevelsFolder,
        kLevelItem,
        kTransitionItem,
        kObservationItem,
        kUnassignedFolder,
        kKnownLinesFolder,
        kKnownLineItem,
        kTargetsFolder,
        kTargetItem,
        kFluxFolder,
        kFluxCalibrationItem,
        kFluxCorrectionsItem,
        kNucleiFolder,
        kNucleusItem ///< name: the nucleus; its levels are under it
    };

    //! A possible target of a fitted peak: transition or known line, with the peak type that matches best
    struct Suggestion
    {
        int choice;  ///< transition id, or CXSuiteSaveDialog::LineChoice(line id)
        int type;    ///< index in CXAnalysisSuite::PeakTypes()
        double diff; ///< fitted - expected position (keV)
        bool populated = true; ///< transition from a level the run's beam excites or feeds (always true for lines)
    };

    struct TreeRef
    {
        int kind = kSuiteItem;
        int id   = -1;
        std::string name; ///< detector or nucleus name
        std::string Key() const { return std::to_string(kind) + ":" + std::to_string(id) + ":" + name; }
    };

  private:
    CXMainWindow *fMainWindow = nullptr;
    CXAnalysisSuite *fSuite   = nullptr; //!

    TGLabel *fSuiteLabel     = nullptr;
    TGCanvas *fTreeCanvas    = nullptr;
    TGListTree *fTree        = nullptr;
    TGTextView *fDetails     = nullptr;
    TGComboBox *fCoverageRun = nullptr;
    TGComboBox *fCoverageNucleus = nullptr; ///< 0: all nuclei, else index in fSuite->fNuclei + 1
    TGCheckButton *fMarkTransitions = nullptr;
    TGCheckButton *fMarkEscapes     = nullptr;
    TGCheckButton *fMarkLines       = nullptr;
    TGCheckButton *fMarkAuto        = nullptr;
    TGCheckButton *fMarkBranches    = nullptr; ///< candidate decays of a level to the lower levels
    TGComboBox *fBranchLevel        = nullptr; ///< 0: levels excited by the beam, else level id + 1
    TGCheckButton *fBranchENSDF     = nullptr; ///< also ENSDF levels as final levels
    TGCheckButton *fBranchJpi       = nullptr; ///< spin-parity selection rule

    struct PendingMarker
    {
        bool set = false;
        int kind = 0, id = -1;
        std::string type;
        double energy = 0.;
        double final_energy = -1.; ///< branch candidate: energy of the final level
        TVirtualPad *pad = nullptr;
    } fPendingMarker; //!
    //! branch candidate fitted from a marker: preselects the new transition when its fit is saved
    struct BranchHint
    {
        bool set = false;
        int from_level = -1;
        double final_energy = -1.;
        double energy = 0.; ///< expected peak position
    } fBranchHint; //!
    TGPopupMenu *fContextMenu = nullptr;

    std::deque<TreeRef> fRefs; //! user data of the tree items (deque: stable addresses)
    TreeRef fMenuTarget;       //! item of the last context menu
    // ---- flux dialogs: not modal (their plots stay usable), one of each kind (one per run for the run flux)
    CXFluxCalibrationDialog *fFluxCalDialog = nullptr;  //!
    CXFluxCorrectionsDialog *fFluxCorrDialog = nullptr; //!
    std::map<int, CXRunFluxDialog *> fRunFluxDialogs;   //! by run id
    CXEfficiencyDialog *fEfficiencyDialog = nullptr;   //! efficiency window (one at a time: it can change every detector)
    std::map<int, CXLivetimeDialog *> fLivetimeDialogs; //! live-time windows, by run id
    TreeRef fSelected;         //! last selected item
    TH2 *fCoverageHist = nullptr;

    std::map<std::string, std::vector<CXENSDFLevel>> fENSDFCache; //! adopted levels of each nucleus, once read
    std::set<std::string> fProfileWarnings; //! beam-profile warnings already shown
    unsigned long fMarkerGeneration = 0;                 //! bumped at each change of the suite or of the marker options
    std::map<TVirtualPad *, unsigned long> fPadGeneration; //! generation the markers of each pad were drawn at

  public:
    CXSuiteManager(const TGCompositeFrame *MotherFrame, UInt_t w, UInt_t h);
    ~CXSuiteManager() override;

    void SetMainWindow(CXMainWindow *w) { fMainWindow = w; }

    CXAnalysisSuite *GetSuite() { return fSuite; }

    // ---- slots
    void NewSuite();
    void OpenSuite();
    void CloseSuite();
    void AddRun();
    void AddDetector();
    void AddLevel();   ///< of the nucleus selected in the tree (or any, from the combined ENSDF list)
    void AddNucleus();
    void AddKnownLine();
    void AddTarget();
    void EditSettings();
    void DrawCoverage();
    void ItemClicked(TGListTreeItem *item, Int_t btn, Int_t x, Int_t y);
    void ItemDoubleClicked(TGListTreeItem *item, Int_t btn);
    void HandleContextMenu(Int_t id);

    // ---- spectrum markers
    void DrawMarkers();  ///< on the selected pad
    void ClearMarkers(); ///< of the selected pad
    //! Overlays (or removes) the beam flux (gammas/keV) on the pad: of run_id, else of the run of hist,
    //! else of the run of the file open in the file list, else of the run selected in the tree
    void ToggleFluxOverlay(TVirtualPad *pad, TH1 *hist, int run_id = -1);
    void FitPendingMarker();
    void RedrawMarkers();
    //! candidate decays of the chosen level (or of the levels excited by the beam) to the lower levels; returns how many
    int DrawBranchMarkers(TVirtualPad *pad, TH1 *h, const std::vector<std::string> &dets, int run_id);    ///< redraws the markers of the selected pad if it has some (marker options changed)
    void FillBranchLevels(); ///< levels of the branch combo
    void BranchOptionChanged()
    {
        fMarkerGeneration++; // the markers of the other pads are out of date too
        RedrawMarkers();
    }
    //! Redraws the markers of the pads of a canvas (or of one pad) that have markers drawn before the last change of
    //! the suite or of the marker options: called when a canvas tab or a pad gets the focus
    void RefreshStaleMarkers(TVirtualPad *pad);
    //! The histogram of a pad was replaced: its markers are redrawn at the next RefreshStaleMarkers
    void InvalidatePadMarkers(TVirtualPad *pad) { fPadGeneration.erase(pad); }
    //! Called after a histogram is drawn: draws the markers when the automatic mode is on
    void AutoMarkers(TVirtualPad *pad);
    //! A marker was clicked: fits its peak (deferred, the marker is still handling the event)
    void MarkerClicked(CXSuiteMarker *marker, TVirtualPad *pad);

    //! Opens the suite stored in path (suite.json or its folder)
    Bool_t LoadSuite(const char *path);
    //! Reopens the suite that was open when cubix last quit (remembered in ~/.cubix_last_suite)
    Bool_t LoadLastSuite();
    //! File remembering the last opened suite
    static TString LastSuiteFile();

    //! Saves the peaks of fitted CXFit objects (all on the same histogram) in the suite
    void SaveFits(const std::vector<CXFit *> &fits);

    void RefreshTree();

    //! Draws the histogram of a saved fit and redoes the fit with the saved settings
    void ShowObservationFit(int obs_id);

  private:
    const TGWindow *DialogParent();
    Bool_t Commit(); ///< recompute, write suite.json, refresh the GUI
    void UpdateLabels();
    void ShowDetails(const TreeRef &ref);
    void FillCoverageRuns();
    void FillCoverageNuclei();
    //! Moves the format-1 target lines of the opened suite into the level schemes of their nuclei (ENSDF)
    void MigrateTargetLines();

    TGListTreeItem *AddTreeItem(TGListTreeItem *parent, const TString &text, const TreeRef &ref,
                                const std::set<std::string> &open, const char *icon = nullptr);
    void CollectOpenItems(TGListTreeItem *item, std::set<std::string> &open);

    // ---- dialogs (return false when cancelled)
    Bool_t EditRun(int run_id);
    void EditFluxCalibration();
    //! Efficiency of the reference detector and absorbers between the target and it
    void EditFluxCorrections();
    void EditRunFlux(int run_id);
    //! Efficiency window of a detector (non-modal; its import can set the other detectors too)
    void EditEfficiency(const std::string &detector);
    void EditLivetime(int run_id);
    //! Closes the flux dialogs without applying them (suite closed or replaced)
    void CloseFluxDialogs();
    //! The suite's flux calibration changed: to the open run-flux dialogs
    void UpdateRunFluxDialogs();
    void PlotRunFlux(int run_id);
    //! Sums the add-back spectra of chosen detectors into det_sums/ of the run's files (or of every run)
    void CreateDetectorSums(int run_id);
    Bool_t EditDetector(const std::string &name, Bool_t is_new);
    Bool_t EditLevel(int level_id);
    //! Adds a level; nucleus preselected (empty: the first nucleus)
    void AddLevelTo(const std::string &nucleus);
    Bool_t EditNucleus(const std::string &name);
    //! Adds a nucleus (mass from tkn, ground state J^pi from ENSDF); returns its name, empty if invalid or already there
    std::string AddNucleusNamed(const std::string &name);
    //! Offers to add the isotopes of a target (>= 1 %) that are not nuclei of the suite yet
    void OfferTargetNuclei(int target_id);
    Bool_t EditTransition(int transition_id);
    Bool_t AssignObservation(int obs_id);
    Bool_t SetFeedingLevel(int obs_id);
    Bool_t EditObservationNotes(int obs_id);
    Bool_t EditKnownLine(int line_id);
    //! Edits a target (-1: a new one; copy_from >= 0: a new one starting from that target)
    Bool_t EditTarget(int target_id, int copy_from = -1);
    //! New background line at energy e (keV, at rest; 0: to be given); -1 when cancelled
    int NewKnownLineDialog(double e);
    //! Asks what to do with fits of the same target, type, run and detectors: kMBYes (replace), kMBNo (keep both), kMBCancel
    Int_t AskDuplicates(const std::vector<int> &duplicates, const TString &what, const TString &yes_text);
    void DrawMarkersOnPad(TVirtualPad *pad);
    void ClearMarkersOnPad(TVirtualPad *pad);
    //! Creates (or finds) a transition for a peak; -1 when cancelled. initial_level >= 0 preselects the initial level.
    //! The levels offered are those of the nuclei seen in run_id (all nuclei when unknown), prefixed by their nucleus.
    int NewTransitionDialog(double eg, const std::vector<std::string> &dets, int initial_level = -1, double final_energy = -1.,
                            double emax = -1., int run_id = -1);
    Bool_t Confirm(const TString &title, const TString &message);

    void WriteSnapshot(int obs_id, CXFit *fit, int peak_index);

    // ---- ENSDF adopted levels of a nucleus
    const std::vector<CXENSDFLevel> &ENSDFLevels(const std::string &nucleus);
    //! true when a suite level of the nucleus is already linked to this ENSDF level
    bool IsENSDFLinked(const std::string &nucleus, const CXENSDFLevel &e, int except_level = -1);
    static TString ENSDFLabel(const CXENSDFLevel &e);
    //! Adds a level of the nucleus with the ENSDF energy, J^pi (unless jpi is given) and the ENSDF link; returns its id
    int AddENSDFLevel(const std::string &nucleus, const CXENSDFLevel &e, const std::string &jpi = "");

    //! Transitions and known lines sorted by the distance between their expected peak position (best peak type) and e.
    //! With a known beam profile: no transition from a level above the top of the beam, and the transitions from the
    //! levels the beam excites or feeds first. run_id >= 0: only the nuclei of its target
    std::vector<Suggestion> SuggestTargets(double e, const std::vector<std::string> &dets, const CXBeamProfile *profile = nullptr,
                                           int run_id = -1);
    //! Beam profile of a run, else a Gaussian one of the beam energy (not known when beam <= 0); warns once when the
    //! run's beam shape could not be used
    CXBeamProfile BeamProfileOf(int run_id, double beam = 0.);
    TString SuggestionLabel(const Suggestion &s);
    std::vector<int> SortedLevels(const std::string &nucleus = ""); ///< by nucleus (suite order), then energy

  public:
    static TString FormatValue(double value, double error, int default_decimals = 2);

    ClassDefOverride(CXSuiteManager, 0);
};

#endif
