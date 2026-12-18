/********************************************************************************
 *   Copyright (c) : Université de Lyon 1, CNRS/IN2P3, UMR5822,                 *
 *                   IP2I, F-69622 Villeurbanne Cedex, France                   *
 *   Contibutor(s) :                                                            *
 *      Jérémie Dudouet jeremie.dudouet@cnrs.fr [2023]                          *
 *                                                                              *
 *    This software is governed by the CeCILL-B license under French law and    *
 *    abiding by the  rules of distribution of free  software.  You can use,    *
 *    modify  and/ or  redistribute  the  software under  the  terms of  the    *
 *    CeCILL-B license as circulated by CEA, CNRS and INRIA at the following    *
 *    URL \"http://www.cecill.info\".                                           *
 *                                                                              *
 *    As a counterpart to the access  to the source code and rights to copy,    *
 *    modify  and redistribute granted  by the  license, users  are provided    *
 *    only with a limited warranty  and the software's author, the holder of    *
 *    the economic  rights, and the  successive licensors have  only limited    *
 *    liability.                                                                *
 *                                                                              *
 *    In this respect, the user's attention is drawn to the risks associated    *
 *    with loading,  using, modifying  and/or developing or  reproducing the    *
 *    software by the user in light of its specific status of free software,    *
 *    that  may mean that  it is  complicated to  manipulate, and  that also    *
 *    therefore  means that it  is reserved  for developers  and experienced    *
 *    professionals having in-depth  computer knowledge. Users are therefore    *
 *    encouraged  to load  and test  the software's  suitability  as regards    *
 *    their  requirements  in  conditions  enabling the  security  of  their    *
 *    systems  and/or data to  be ensured  and, more  generally, to  use and    *
 *    operate it in the same conditions as regards security.                    *
 *                                                                              *
 *    The fact that  you are presently reading this means  that you have had    *
 *    knowledge of the CeCILL-B license and that you accept its terms.          *
 ********************************************************************************/

#ifndef CXMainWindow_H
#define CXMainWindow_H

#include <set>
#include <vector>

#include "TGFrame.h"
#include <atomic>
#include <future>

#include "RQ_OBJECT.h"

#include "CXCanvas.h"
#include "CXWSManager.h"

class TGMenuBar;
class TGVSplitter;
class TRootEmbeddedCanvas;
class TGTab;
class TGStatusBar;
class TVirtualPadEditor;
class CXBgdUtility;
class CXGuiToolbar;
class TGPopupMenu;
class TContextMenu;
class TGraphErrors;
class TDirectory;
class CXFileList;
class CXGuiENSDFPlayer;
class CXHist1DPlayer;
class CXHist1DCalib;
class CXAngCorrPlayer;
class CXFitEfficiency;
class CXHist2DPlayer;
class CXRad2DPlayer;
class CXRadCubePlayer;
class CXGammaSearch;
class CXNucChart;
class TGCanvas;
class CXRadReader;
class CXSavedList;
class CXSuiteManager;

using namespace std;

class CXMainWindow : public TGMainFrame
{
    RQ_OBJECT("CXMainWindow");

public:
    enum ETestCommandIdentifiers
    {
        M_New_Canvas,
        M_New_MultiPad_Canvas,
        M_New_Browser,
        M_Save_As,
        M_Save_Hist_As,
        M_Exit,
        M_Editor,
        M_GammaSearch,
        M_NucChart,
        M_ShowStats,
        M_ShowTitle,
        M_BkdUtility,
        M_LSPlayerUtility,
        M_Hist1DPlayer,
        M_Hist1DCalib,
        M_HistEffFit,
        M_AngCorrPlayer,
        M_Hist2DPlayer,
        M_Rad2DPlayer,
        M_RadCubePlayer,
        M_FileListUtility,
        M_Eff,
        M_SavedList,
        M_WSManager,
        M_SuiteManager
    };

protected:
    TGMenuBar *fMenuBar = nullptr;
    TGPopupMenu *fMenuFile = nullptr;
    TGPopupMenu *fMenuView = nullptr;
    TGPopupMenu *fMenuTools = nullptr;
    TGPopupMenu *fMenuOptions = nullptr;
    TGPopupMenu *fMenuHistActions = nullptr;

    // Histogram Actions menu: the context menu of the histogram of the selected pad
    TContextMenu *fHistActionsCM = nullptr;          //!
    TH1 *fHistActionsHist = nullptr;                 //! histogram the menu was built for
    TVirtualPad *fHistActionsPad = nullptr;          //! ... and its pad
    std::vector<std::pair<int, TObject *>> fHistActionsItems; //! (kind, TMethod / TToggle / TClassMenuItem) per entry
    TList *fHistActionsToggles = nullptr;            //! TToggle objects of the menu (owned)

    TGVSplitter *fSplitter = nullptr;

    TRootEmbeddedCanvas *fRootCanvas = nullptr;
    CXCanvas *fCanvas = nullptr;
    TVirtualPad *fSelectedPad = nullptr;

    TList *fListOfCanvases = nullptr;
    std::set<TCanvas *> fStaleTitles; //! canvases restored from the session whose titles are rebuilt when first shown

    TGVerticalFrame *fVFLeft = nullptr;
    TGVerticalFrame *fVFRight = nullptr;

    TGTab *fMainTab = nullptr;
    TGCompositeFrame *fBSPTab = nullptr;
    TGCompositeFrame *fBkdToolTab = nullptr;
    TGCompositeFrame *fHist1DPlayerTab = nullptr;
    TGCompositeFrame *fHist1DCalibTab = nullptr;
    TGCompositeFrame *fHistEffFitTab = nullptr;
    TGCompositeFrame *fAngCorrPlayerTab = nullptr;
    TGCompositeFrame *fHist2DPlayerTab = nullptr;
    TGCompositeFrame *fRad2DPlayerTab = nullptr;
    TGCompositeFrame *fRadCubePlayerTab = nullptr;
    TGCompositeFrame *fLSPlayerToolTab = nullptr;
    TGCompositeFrame *fFileListTab = nullptr;
    TGCompositeFrame *fEditorTab = nullptr;
    TGCompositeFrame *fEIntensity = nullptr;
    TGCompositeFrame *fSavedListTab = nullptr;
    TGCompositeFrame *fWSManagerTab = nullptr;
    TGCompositeFrame *fSuiteManagerTab = nullptr;

    TGCanvas *fTGCanvas = nullptr;

    TGTab *fCanvasTab = nullptr;
    TList *fCanvasTabList = nullptr;

    CXFileList *fFileList = nullptr;

    CXGuiToolbar *fToolBar = nullptr;
    CXBgdUtility *fBkdSubtract = nullptr;
    CXGuiENSDFPlayer *fLSPlayerTool = nullptr;
    CXHist1DPlayer *fHist1DPlayer = nullptr;
    CXHist1DCalib *fHist1DCalib = nullptr;
    CXFitEfficiency *fHistEffFit = nullptr;
    CXAngCorrPlayer *fAngCorrPlayer = nullptr;

    CXHist2DPlayer *fHist2DPlayer = nullptr;
    CXRad2DPlayer *fRad2DPlayer = nullptr;
    CXRadCubePlayer *fRadCubePlayer = nullptr;
    CXSavedList *fSavedList = nullptr;
    CXWSManager *fWSManager = nullptr;
    CXSuiteManager *fSuiteManager = nullptr;

    TGStatusBar *fStatusBar = nullptr;
    TVirtualPadEditor *fEditor = nullptr;

    Bool_t IsEditorEnabled{};
    Bool_t IsBkdUtilityEnabled{};
    Bool_t IsLSPlayerToolEnabled{};
    Bool_t IsHist1DPlayerEnabled{};
    Bool_t IsHist1DCalibPlayerEnabled{};
    Bool_t IsHistEffFitPlayerEnabled{};
    Bool_t IsAngCorrPlayerEnabled{};
    Bool_t IsHist2DPlayerEnabled{};
    Bool_t IsRad2DPlayerEnabled{};
    Bool_t IsRadCubePlayerEnabled{};
    Bool_t IsFileListUtilityEnabled{};
    Bool_t IsSavedListEnabled{};
    Bool_t IsWSManagerEnabled{};
    Bool_t IsSuiteManagerEnabled{};

    Bool_t IsStatsShown = false;
    Bool_t IsTitleShown = false;

    Int_t fLastEventType{};
    Int_t fLastEventX{};
    Int_t fLastEventY{};
    TObject *fLastSelected = nullptr;

    Double_t fLastXPosition{};
    Double_t fLastYPosition{};

    Float_t fRefX = 0;
    Float_t fRefY = 0;

    Bool_t fCTRL = false;
    Bool_t fSHIFT = false;

    TList *fListOfSavedGates = nullptr;

    double fSavedRangeXMin = 0.;
    double fSavedRangeXMax = 0.;

    vector<int> fColorWheel;

public:
    CXGammaSearch *fGammaSearchWindow = nullptr;

    CXNucChart *fNucChartWindow = nullptr;

public:
    CXMainWindow(const TGWindow *p, UInt_t w, UInt_t h);
    ~CXMainWindow();

    void CloseWindow();

    void Init();

    void HandleMovement(Int_t event, Int_t EventX, Int_t EventY, TObject *selected);
    void ProcessedKeyEvent(Event_t *event);

    void SetStatusText(const char *txt, Int_t pi);

    void HandleMenu(Int_t id);

    CXCanvas *GetCanvas() { return fCanvas; }
    TRootEmbeddedCanvas *GetROOTCanvas() { return fRootCanvas; }

    TList *GetListOfCanvases() { return fListOfCanvases; }

    void SaveCanvasAs();
    void NewTab(Int_t px = 1, Int_t py = 1, const TString &name = "");
    void CloseTab(TGTab *tab, Int_t tabnr);
    void CloseCanvasTab(Int_t n) { return CloseTab(fCanvasTab, n); }
    void CloseToolsTab(Int_t tabnr);
    //! Opens or closes the tool tab of that name (Files, WS Manager, 1DPlayer...)
    void ToggleToolTab(const TString &name);
    void DoTab(Int_t tabnr = 0);
    //! Rebuilds the histogram titles of a canvas restored from the session, the first time its tab is shown
    void RefreshTitles(TCanvas *canvas);
    //! Slot: RefreshTitles of the canvas shown, once the window is laid out after a session restore
    void RefreshShownTitles();

    void DoDraw(TObject *obj, TString DrawOpt);

    void RefreshPads();
    void DoRefresh();

    //! Widens the tool tab sidebar to what its open tabs need, so that no button is cut off, then lays out the window
    void Layout() override;

    void OpenTreeViewer() { Emit("OpenTreeViewer()"); } //*SIGNAL*
    void OpenLS() { Emit("OpenLS()"); }                 //*SIGNAL*

    TH1 *GetHisto(TVirtualPad *pad = nullptr, bool GetFirst = true);
    TGraph *GetGraph(TVirtualPad *pad = nullptr, bool GetFirst = true);

    void UpdateContextMenus();
    void PopUpFindPeaks(TObject *c);
    void PopUpFindPeaksSettings(TObject *c);
    void PopUpClearPeaks(TObject *c);
    //! Draws (or removes) the beam flux of the histogram's run over it (analysis suite)
    void PopUpFluxOverlay(TObject *c);
    void PopUpFitPeaks(TObject *c);
    void PopUpShowBackground(TObject *c);
    void AddToStoredSpectra(TObject *c);
    void PopUpInitGG(TObject *c);
    void PopUpInitRadGG(TObject *c);

    void InitRadCubePlayer(CXRadReader *radreader);

    void HistScale(Float_t scaleFact = 1, TObject *c = nullptr);
    void HistCalib(TObject *c);
    void GraphScale(Float_t scaleFact = 1, TObject *c = nullptr);
    void HistNorm(TObject *c);
    void Rebin1D(Int_t RebinX = 2, TObject *c = nullptr);
    void Rebin2D(Int_t RebinX = 2, Int_t RebinY = 2, TObject *c = nullptr);
    void PopUpEval2DBackground(TObject *c);

    void OpenFile(TString filename);
    //! ROOT file shown in the file list (absolute path), empty if none
    TString GetCurrentFileName();

    //! Selected pad, or nullptr if the cached pad no longer belongs to an open canvas
    TVirtualPad *GetSelectedPad();
    /// True if obj is drawn in a pad of any canvas (never dereferences obj, so a stale pointer is safe to test)
    static Bool_t IsDrawn(TObject *obj);
    //! Make the pad that shows 'hist' the selected one, drawing it in the selected pad if needed
    Bool_t SelectHistoPad(TH1 *hist);
    void SetSelectedPad(TVirtualPad *pad) { fSelectedPad = pad; }

    Bool_t IsCtrlOn() { return fCTRL; }
    Bool_t IsShiftOn() { return fSHIFT; }

    CXSavedList *GetSaveList() { return fSavedList; }

    TList *GetSavedGatesList() { return fListOfSavedGates; }

    CXGuiENSDFPlayer *GetLSPlayer() { return fLSPlayerTool; }

    static void SetPalette();

    bool is_db_loaded() { return fdb_loaded; }
    void pause_db_loading(bool _on) { fdb_loading_paused = _on; }

    CXWSManager *GetWSManager() { return fWSManager; }
    void SetWorkSpaceDirectory(TString _ws_dir)
    {
        fWSManager->SetWSDirectory(_ws_dir);
        fWSManager->RefreshWS();
    }
    void LoadWorkSpace(TString _ws) { fWSManager->LoadWS(_ws); }

    CXAngCorrPlayer *GetAngCorrPlayer() { return fAngCorrPlayer; }
    CXHist1DPlayer *GetHist1DPlayer() { return fHist1DPlayer; }
    CXSuiteManager *GetSuiteManager() { return fSuiteManager; }
    void ShowSuiteManager();

    //! Session file: the ROOT file of the file list, the canvas tabs and their histograms; written when cubix quits
    static TString SessionFile();
    void SaveSession();
    //! Reopens the session of SessionFile(): opens the file, recreates the tabs and redraws the histograms
    Bool_t RestoreSession();
    //! Replaces the histograms drawn in the canvas tabs by those of the same path in another file (a run's file):
    //! same draw option, zoom and style; the fits of those pads are cleared and their suite markers redrawn.
    //! Histograms without a source, from that file already, or with no same-path histogram in it are kept.
    //! Returns how many were replaced (kept: how many had no counterpart)
    Int_t ReplaceHistogramsFromFile(const TString &file, Int_t *kept = nullptr);

    //! Rebuilds the Histogram Actions menu with the context menu of the histogram in the selected pad
    void FillHistActionsMenu();
    void HandleHistActions(Int_t id);

    /// Records in hist the file and the path in the file it was read from
    static void SetHistSource(TH1 *hist, const TString &file, const TString &object_path);
    /// Records in hist that it was read from the directory dir (TH1::AddDirectory is off in cubix: call it when reading)
    static void SetHistSource(TH1 *hist, TDirectory *dir);
    /// y-axis title of a 1D histogram from its bin width: "Counts/2 keV" (unit from the x title, "Energy (keV)").
    /// Applied to an empty title or one starting with Counts / Entries / Events; other titles are left alone.
    static void UpdateBinWidthTitle(TH1 *hist);
    /// File and path in the file a histogram was read from (false if unknown)
    static Bool_t GetHistSource(TH1 *hist, TString &file, TString &object_path);

protected:
private:
    void ToggleTab(Bool_t &Enable, TGCompositeFrame *tab, const char *name);
    void SaveHistTo() { fCanvas->SaveHistTo(); }

    std::future<void> loadingFuture;
    // shared with the database loading thread
    std::atomic<bool> fdb_loaded{false};         //!
    std::atomic<bool> fstop_db_loading{false};   //!
    std::atomic<bool> fdb_loading_paused{false}; //!

    void load_tkn_db();
    void wait();

    ClassDef(CXMainWindow, 0)
};

R__EXTERN ULong_t CXred;
R__EXTERN ULong_t CXblue;
R__EXTERN ULong_t CXblack;
R__EXTERN ULong_t CXgreen;
R__EXTERN ULong_t CXorange;

// #define ERR_MESS  std::cout<<"\e[0;3;31m -- ERROR   : "
// #define WARN_MESS std::cout<<"\e[0;3;33m -- WARNNING: "
// #define INFO_MESS std::cout<<"\e[0;3;32m -- INFO    : "
// #define END_MESS  "\e[0;3m"
// #define ENDL END_MESS<<std::endl

#endif
