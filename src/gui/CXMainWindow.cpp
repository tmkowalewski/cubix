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

#include "CXMainWindow.h"

#include <functional>
#include "TTimer.h"
#include <thread>
#include <chrono>

#include "TStyle.h"
#include "TG3DLine.h"
#include "TApplication.h"
#include "TGMenu.h"
#include "TGSplitter.h"
#include "TRootEmbeddedCanvas.h"
#include "TGTab.h"
#include "TGButton.h"
#include "TGLabel.h"
#include "TGLayout.h"
#include "TGCanvas.h"
#include "TGScrollBar.h"
#include "TMath.h"
#include "TGStatusBar.h"
#include "TVirtualPadEditor.h"
#include "TGedEditor.h"
#include "TFrame.h"
#include "KeySymbols.h"
#include "TClassMenuItem.h"
#include "TROOT.h"
#include "TBrowser.h"
#include "TClass.h"
#include "TVirtualX.h"
#include "TSystem.h"
#include "TGFileDialog.h"
#include "TRootBrowser.h"
#include "TPaletteAxis.h"
#include "TEnv.h"
#include "TContextMenu.h"
#include "TToggle.h"
#include "TMethod.h"
#include "TMethodArg.h"
#include "TFile.h"
#include <fstream>
#include "TPRegexp.h"
#include "TObjString.h"
#include <iomanip>
#include <algorithm>
#include <cmath>
#include <sstream>
#include <map>
#include "TFile.h"
#include "TNamed.h"

#include "cubix_config.h"

#include "CXBgdUtility.h"
#include "CXGuiToolbar.h"
#include "CXFileList.h"
#include "CXGuiENSDFPlayer.h"
#include "CXHist1DPlayer.h"
#include "CXHist1DCalib.h"
#include "CXFitEfficiency.h"
#include "CXAngCorrPlayer.h"
#include "CXHist2DPlayer.h"
#include "CXRad2DPlayer.h"
#include "CXGammaSearch.h"
#include "CXNucChart.h"
#include "CXRadReader.h"
#include "CXRadCubePlayer.h"
#include "CXSavedList.h"
#include "CXSuiteManager.h"
#include "CXRadCubeTH1Proj.h"
#include "CXArrow.h"
#include "CXBashColor.h"
#include "CXDialogBox.h"

#ifdef USE_COCOA
#include "CocoaWrapper.h"
#endif

#include "tkmanager.h"

using namespace std;

ULong_t CXred;
ULong_t CXblue;
ULong_t CXblack;
ULong_t CXgreen;
ULong_t CXorange;

namespace
{
// Text of the tool tabs: TGWindow::GetName() drops the spaces of the panel names ("Analysis Suite" ->
// "AnalysisSuite"), and the 1D player is shown as in the Tools menu
const std::vector<std::pair<TString, TString>> kToolTabLabels = {
    {"SavedList", "Saved List"},       {"WSManager", "WS Manager"},     {"AnalysisSuite", "Analysis Suite"},
    {"BkgdPlayer", "Bkgd Player"},     {"1DPlayer", "Peak Fitter"},     {"1DCalib", "1D Calib"},
    {"Efficiencyfit", "Efficiency fit"}, {"2DPlayer", "2D Player"},     {"Rad2DPlayer", "Rad2D Player"},
    {"RadCubePlayer", "RadCube Player"}, {"LSPlayer", "LS Player"}};
//! Tab text of a panel name
TString ToolTabLabel(const TString &name)
{
    for (auto &nl : kToolTabLabels)
        if (nl.first == name) return nl.second;
    return name;
}
//! Panel name of a tab text (a panel name is returned as is: session files written before the labels)
TString ToolTabName(const TString &label)
{
    for (auto &nl : kToolTabLabels)
        if (nl.second == label) return nl.first;
    return label;
}
} // namespace

namespace
{
//! Popup menu refilled by the main window each time it opens (Histogram Actions)
class CXHistActionsPopup : public TGPopupMenu
{
    CXMainWindow *fOwner;

  public:
    CXHistActionsPopup(CXMainWindow *owner) : TGPopupMenu(gClient->GetRoot()), fOwner(owner) {}
    void PlaceMenu(Int_t x, Int_t y, Bool_t stick_mode, Bool_t grab_pointer) override
    {
        fOwner->FillHistActionsMenu();
        TGPopupMenu::PlaceMenu(x, y, stick_mode, grab_pointer);
    }
};
} // namespace

CXMainWindow::CXMainWindow(const TGWindow *p, UInt_t w, UInt_t h) : TGMainFrame(p, w, h)
{
    loadingFuture = std::async(std::launch::async, &CXMainWindow::load_tkn_db, this);

    Init();
}

void CXMainWindow::Init()
{
    gClient->GetColorByName("red", CXred);
    gClient->GetColorByName("blue", CXblue);
    gClient->GetColorByName("black", CXblack);
    gClient->GetColorByName("green", CXgreen);
    gClient->GetColorByName("orange", CXorange);

    auto ccs = {"#5790fc", "#f89c20", "#e42536", "#964a8b", "#9c9ca1", "#7021dd", "#1845fb", "#ff5e02", "#c91f16", "#c849a9", "#adad7d", "#86c8dd", "#578dff", "#656364"};
    for (auto &col : ccs)
        fColorWheel.emplace_back(TColor::GetColor(col));

    auto *fHf = new TGHorizontalFrame(this, GetWidth(), GetHeight());

    //------- Menu -----------

    //----------------Menu File--------------------

    fMenuFile = new TGPopupMenu(gClient->GetRoot());
    fMenuFile->AddEntry("New Canvas", M_New_Canvas, nullptr, gClient->GetPicture("newcanvas.xpm"));
    fMenuFile->AddEntry("New multi-pad Canvas", M_New_MultiPad_Canvas, nullptr, gClient->GetPicture("multiple_pads.png"));
    fMenuFile->AddEntry("New Browser", M_New_Browser, nullptr, gClient->GetPicture("browser.xpm"));
    fMenuFile->AddEntry("Save Canvas as", M_Save_As, nullptr, gClient->GetPicture("bld_save.png"));
    fMenuFile->AddEntry("Save hist as", M_Save_Hist_As, nullptr, gClient->GetPicture("query_new.xpm"));
    fMenuFile->AddSeparator();
    fMenuFile->AddEntry("Exit", M_Exit, nullptr, gClient->GetPicture("bld_exit.png"));
    fMenuFile->Connect("Activated(Int_t)", "CXMainWindow", this, "HandleMenu(Int_t)");

    //----------------Menu View--------------------

    fMenuView = new TGPopupMenu(gClient->GetRoot());
    fMenuView->Connect("Activated(Int_t)", "CXMainWindow", this, "HandleMenu(Int_t)");

    fMenuView->AddEntry("Browse Files", M_FileListUtility, nullptr, gClient->GetPicture("ed_open.png"));
    //    fMenuView->CheckEntry(M_FileListUtility);
    IsFileListUtilityEnabled = true;

    fMenuView->AddEntry("Saved list", M_SavedList, nullptr, gClient->GetPicture("bld_listbox.xpm"));
    //    fMenuView->CheckEntry(M_SavedList);
    IsSavedListEnabled = true;

    fMenuView->AddEntry("Workspace manager", M_WSManager, nullptr, gClient->GetPicture("folders.png"));
    //    fMenuView->CheckEntry(M_SavedList);
    IsWSManagerEnabled = true;

    fMenuView->AddEntry("Analysis suite", M_SuiteManager, nullptr, gClient->GetPicture("levelscheme_t.png"));
    IsSuiteManagerEnabled = true;

    fMenuView->AddSeparator();

    fMenuView->AddEntry("Show editor", M_Editor, nullptr, gClient->GetPicture("bld_edit.png"));
    //    fMenuView->CheckEntry(M_Editor);
    IsEditorEnabled = true;

    //---------------- Menu Tools --------------------

    fMenuTools = new TGPopupMenu(gClient->GetRoot());

    fMenuTools->AddLabel("1D Tools...", gClient->GetPicture("h1_t.xpm"));
    fMenuTools->AddSeparator();

    fMenuTools->AddEntry("ENSDF reader", M_LSPlayerUtility, nullptr, gClient->GetPicture("levelscheme_t.png"));

    IsLSPlayerToolEnabled = true;

    fMenuTools->AddEntry("Peak fitter", M_Hist1DPlayer, nullptr, gClient->GetPicture("FitTool.xpm"));
    IsHist1DPlayerEnabled = true;

    fMenuTools->AddEntry("Energy calibration", M_Hist1DCalib, nullptr, gClient->GetPicture("calib.png"));
    IsHist1DCalibPlayerEnabled = true;

    fMenuTools->AddEntry("Efficiency fit", M_HistEffFit, nullptr, gClient->GetPicture("efficiency.png"));
    IsHistEffFitPlayerEnabled = true;

    fMenuTools->AddEntry("Background player", M_BkdUtility, nullptr, gClient->GetPicture("h1_t.xpm"));
    IsBkdUtilityEnabled = true;

    fMenuTools->AddEntry("Angular correlations", M_AngCorrPlayer, nullptr, gClient->GetPicture("angcorr.png"));
    IsAngCorrPlayerEnabled = true;

    fMenuTools->AddSeparator();
    fMenuTools->AddLabel("2D Tools...", gClient->GetPicture("h2_t.xpm"));
    fMenuTools->AddSeparator();

    fMenuTools->AddEntry("GxG standard", M_Hist2DPlayer, nullptr, gClient->GetPicture("h2_t.xpm"));
    IsHist2DPlayerEnabled = true;

    fMenuTools->AddEntry("GxG radware's style", M_Rad2DPlayer, nullptr, gClient->GetPicture("rw3.gif"));
    IsRad2DPlayerEnabled = true;

    fMenuTools->AddSeparator();
    fMenuTools->AddLabel("3D Tools...", gClient->GetPicture("h3_t.xpm"));
    fMenuTools->AddSeparator();

    fMenuTools->AddEntry("GxGxG radware's style", M_RadCubePlayer, nullptr, gClient->GetPicture("rw3.gif"));
    IsRadCubePlayerEnabled = true;

    fMenuTools->AddSeparator();
    fMenuTools->AddLabel("Others...");
    fMenuTools->AddSeparator();

    fMenuTools->AddEntry("Gamma search", M_GammaSearch, nullptr, gClient->GetPicture("ed_find.png"));
    fMenuTools->AddEntry("Nuclear Chart", M_NucChart, nullptr, gClient->GetPicture("app-map-icon.png"));

    fMenuTools->Connect("Activated(Int_t)", "CXMainWindow", this, "HandleMenu(Int_t)");

    //---------------- Menu Options --------------------

    fMenuOptions = new TGPopupMenu(gClient->GetRoot());
    fMenuOptions->AddEntry("Show Stats", M_ShowStats, nullptr, gClient->GetPicture("stats.png"));
    fMenuOptions->AddEntry("Show Title", M_ShowTitle, nullptr, gClient->GetPicture("eve_text.gif"));

    gStyle->SetOptTitle(1);
    gStyle->SetOptStat(0);

    fMenuOptions->Connect("Activated(Int_t)", "CXMainWindow", this, "HandleMenu(Int_t)");

    //---------------- Menu Histogram Actions --------------------
    // the right-click menu of the histogram shown in the selected pad, rebuilt each time it opens

    fMenuHistActions = new CXHistActionsPopup(this);
    fMenuHistActions->Connect("Activated(Int_t)", "CXMainWindow", this, "HandleHistActions(Int_t)");
    fHistActionsToggles = new TList;
    fHistActionsToggles->SetOwner();

    fMenuBar = new TGMenuBar(this, 1, 1, kHorizontalFrame);
    this->AddFrame(fMenuBar, new TGLayoutHints(kLHintsExpandX));
    fMenuBar->AddPopup("File", fMenuFile, new TGLayoutHints(kLHintsTop | kLHintsLeft, 0, 4, 0, 0));
    fMenuBar->AddPopup("View", fMenuView, new TGLayoutHints(kLHintsTop | kLHintsLeft, 0, 4, 0, 0));
    fMenuBar->AddPopup("Tools", fMenuTools, new TGLayoutHints(kLHintsTop | kLHintsLeft, 0, 4, 0, 0));
    fMenuBar->AddPopup("Options", fMenuOptions, new TGLayoutHints(kLHintsTop | kLHintsLeft, 0, 4, 0, 0));
    fMenuBar->AddPopup("Histogram Actions", fMenuHistActions, new TGLayoutHints(kLHintsTop | kLHintsLeft, 0, 4, 0, 0));

    auto *fline = new TGHorizontal3DLine(this);
    AddFrame(fline, new TGLayoutHints(kLHintsExpandX));

    //    //////////////////******************** partie gauche ********************////////////////////////////////

    fTGCanvas = new TGCanvas(fHf, 10, 10, kFixedWidth);
    fHf->AddFrame(fTGCanvas, new TGLayoutHints(kLHintsLeft | kLHintsExpandY));

    auto *VFrame = new TGVerticalFrame(fTGCanvas->GetViewPort());
    fTGCanvas->SetContainer(VFrame);

    fTGCanvas->Resize(GetWidth() * 0.23, GetHeight());

    fMainTab = new TGTab(VFrame);
    VFrame->AddFrame(fMainTab, new TGLayoutHints(kLHintsTop | kLHintsLeft | kLHintsExpandX | kLHintsExpandY, 0, 4, 0, 0));
    fMainTab->Connect("CloseTab(Int_t)", "CXMainWindow", this, "CloseToolsTab(Int_t)");

    TString Name;

    Name = "Saved List";
    fSavedListTab = fMainTab->AddTab(Name);
    fSavedList = new CXSavedList(fSavedListTab, 10, 10);
    fSavedList->SetMainWindow(this);
    fSavedList->SetName(Name);
    fSavedListTab->AddFrame(fSavedList, new TGLayoutHints(kLHintsTop | kLHintsLeft | kLHintsExpandX | kLHintsExpandY, 0, 4, 0, 0));
    ToggleTab(IsSavedListEnabled, fSavedListTab, Name);

    Name = "WS Manager";
    fWSManagerTab = fMainTab->AddTab(Name);
    fWSManager = new CXWSManager(fWSManagerTab, 10, 10);
    fWSManager->SetMainWindow(this);
    fWSManager->SetName(Name);
    fWSManagerTab->AddFrame(fWSManager, new TGLayoutHints(kLHintsTop | kLHintsLeft | kLHintsExpandX | kLHintsExpandY, 0, 4, 0, 0));
    ToggleTab(IsWSManagerEnabled, fWSManagerTab, Name);

    Name = "Analysis Suite";
    fSuiteManagerTab = fMainTab->AddTab(Name);
    fSuiteManager = new CXSuiteManager(fSuiteManagerTab, 10, 10);
    fSuiteManager->SetMainWindow(this);
    fSuiteManager->SetName(Name);
    fSuiteManagerTab->AddFrame(fSuiteManager, new TGLayoutHints(kLHintsTop | kLHintsLeft | kLHintsExpandX | kLHintsExpandY, 0, 4, 0, 0));
    ToggleTab(IsSuiteManagerEnabled, fSuiteManagerTab, Name);

    Name = "Bkgd Player";
    fBkdToolTab = fMainTab->AddTab(Name);
    fBkdSubtract = new CXBgdUtility(fBkdToolTab, 10, 10);
    fBkdSubtract->SetMainWindow(this);
    fBkdSubtract->SetName(Name);
    fBkdToolTab->AddFrame(fBkdSubtract, new TGLayoutHints(kLHintsTop | kLHintsLeft | kLHintsExpandX | kLHintsExpandY, 0, 4, 0, 0));
    ToggleTab(IsBkdUtilityEnabled, fBkdToolTab, Name);

    Name = "1D Player";
    fHist1DPlayerTab = fMainTab->AddTab(Name);
    fHist1DPlayer = new CXHist1DPlayer(fHist1DPlayerTab, 10, 10);
    fHist1DPlayer->SetMainWindow(this);
    fHist1DPlayer->SetName(Name);
    fHist1DPlayerTab->AddFrame(fHist1DPlayer, new TGLayoutHints(kLHintsTop | kLHintsLeft | kLHintsExpandX | kLHintsExpandY, 0, 4, 0, 0));
    ToggleTab(IsHist1DPlayerEnabled, fHist1DPlayerTab, Name);

    Name = "1D Calib";
    fHist1DCalibTab = fMainTab->AddTab(Name);
    fHist1DCalib = new CXHist1DCalib(fHist1DCalibTab, 10, 10);
    fHist1DCalib->SetMainWindow(this);
    fHist1DCalib->SetName(Name);
    fHist1DCalibTab->AddFrame(fHist1DCalib, new TGLayoutHints(kLHintsTop | kLHintsLeft | kLHintsExpandX | kLHintsExpandY, 0, 4, 0, 0));
    ToggleTab(IsHist1DCalibPlayerEnabled, fHist1DCalibTab, Name);

    Name = "Efficiency fit";
    fHistEffFitTab = fMainTab->AddTab(Name);
    fHistEffFit = new CXFitEfficiency(fHistEffFitTab, 10, 10);
    fHistEffFit->SetMainWindow(this);
    fHistEffFit->SetName(Name);
    fHistEffFitTab->AddFrame(fHistEffFit, new TGLayoutHints(kLHintsTop | kLHintsLeft | kLHintsExpandX | kLHintsExpandY, 0, 4, 0, 0));
    ToggleTab(IsHistEffFitPlayerEnabled, fHistEffFitTab, Name);

    Name = "AngCorr";
    fAngCorrPlayerTab = fMainTab->AddTab(Name);
    fAngCorrPlayer = new CXAngCorrPlayer(fAngCorrPlayerTab, 10, 10);
    fAngCorrPlayer->SetMainWindow(this);
    fAngCorrPlayer->SetName(Name);
    fAngCorrPlayerTab->AddFrame(fAngCorrPlayer, new TGLayoutHints(kLHintsTop | kLHintsLeft | kLHintsExpandX | kLHintsExpandY, 0, 4, 0, 0));
    ToggleTab(IsAngCorrPlayerEnabled, fAngCorrPlayerTab, Name);

    Name = "2D Player";
    fHist2DPlayerTab = fMainTab->AddTab(Name);
    fHist2DPlayer = new CXHist2DPlayer(fHist2DPlayerTab, 10, 10, this);
    fHist2DPlayer->SetName(Name);
    fHist2DPlayerTab->AddFrame(fHist2DPlayer, new TGLayoutHints(kLHintsTop | kLHintsLeft | kLHintsExpandX | kLHintsExpandY, 0, 4, 0, 0));
    ToggleTab(IsHist2DPlayerEnabled, fHist2DPlayerTab, Name);

    Name = "Rad2D Player";
    fRad2DPlayerTab = fMainTab->AddTab(Name);
    fRad2DPlayer = new CXRad2DPlayer(fRad2DPlayerTab, 10, 10, this);
    fRad2DPlayer->SetName(Name);
    fRad2DPlayerTab->AddFrame(fRad2DPlayer, new TGLayoutHints(kLHintsTop | kLHintsLeft | kLHintsExpandX | kLHintsExpandY, 0, 4, 0, 0));
    ToggleTab(IsRad2DPlayerEnabled, fRad2DPlayerTab, Name);

    Name = "RadCube Player";
    fRadCubePlayerTab = fMainTab->AddTab(Name);
    fRadCubePlayer = new CXRadCubePlayer(fRadCubePlayerTab, 10, 10, this);
    fRadCubePlayer->SetMainWindow(this);
    fRadCubePlayer->SetName(Name);
    fRadCubePlayerTab->AddFrame(fRadCubePlayer, new TGLayoutHints(kLHintsTop | kLHintsLeft | kLHintsExpandX | kLHintsExpandY, 0, 4, 0, 0));
    ToggleTab(IsRadCubePlayerEnabled, fRadCubePlayerTab, Name);

    Name = "LS Player";
    fLSPlayerToolTab = fMainTab->AddTab(Name);
    fLSPlayerTool = new CXGuiENSDFPlayer(fLSPlayerToolTab, 10, 10);
    fLSPlayerTool->SetMainWindow(this);
    fLSPlayerTool->SetName(Name);
    fLSPlayerToolTab->AddFrame(fLSPlayerTool, new TGLayoutHints(kLHintsTop | kLHintsLeft | kLHintsExpandX | kLHintsExpandY, 0, 4, 0, 0));
    ToggleTab(IsLSPlayerToolEnabled, fLSPlayerToolTab, Name);

    Name = "Files";
    fFileListTab = fMainTab->AddTab(Name);
    fFileList = new CXFileList(fFileListTab, GetWidth(), GetHeight());
    fFileList->SetMainWindow(this);
    fFileList->SetName(Name);
    fFileListTab->AddFrame(fFileList, new TGLayoutHints(kLHintsTop | kLHintsLeft | kLHintsExpandX | kLHintsExpandY, 0, 4, 0, 0));
    fMainTab->GetTabTab(ToolTabLabel(fFileList->GetName()))->ShowClose();
    ToggleTab(IsFileListUtilityEnabled, fFileListTab, fFileList->GetName());

    //    //////////////////******************** partie droite ********************////////////////////////////////

    fSplitter = new TGVFileSplitter(fHf, 2, 2);
    fSplitter->SetFrame(fTGCanvas, kTRUE);
    fHf->AddFrame(fSplitter, new TGLayoutHints(kLHintsLeft | kLHintsExpandY));
    fSplitter->Connect("LayoutHeader(TGFrame *)", "CXMainWindow", this, "DoRefresh()");

    fVFRight = new TGVerticalFrame(fHf, 10, 10);
    fHf->AddFrame(fVFRight, new TGLayoutHints(kLHintsRight | kLHintsExpandX | kLHintsExpandY));

    fListOfCanvases = new TList();

    fCanvasTab = new TGTab(fVFRight);
    fCanvasTab->Connect("CloseTab(Int_t)", "CXMainWindow", this, "CloseCanvasTab(Int_t)");
    fCanvasTab->Connect("Selected(Int_t)", "CXMainWindow", this, "DoTab(Int_t)");
    fVFRight->AddFrame(fCanvasTab, new TGLayoutHints(kLHintsTop | kLHintsLeft | kLHintsExpandX | kLHintsExpandY, 5, 5, 5, 5));

    NewTab();
    DoTab();

    //------- Editor -----------
    fEditorTab = fMainTab->AddTab("Editor");
    fEditorTab->SetEditable();
    fEditor = TVirtualPadEditor::LoadEditor();
    fEditor->SetGlobal(kFALSE);
    fEditorTab->SetEditable(kFALSE);
    ToggleTab(IsEditorEnabled, fEditorTab, "Editor");

    // status bar
    array<Int_t, 4> parts{15, 30, 10, 45};
    fStatusBar = new TGStatusBar(fVFRight, 50, 10, kHorizontalFrame);
    fStatusBar->SetParts(parts.data(), 4);
    fStatusBar->Draw3DCorner(kFALSE);
    fStatusBar->SetLayoutBroken(true);
    fVFRight->AddFrame(fStatusBar, new TGLayoutHints(kLHintsBottom | kLHintsLeft | kLHintsExpandX, 0, 0, 2, 0));

    AddFrame(fHf, new TGLayoutHints(kLHintsRight | kLHintsExpandX | kLHintsExpandY));

    UpdateContextMenus();

    // What to clean up in destructor
    SetCleanup(kDeepCleanup);

    // Set a name to the main frame
    SetWindowName("Cubix Spectra Player");
    SetIconPixmap("logo_minimal.png");
    SetIconName("Cubix");

    MapSubwindows();
    Layout();
    Resize(GetDefaultSize());
    MapWindow();

    // To remove a remanent display of the editor...
    ToggleTab(IsEditorEnabled, fEditorTab, "Editor");
    ToggleTab(IsEditorEnabled, fEditorTab, "Editor");

    gSystem->ProcessEvents();

    ToggleTab(IsFileListUtilityEnabled, fFileListTab, fFileList->GetName());

    fListOfSavedGates = new TList;
    fListOfSavedGates->SetOwner();
    fListOfSavedGates->SetName("ListOfGates");

    TH1::AddDirectory(kFALSE);

    // HandleMenu(M_AngCorrPlayer);
}

CXMainWindow::~CXMainWindow() = default;

void CXMainWindow::HandleMovement(Int_t EventType, Int_t EventX, Int_t EventY, TObject *selected)
{
    SetPalette();

    fSelectedPad = fCanvas->GetClickSelectedPad();
    // a click in a pad: its suite markers are redrawn if the suite changed since they were drawn (nothing to do
    // otherwise; not when a marker itself is clicked, it is handling the event)
    if (EventType == kButton1Down && fSelectedPad && fSuiteManager && !(selected && selected->InheritsFrom("CXSuiteMarker")))
    {
        fSuiteManager->RefreshStaleMarkers(fSelectedPad);
        fSelectedPad->Update();
    }

    if (gPad && selected != nullptr)
    {
        const char *text0, *text1, *text3;
        char text2[50];
        text0 = selected->ClassName();
        SetStatusText(text0, 0);

        TString Name = selected->GetName();
        if (Name == "")
            Name = "NoName";
        TString Title = selected->GetTitle();
        if (Title == "")
            Title = "NoTitle";

        text1 = Form("%s:%s", Name.Data(), Title.Data());
        SetStatusText(text1, 1);

        if (fCanvas->GetCrosshair() == 1 && (selected->InheritsFrom("TFrame") || selected->InheritsFrom("TH1") || selected->InheritsFrom("CXCanvas") || selected->InheritsFrom("TPad")))
        {
            if (EventType == kButton2)
            {
                fRefX = gPad->AbsPixeltoX(EventX);
                fRefY = gPad->AbsPixeltoY(EventY);
            }
            if (EventType == kButton1)
            {
                fRefX = 0;
                fRefY = 0;
            }
        }

        if (EventType == kKeyPress)
            snprintf(text2, sizeof(text2), "%c", (char)EventY);
        else
            snprintf(text2, sizeof(text2), "%.2f,%.2f", gPad->AbsPixeltoX(EventX) - fRefX, gPad->AbsPixeltoY(EventY) - fRefY);
        SetStatusText(text2, 2);

        text3 = selected->GetObjectInfo(EventX, EventY);
        SetStatusText(text3, 3);
    }

    //    if (EventType == kButton1Down)
    //    {
    //        if(fMainTab->GetCurrentTab() == fMainTab->GetTabTab("Editor")) fMainTab->CloseTab(fMainTab->GetCurrent());
    //    }

    /// Recuperation de la derniere position de la souris

    if (EventType == kMouseMotion)
    {
        fCanvas->AbsPixeltoXY(EventX, EventY, fLastXPosition, fLastYPosition);
    }
    if (EventType == kKeyPress)
    {

        // c
        if ((EKeySym)EventY == kKey_c && !fCTRL)
        {
            if (selected && selected->InheritsFrom(TH1::Class()))
            {
                int current_color = ((TH1 *)selected)->GetLineColor();

                auto it = std::find(fColorWheel.begin(), fColorWheel.end(), current_color);
                if (it == fColorWheel.end())
                {
                    ((TH1 *)selected)->SetLineColor(*fColorWheel.begin());
                }
                else
                {
                    int position = (std::distance(fColorWheel.begin(), it) + 1) % fColorWheel.size();
                    ((TH1 *)selected)->SetLineColor(fColorWheel.at(position));
                }

                gPad->Modified();
                gPad->Update();
            }
            else
            {
                fHist1DPlayer->ClearFits();
                fHist1DPlayer->PeakSearchClear();
            }
        }

        if ((EKeySym)EventY == kKey_f && (EKeySym)fLastEventY == kKey_l && !fCTRL)
        {
            fHist1DPlayer->LastFit();
        }
        else if ((EKeySym)EventY == kKey_f && !fCTRL)
        {
            if (IsHist1DPlayerEnabled == false)
                ToggleTab(IsHist1DPlayerEnabled, fHist1DPlayerTab, fHist1DPlayer->GetName());
            fMainTab->SetTab(ToolTabLabel(fHist1DPlayer->GetName()));

            fHist1DPlayer->NewFit();
        }
        else if ((EKeySym)EventY == kKey_f && fCTRL)
        {
            fHist1DPlayer->DoFit();
            fCanvas->Update();
        }

        if ((EKeySym)EventY == kKey_s && !fCTRL)
        {
            fHist1DPlayer->PeakSearchClear();
            fHist1DPlayer->PeakSearch();
        }
        if ((EKeySym)EventY == kKey_a && fCTRL)
        {
            if (IsHist1DCalibPlayerEnabled == false)
                ToggleTab(IsHist1DCalibPlayerEnabled, fHist1DCalibTab, fHist1DCalib->GetName());
            fMainTab->SetTab(ToolTabLabel(fHist1DCalib->GetName()));
            fHist1DCalib->Calibrate();
        }
        if ((EKeySym)EventY == kKey_n && !fCTRL)
        {
            NewTab();
        }
        if ((EKeySym)EventY == kKey_N && !fCTRL)
        {
            HandleMenu(M_New_MultiPad_Canvas);
        }
        if ((EKeySym)EventY == kKey_S && !fCTRL && selected && (selected->InheritsFrom("TH1") || selected->InheritsFrom("TGraph") || selected->InheritsFrom("TF1")))
        {
            AddToStoredSpectra(selected);
        }
        if ((EKeySym)EventY == kKey_r && !fCTRL && selected && (selected->InheritsFrom(CXArrowBox::Class())))
        {
            ((CXArrowBox *)selected)->Clean();
            selected = nullptr; // deleted together with its arrow
        }
        if ((EKeySym)EventY == kKey_z)
        {
            // save range
            TFrame *frame = gPad->GetFrame();
            fSavedRangeXMin = frame->GetX1();
            fSavedRangeXMax = frame->GetX2();
            gbash_color->InfoMessage(Form("Saved range: [ %d ; %d ]", (int)fSavedRangeXMin, (int)fSavedRangeXMax));
        }
        if ((EKeySym)EventY == kKey_Z)
        {
            // apply save range
            TH1 *hist = GetHisto();
            if (hist && (fSavedRangeXMin != fSavedRangeXMax))
            {
                hist->GetXaxis()->SetRangeUser(fSavedRangeXMin, fSavedRangeXMax);
                gPad->Modified();
                gPad->Update();
            }
        }
    }

    /// Don't work with the touch pad
    //    if(EventType == kMouseMotion && fLastEventType == kButton1Up && EventX==fLastEventX && EventY==fLastEventY ) //equivalent to escape
    //    {
    //        if(fHist1DPlayer->IsCurrentFit())
    //            fHist1DPlayer->EndFit();
    //    }

    fLastEventType = EventType;
    fLastEventX = EventX;
    fLastEventY = EventY;
    fLastSelected = selected;
}

void CXMainWindow::SetStatusText(const char *txt, Int_t pi)
{
    // Set text in status bar.
    if (fStatusBar != nullptr)
        fStatusBar->SetText(txt, pi);
}

void CXMainWindow::CloseToolsTab(Int_t tabnr)
{
    TGTabElement *tab = fMainTab->GetTabTab(tabnr);
    if (tab)
        ToggleToolTab(tab->GetText()->Data());
}

void CXMainWindow::ToggleToolTab(const TString &label)
{
    const TString Name = ToolTabName(label); // the panel name (a tab label or a name of an older session file)
    if (Name == fFileList->GetName())
        ToggleTab(IsFileListUtilityEnabled, fFileListTab, Name);
    else if (Name == fLSPlayerTool->GetName())
        ToggleTab(IsLSPlayerToolEnabled, fLSPlayerToolTab, Name);
    else if (Name == fHist1DPlayer->GetName())
        ToggleTab(IsHist1DPlayerEnabled, fHist1DPlayerTab, Name);
    else if (Name == fHist1DCalib->GetName())
        ToggleTab(IsHist1DCalibPlayerEnabled, fHist1DCalibTab, Name);
    else if (Name == fHistEffFit->GetName())
        ToggleTab(IsHistEffFitPlayerEnabled, fHistEffFitTab, Name);
    else if (Name == fAngCorrPlayer->GetName())
        ToggleTab(IsAngCorrPlayerEnabled, fAngCorrPlayerTab, Name);
    else if (Name == fHist2DPlayer->GetName())
        ToggleTab(IsHist2DPlayerEnabled, fHist2DPlayerTab, Name);
    else if (Name == fRad2DPlayer->GetName())
        ToggleTab(IsRad2DPlayerEnabled, fRad2DPlayerTab, Name);
    else if (Name == fRadCubePlayer->GetName())
        ToggleTab(IsRadCubePlayerEnabled, fRadCubePlayerTab, Name);
    else if (Name == "Editor")
        ToggleTab(IsEditorEnabled, fEditorTab, Name);
    else if (Name == fBkdSubtract->GetName())
        ToggleTab(IsBkdUtilityEnabled, fBkdToolTab, Name);
    else if (Name == fSavedList->GetName())
        ToggleTab(IsSavedListEnabled, fSavedListTab, Name);
    else if (Name == fWSManager->GetName())
        ToggleTab(IsWSManagerEnabled, fWSManagerTab, Name);
    else if (Name == fSuiteManager->GetName())
        ToggleTab(IsSuiteManagerEnabled, fSuiteManagerTab, Name);
}

void CXMainWindow::CloseTab(TGTab *tab, Int_t tabnr)
{
    if (tab != fCanvasTab)
        return;

    if (fListOfCanvases->GetEntries() <= 1)
    {
        gbash_color->WarningMessage("The last canvas tab cannot be closed");
        return;
    }

    auto *canvas = dynamic_cast<CXCanvas *>(fListOfCanvases->At(tabnr));
    TGCompositeFrame *container = tab->GetTabContainer(tabnr);
    if (canvas == nullptr || container == nullptr)
        return;

    // Fits keep pointers to the pads of this canvas: remove them while the pads still exist
    if (fHist1DPlayer)
        fHist1DPlayer->ClearFitsOfCanvas(canvas);

    // Unregister the canvas before RemoveTab(): it emits Selected(), which runs DoTab()
    fListOfCanvases->RemoveAt(tabnr);
    if (fSelectedPad && fSelectedPad->GetCanvas() == canvas)
        fSelectedPad = nullptr;
    if (fCanvas == canvas)
        fCanvas = nullptr;
    if (auto *ged = dynamic_cast<TGedEditor *>(fEditor))
        ged->SetCanvas(nullptr);

    tab->RemoveTab(tabnr, kFALSE);

    // Delete the toolbar and the embedded canvas, which deletes the CXCanvas. Drawn objects are deleted only if
    // they carry kCanDelete: the others (workspace, file reader, ...) belong to someone else.
    for (TObject *o : *container->GetList())
    {
        auto *el = (TGFrameElement *)o;
        if (el->fFrame == fToolBar)
            fToolBar = nullptr;
        if (el->fFrame == fRootCanvas)
            fRootCanvas = nullptr;
    }
    container->Cleanup();
    container->DestroyWindow();
    delete container;

    if (fCanvas == nullptr)
        DoTab(fCanvasTab->GetCurrent());
}

void CXMainWindow::RefreshTitles(TCanvas *canvas)
{
    // ROOT sizes a histogram's title box when it is first painted, and keeps that box. A canvas restored in a tab that
    // was not shown yet was painted before it had its size: the box (and its auto-sized text) came out far too big.
    // Removing it makes the next paint build it again, now with the real size of the canvas.
    if (canvas == nullptr || fStaleTitles.erase(canvas) == 0)
        return;
    std::function<void(TVirtualPad *)> clean = [&](TVirtualPad *pad) {
        TList *list = pad->GetListOfPrimitives();
        while (TObject *title = list->FindObject("title"))
        {
            list->Remove(title);
            delete title;
        }
        for (TObject *o : *list)
            if (auto *sub = dynamic_cast<TVirtualPad *>(o))
                clean(sub);
        pad->Modified();
    };
    clean(canvas);
}

void CXMainWindow::RefreshShownTitles()
{
    if (fCanvas == nullptr || fStaleTitles.count(fCanvas) == 0)
        return;
    RefreshTitles(fCanvas);
    fCanvas->Update();
}

void CXMainWindow::DoTab(Int_t tabnr)
{
    auto *canvas = dynamic_cast<CXCanvas *>(fListOfCanvases->At(tabnr));
    if (canvas == nullptr)
        return; // tab being closed, or out of sync with the list of canvases
    fCanvas = canvas;
    fSelectedPad = fCanvas->cd();
    if (fCanvas->GetUniqueID() == 666)
        fSelectedPad = fCanvas->cd(1);
    fCanvas->SetSelectedPad((TPad *)fSelectedPad);
    RefreshTitles(fCanvas);
    // suite markers drawn before the last change of the suite (a fit saved in another tab...)
    if (fSuiteManager) fSuiteManager->RefreshStaleMarkers(fCanvas);
    fCanvas->Update();

    //------- Editor -----------
    if (fEditorTab != nullptr)
    {
        // Re-target the editor: deleting it would leave a dangling frame element in fEditorTab
        if (auto *ged = dynamic_cast<TGedEditor *>(fEditor))
        {
            ged->SetCanvas(fCanvas);
            ged->SetModel(fSelectedPad, fSelectedPad, kButton1Down, kTRUE);
        }
    }

    TString name = fCanvasTab->GetTabTab(tabnr)->GetText()->Data();

    if (name.BeginsWith("RadCube"))
    {
        if (IsRadCubePlayerEnabled)
            fMainTab->SetTab(ToolTabLabel(fRadCubePlayer->GetName()));
        else
            ToggleTab(IsRadCubePlayerEnabled, fRadCubePlayerTab, fRadCubePlayer->GetName());
    }
    else if (name.BeginsWith("RadGG"))
    {
        if (IsRad2DPlayerEnabled)
            fMainTab->SetTab(ToolTabLabel(fRad2DPlayer->GetName()));
        else
            ToggleTab(IsRad2DPlayerEnabled, fRad2DPlayerTab, fRad2DPlayer->GetName());
    }
    else if (name.BeginsWith("GxG"))
    {
        if (IsHist2DPlayerEnabled)
            fMainTab->SetTab(ToolTabLabel(fHist2DPlayer->GetName()));
        else
            ToggleTab(IsHist2DPlayerEnabled, fHist2DPlayerTab, fHist2DPlayer->GetName());
    }
}

void CXMainWindow::NewTab(Int_t px, Int_t py, const TString &name)
{
    TString TabName = Form("Canvas %d", fCanvasTab->GetNumberOfTabs());
    if (px > 1 || py > 1)
        TabName = Form("MultiPad %d", fCanvasTab->GetNumberOfTabs());
    if (name != "")
        TabName = name;

    while (fCanvasTab->GetTabTab(TabName))
    {
        TObjArray *arr = TabName.Tokenize("_");
        TString last = arr->Last()->GetName();
        delete arr;

        if (last.IsDigit())
        {
            Int_t n = last.Atoi();
            TabName.ReplaceAll(Form("_%d", n), Form("_%d", n + 1));
        }
        else
        {
            TabName.Append("_2");
        }
    }

    TGCompositeFrame *atab = fCanvasTab->AddTab(TabName);
    fCanvasTab->GetTabTab(TabName)->ShowClose();

    fToolBar = new CXGuiToolbar(atab, 60, 20, kHorizontalFrame);

    atab->AddFrame(fToolBar, new TGLayoutHints(kLHintsTop | kLHintsExpandX));

    fRootCanvas = new TRootEmbeddedCanvas("ec1", atab);
    atab->AddFrame(fRootCanvas, new TGLayoutHints(kLHintsTop | kLHintsLeft | kLHintsExpandX | kLHintsExpandY, 5, 5, 5, 5));
    Int_t canvasid = fRootCanvas->GetCanvasWindowId();
    delete fRootCanvas->GetCanvas();
    fCanvas = new CXCanvas(TabName.Copy().ReplaceAll(" ", "_"), 10, 10, canvasid);
    fCanvas->SetMainWindow(this);
    fListOfCanvases->Add(fCanvas);
    fCanvas->ToggleToolBar();
    fRootCanvas->AdoptCanvas(fCanvas);
    //    fRootCanvas->GetContainer()->Connect("ProcessedEvent(Event_t*)", "CXMainWindow", this, "ProcessedKeyEvent(Event_t*)");
    fRootCanvas->GetClient()->Connect("ProcessedEvent(Event_t *, Window_t)", "CXMainWindow", this, "ProcessedKeyEvent(Event_t*)");

    fCanvas->SetRightMargin(0.03);
    fCanvas->SetBottomMargin(0.09);
    fCanvas->SetLeftMargin(0.09);
    fCanvas->SetTopMargin(0.04);

    fCanvas->Connect("ProcessedEvent(Int_t, Int_t, Int_t, TObject*)", "CXMainWindow", this, "HandleMovement(Int_t,Int_t,Int_t, TObject*)");

    if (px * py > 1)
    {
        if (!TabName.BeginsWith("MultiPad"))
            fCanvas->SetUniqueID(666);
        fCanvas->cd();
        fCanvas->Divide(px, py, 0.001, 0.001);
        fCanvas->Update();

        for (int i = 0; i < px * py; i++)
        {
            TVirtualPad *pad = fCanvas->GetPad(i + 1);
            pad->cd();
            pad->SetLeftMargin(0.06);
            if (px > 1)
            {
                pad->SetLeftMargin(0.06 * px * 0.85);
                pad->SetLeftMargin(0.05 * px * 0.85);
            }
            // pad->SetRightMargin(fCanvas->GetRightMargin());
            pad->SetBottomMargin(fCanvas->GetBottomMargin());
            if (py > 1)
                pad->SetBottomMargin(fCanvas->GetBottomMargin() * py * 0.7);
            pad->SetTopMargin(fCanvas->GetTopMargin());
            pad->DrawFrame(0, 0, 1, 1);
            pad->Update();
            pad->SetBit(TPad::kCannotMove);
            pad->GetFrame()->SetBit(TObject::kCannotPick);
        }

        fCanvas->SetClickSelectedPad((TPad *)fCanvas->GetPad(1));
        fSelectedPad = (TPad *)fCanvas->GetPad(1);
    }
    else
    {
        fCanvas->DrawFrame(0, 0, 1, 1);
        fCanvas->SetClickSelectedPad((TPad *)fCanvas);
        fSelectedPad = (TPad *)fCanvas;
    }

    fCanvas->SetNPads(px * py);

    fCanvas->Update();
    fCanvas->SetPickable(false);

    fCanvasTab->SetTab(fCanvasTab->GetNumberOfTabs() - 1);

    fToolBar->SetCanvas(fCanvas);

    fCanvasTab->MapSubwindows();
    fCanvasTab->Layout();
}

void CXMainWindow::HandleMenu(Int_t id)
{
    // Handle menu items.
    switch (id)
    {
    case M_New_Canvas:
        NewTab();
        break;
    case M_New_MultiPad_Canvas:
    {
        TString px = "1", py = "2";
        CXDialogBox *diag = new CXDialogBox(this->GetMainFrame(), "New multi pad canvas:");
        diag->Add("NX", px);
        diag->Add("NY", py);
        diag->Popup();
        NewTab(px.Atoi(), py.Atoi());
        break;
    }
    case M_New_Browser:
        new TBrowser;
        break;
    case M_Save_As:
        fCanvas->SaveCanvasAs();
        break;
    case M_Save_Hist_As:
        SaveHistTo();
        break;
    case M_Exit:
        CloseWindow();
        break;
    case M_Editor:
        ToggleTab(IsEditorEnabled, fEditorTab, "Editor");
        break;
    case M_BkdUtility:
        ToggleTab(IsBkdUtilityEnabled, fBkdToolTab, fBkdSubtract->GetName());
        break;
    case M_SavedList:
        ToggleTab(IsSavedListEnabled, fSavedListTab, fSavedList->GetName());
        break;
    case M_WSManager:
        ToggleTab(IsWSManagerEnabled, fWSManagerTab, fWSManager->GetName());
        break;
    case M_SuiteManager:
        ToggleTab(IsSuiteManagerEnabled, fSuiteManagerTab, fSuiteManager->GetName());
        break;
    case M_Hist1DPlayer:
        ToggleTab(IsHist1DPlayerEnabled, fHist1DPlayerTab, fHist1DPlayer->GetName());
        break;
    case M_Hist1DCalib:
        ToggleTab(IsHist1DCalibPlayerEnabled, fHist1DCalibTab, fHist1DCalib->GetName());
        break;
    case M_HistEffFit:
        ToggleTab(IsHistEffFitPlayerEnabled, fHistEffFitTab, fHistEffFit->GetName());
        break;
    case M_AngCorrPlayer:
    {
#ifdef HAS_MATHMORE
        ToggleTab(IsAngCorrPlayerEnabled, fAngCorrPlayerTab, fAngCorrPlayer->GetName());
        break;
#else
        gbash_color->ErrorMessage("ROOT needs to be compiled with mathmore to use the angular correlations utility");
        break;
#endif
    }
    case M_Hist2DPlayer:
        ToggleTab(IsHist2DPlayerEnabled, fHist2DPlayerTab, fHist2DPlayer->GetName());
        break;
    case M_Rad2DPlayer:
        ToggleTab(IsRad2DPlayerEnabled, fRad2DPlayerTab, fRad2DPlayer->GetName());
        break;
    case M_RadCubePlayer:
        ToggleTab(IsRadCubePlayerEnabled, fRadCubePlayerTab, fRadCubePlayer->GetName());
        break;
    case M_LSPlayerUtility:
        ToggleTab(IsLSPlayerToolEnabled, fLSPlayerToolTab, fLSPlayerTool->GetName());
        break;
    case M_FileListUtility:
        ToggleTab(IsFileListUtilityEnabled, fFileListTab, fFileList->GetName());
        break;
    case M_ShowStats:
        IsStatsShown = 1 - IsStatsShown;
        if (IsStatsShown)
        {
            fMenuOptions->CheckEntry(M_ShowStats);
            gStyle->SetOptStat(1000011);
        }
        else
        {
            fMenuOptions->UnCheckEntry(M_ShowStats);
            gStyle->SetOptStat(0);
        }
        RefreshPads();
        break;
    case M_ShowTitle:
        IsTitleShown = 1 - IsTitleShown;
        if (IsTitleShown)
        {
            fMenuOptions->CheckEntry(M_ShowTitle);
            gStyle->SetOptTitle(1);
        }
        else
        {
            fMenuOptions->UnCheckEntry(M_ShowTitle);
            gStyle->SetOptTitle(0);
        }
        RefreshPads();
        break;
    case M_GammaSearch:
        if (fGammaSearchWindow == nullptr)
        {
            //            wait();
            fGammaSearchWindow = new CXGammaSearch(gClient->GetRoot(), gClient->GetRoot(), 1200, 500, this);
        }
        else
            fGammaSearchWindow->MapRaised();
        break;
    case M_NucChart:
        if (fNucChartWindow == nullptr)
        {
            //            wait();
            fNucChartWindow = new CXNucChart(gClient->GetRoot(), gClient->GetRoot(), 1200, 550, this);
        }
        else
            fNucChartWindow->MapRaised();
        break;

        if (gPad != nullptr)
        {
            gPad->Modified();
            gPad->Update();
        }
        break;
    }
}

void CXMainWindow::ToggleTab(Bool_t &Enable, TGCompositeFrame *tab, const char *panel_name)
{
    const TString name = ToolTabLabel(panel_name); // text of the tab
    if (!Enable)
    {
        fMainTab->AddTab(name, tab);

        fMainTab->SetTab(name);
        fMainTab->GetTabTab(name)->ShowClose();

        if (tab != fEditorTab)
            tab->MapSubwindows();

        if (fMainTab->GetNumberOfTabs() > 3)
        {
            TString Name = ToolTabName(fMainTab->GetTabTab(0)->GetText()->GetString());

            if (Name == fFileList->GetName())
                ToggleTab(IsFileListUtilityEnabled, fFileListTab, Name);
            else if (Name == fLSPlayerTool->GetName())
                ToggleTab(IsLSPlayerToolEnabled, fLSPlayerToolTab, Name);
            else if (Name == fHist1DPlayer->GetName())
                ToggleTab(IsHist1DPlayerEnabled, fHist1DPlayerTab, Name);
            else if (Name == fHist1DCalib->GetName())
                ToggleTab(IsHist1DCalibPlayerEnabled, fHist1DCalibTab, Name);
            else if (Name == fHistEffFit->GetName())
                ToggleTab(IsHistEffFitPlayerEnabled, fHistEffFitTab, Name);
            else if (Name == fAngCorrPlayer->GetName())
                ToggleTab(IsAngCorrPlayerEnabled, fAngCorrPlayerTab, Name);
            else if (Name == fHist2DPlayer->GetName())
                ToggleTab(IsHist2DPlayerEnabled, fHist2DPlayerTab, Name);
            else if (Name == fRad2DPlayer->GetName())
                ToggleTab(IsRad2DPlayerEnabled, fRad2DPlayerTab, Name);
            else if (Name == fRadCubePlayer->GetName())
                ToggleTab(IsRadCubePlayerEnabled, fRadCubePlayerTab, Name);
            else if (Name == "Editor")
                ToggleTab(IsEditorEnabled, fEditorTab, Name);
            else if (Name == fBkdSubtract->GetName())
                ToggleTab(IsBkdUtilityEnabled, fBkdToolTab, Name);
            else if (Name == fSavedList->GetName())
                ToggleTab(IsSavedListEnabled, fSavedListTab, Name);
            else if (Name == fWSManager->GetName())
                ToggleTab(IsWSManagerEnabled, fWSManagerTab, Name);
            else if (Name == fSuiteManager->GetName())
                ToggleTab(IsSuiteManagerEnabled, fSuiteManagerTab, Name);
        }

        fMainTab->SetTab(name);

        // fMainTab->MapSubwindows();
        fMainTab->Layout();
        Layout(); // the new tab may need a wider sidebar
    }
    else
    {
        fMainTab->SetTab(name);
        fMainTab->RemoveTab(fMainTab->GetCurrent());
    }

    Enable = !Enable;

#ifdef USE_COCOA
    setDockIcon(Form("%s/icons/logo_minimal.png", getenv("CUBIX_SYS")));
#endif
}

void CXMainWindow::SaveCanvasAs()
{

    const char *SaveAsTypes[] = {
        "PDF", "*.pdf",
        "PostScript", "*.ps",
        "Encapsulated PostScript", "*.eps",
        "SVG", "*.svg",
        "TeX", "*.tex",
        "GIF", "*.gif",
        "ROOT macros", "*.C",
        "ROOT files", "*.root",
        "XML", "*.xml",
        "PNG", "*.png",
        "XPM", "*.xpm",
        "JPEG", "*.jpg",
        "TIFF", "*.tiff",
        "XCF", "*.xcf",
        "All files", "*",
        nullptr, nullptr};

    TString workdir = gSystem->WorkingDirectory();
    static TString dir(".");
    static Int_t typeidx = 0;
    static Bool_t overwr = kFALSE;
    TGFileInfo fi;
    fi.fFileTypes = SaveAsTypes;
    fi.fIniDir = StrDup(dir);
    fi.fFileTypeIdx = typeidx;
    fi.fOverwrite = overwr;
    new TGFileDialog(gClient->GetDefaultRoot(), gClient->GetDefaultRoot(), kFDSave, &fi);
    gSystem->ChangeDirectory(workdir.Data());
    if (!fi.fFilename)
        return;
    TString fn = fi.fFilename;
    dir = fi.fIniDir;
    typeidx = fi.fFileTypeIdx;
    overwr = fi.fOverwrite;

    if (!fn.EndsWith(fi.fFileTypes[1]))
        fn.Append(fi.fFileTypes[1]);

    fCanvas->SaveAs(fn);
}

namespace {
/// Width a frame needs so that none of its buttons, labels and fixed-size widgets is cut off.
/// ROOT's default sizes cannot be used: the cubix panels are fixed-width frames, and list views, text views or
/// canvases report their current width, which follows the sidebar. Here a widget that stretches with its row
/// (kLHintsExpandX) can shrink to nothing; rows add up their widgets, columns take the widest one.
UInt_t NeededWidth(TGFrame *frame, Bool_t expands)
{
    if (auto *composite = dynamic_cast<TGCompositeFrame *>(frame)) {
        const Bool_t row = dynamic_cast<TGHorizontalLayout *>(composite->GetLayoutManager()) != nullptr;
        UInt_t need = 0;
        TIter next(composite->GetList());
        while (auto *el = static_cast<TGFrameElement *>(next())) {
            if (!(el->fState & kIsVisible)) continue;
            UInt_t w = NeededWidth(el->fFrame, el->fLayout && (el->fLayout->GetLayoutHints() & kLHintsExpandX));
            if (el->fLayout) w += el->fLayout->GetPadLeft() + el->fLayout->GetPadRight();
            need = row ? need + w : TMath::Max(need, w);
        }
        need += 2 * composite->GetBorderWidth();
        if (dynamic_cast<TGGroupFrame *>(composite)) need += 8; // its frame line
        return need;
    }
    if (dynamic_cast<TGButton *>(frame) || dynamic_cast<TGLabel *>(frame))
        return frame->GetDefaultWidth(); // sized by their text or picture
    return expands ? 0 : frame->GetWidth(); // a widget given a size (a combo box, a number entry...) keeps it
}
} // namespace

void CXMainWindow::Layout()
{
    // The sidebar has a fixed width (set by the splitter): it never gets narrower than its open tabs need,
    // whatever the window size or splitter position. Wider is up to the user.
    if (fTGCanvas && fMainTab) {
        UInt_t need = 0;
        for (Int_t i = 0; i < fMainTab->GetNumberOfTabs(); ++i) need = TMath::Max(need, NeededWidth(fMainTab->GetTabContainer(i), kTRUE));
        // around the tab contents: the tab frame (2 px a side), the tab's right padding (4 px), the sidebar border and
        // its scroll bar. Not measured from the frames: DoRefresh shrinks the tab before laying out.
        need += 2 * 2 + 4 + 2 * fTGCanvas->GetBorderWidth();
        if (fTGCanvas->GetVScrollbar() && fTGCanvas->GetVScrollbar()->IsMapped()) need += fTGCanvas->GetVScrollbar()->GetWidth();
        if (fTGCanvas->GetWidth() < need) fTGCanvas->Resize(need, fTGCanvas->GetHeight());
    }
    TGMainFrame::Layout();
}

void CXMainWindow::DoRefresh()
{
    fMainTab->Resize(10, 10);
    Layout();
}

void CXMainWindow::RefreshPads()
{
    TList *pList = fCanvas->GetListOfPrimitives();
    TObjOptLink *lnk = nullptr;
    if (pList)
        lnk = (TObjOptLink *)pList->FirstLink();
    TObject *obj;
    while (lnk)
    {
        obj = lnk->GetObject();
        if (obj->InheritsFrom(TPad::Class()))
        {
            ((TPad *)obj)->Modified();
        }
        lnk = (TObjOptLink *)lnk->Next();
    }

    gPad->Modified();
    gPad->Update();

    fCanvas->Modified();
    fCanvas->Update();
}

void CXMainWindow::CloseWindow()
{
    static Bool_t session_saved = false;
    if (!session_saved)
    {
        session_saved = true;
        SaveSession();
    }

    if (fGammaSearchWindow)
        fGammaSearchWindow->CloseWindow();

    if (fNucChartWindow)
        fNucChartWindow->CloseWindow();

    for (int i = 0; i < gROOT->GetListOfCanvases()->GetEntries(); i++)
    {
        if (((TString)gROOT->GetListOfCanvases()->At(i)->GetTitle()).EqualTo("Calibration Results"))
        {
            gROOT->GetListOfCanvases()->RemoveAt(i);
            i--;
        }
    }
    for (int i = 0; i < gROOT->GetListOfCanvases()->GetEntries(); i++)
    {
        if (((TString)gROOT->GetListOfCanvases()->At(i)->GetTitle()).EqualTo("FWHM fit"))
        {
            gROOT->GetListOfCanvases()->RemoveAt(i);
            i--;
        }
    }
    for (int i = 0; i < gROOT->GetListOfCanvases()->GetEntries(); i++)
    {
        if (((TString)gROOT->GetListOfCanvases()->At(i)->GetTitle()).EqualTo("Efficiency fit"))
        {
            gROOT->GetListOfCanvases()->RemoveAt(i);
            i--;
        }
    }

    cout << " Bye Bye Cubix!" << endl;
    fstop_db_loading = true;
    // let the loading thread return before the application (and gmanager) is torn down
    if (loadingFuture.valid())
        loadingFuture.wait();

    // UnmapWindow();
    // DeleteWindow();//  launch a delete but after a short time like a thread.

    gApplication->Disconnect("Terminate(Int_t)", this, "CloseWindow()");
    gApplication->SetReturnFromRun(false);
    gApplication->Terminate(false);
}

namespace
{
// Pointer comparison only: 'pad' may already be deleted
bool ContainsPad(TVirtualPad *parent, TVirtualPad *pad)
{
    if (parent == nullptr)
        return false;
    if (parent == pad)
        return true;
    for (TObject *o : *parent->GetListOfPrimitives())
    {
        if (o->InheritsFrom(TVirtualPad::Class()) && ContainsPad(static_cast<TVirtualPad *>(o), pad))
            return true;
    }
    return false;
}

TVirtualPad *FindPadShowing(TVirtualPad *parent, TObject *obj)
{
    if (parent == nullptr)
        return nullptr;
    if (parent->GetListOfPrimitives()->FindObject(obj))
        return parent;
    for (TObject *o : *parent->GetListOfPrimitives())
    {
        if (o->InheritsFrom(TVirtualPad::Class()))
            if (TVirtualPad *pad = FindPadShowing(static_cast<TVirtualPad *>(o), obj))
                return pad;
    }
    return nullptr;
}
} // namespace

TVirtualPad *CXMainWindow::GetSelectedPad()
{
    if (fSelectedPad == nullptr)
        return nullptr;
    for (TObject *c : *fListOfCanvases)
        if (ContainsPad(static_cast<TVirtualPad *>(static_cast<CXCanvas *>(c)), fSelectedPad))
            return fSelectedPad;
    fSelectedPad = nullptr; // the pad was deleted (canvas cleared or closed)
    return nullptr;
}

Bool_t CXMainWindow::IsDrawn(TObject *obj)
{
    if (obj == nullptr)
        return kFALSE;
    for (TObject *c : *gROOT->GetListOfCanvases())
        if (FindPadShowing(static_cast<TVirtualPad *>(static_cast<TCanvas *>(c)), obj))
            return kTRUE;
    return kFALSE;
}

Bool_t CXMainWindow::SelectHistoPad(TH1 *hist)
{
    if (hist == nullptr || fCanvas == nullptr)
        return kFALSE;

    if (TVirtualPad *pad = FindPadShowing(fCanvas, hist))
    {
        fSelectedPad = pad;
        fCanvas->SetSelectedPad((TPad *)pad);
        pad->cd();
        return kTRUE;
    }

    // Draw it in the selected pad only: drawing in the canvas would delete all its sub-pads
    TVirtualPad *pad = GetSelectedPad();
    if (pad == nullptr)
        pad = fCanvas->cd();
    pad->cd();
    hist->Draw("hist");
    fSelectedPad = pad;
    RefreshPads();
    return kTRUE;
}

TH1 *CXMainWindow::GetHisto(TVirtualPad *pad, bool GetFirst)
{
    TH1 *hist = nullptr;
    if (pad == nullptr && GetSelectedPad() == nullptr && fCanvas)
        fSelectedPad = fCanvas->cd();
    if (pad == nullptr)
        pad = fSelectedPad;
    if (pad == nullptr)
        return nullptr;

    TObjOptLink *lnk = nullptr;
    TObject *obj = nullptr;

    TList *pList = pad->GetListOfPrimitives();
    if (pList)
        lnk = (TObjOptLink *)pList->FirstLink();

    while (lnk)
    {
        obj = lnk->GetObject();
        if (obj->InheritsFrom(TH1::Class()) && strcmp(obj->GetName(), "hframe") != 0)
        {
            hist = dynamic_cast<TH1 *>(obj);
            if (GetFirst)
                return hist;
        }
        lnk = (TObjOptLink *)lnk->Next();
    }
    return hist;
}

TGraph *CXMainWindow::GetGraph(TVirtualPad *pad, bool GetFirst)
{
    TGraph *graph = nullptr;

    if (pad == nullptr && GetSelectedPad() == nullptr && fCanvas)
        fSelectedPad = fCanvas->cd();
    if (pad == nullptr)
        pad = fSelectedPad;
    if (pad == nullptr)
        return nullptr;

    TObjOptLink *lnk = nullptr;
    TObject *obj = nullptr;

    TList *pList = pad->GetListOfPrimitives();
    if (pList)
        lnk = (TObjOptLink *)pList->FirstLink();

    while (lnk)
    {
        obj = lnk->GetObject();
        if (obj->InheritsFrom(TGraph::Class()) && strcmp(obj->GetName(), "hframe") != 0)
        {
            graph = dynamic_cast<TGraph *>(obj);
            if (GetFirst)
                return graph;
        }
        lnk = (TObjOptLink *)lnk->Next();
    }
    return graph;
}

void CXMainWindow::UpdateContextMenus()
{
    /// TH1F ///
    TClass *cl = gROOT->GetClass("TH1F");
    cl->MakeCustomMenuList();
    TList *ml = cl->GetMenuList();

    TClassMenuItem *n;

    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Copy", "CopyObject", fCanvas, "TObject *", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Cut", "CutObject", fCanvas, "TObject *", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Undraw", "UndrawObject", fCanvas, "TObject *", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Normalize", "HistNorm", this, "TObject*", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Apply calibration", "HistCalib", this, "TObject*", 1);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Rebin", "Rebin1D", this, "Int_t, TObject*", 1);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Scale", "HistScale", this, "Float_t,TObject*", 1);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupSeparator, cl);
    ml->AddFirst(n);

    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Overlay beam flux", "PopUpFluxOverlay", this, "TObject *", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Add to Stored spectra", "AddToStoredSpectra", this, "TObject *", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Fit Peaks", "PopUpFitPeaks", this, "TObject *", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Clear Peak Markers", "PopUpClearPeaks", this, "TObject *", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Find Peaks...", "PopUpFindPeaksSettings", this, "TObject *", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Find Peaks", "PopUpFindPeaks", this, "TObject *", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Show Background", "PopUpShowBackground", this, "TObject *", 0);
    ml->AddFirst(n);

    for (int i = 0; i < 6; i++)
        ml->RemoveAt(ml->GetEntries() - 1);
    ml->RemoveAt(ml->GetEntries() - 3);
    for (int i = 0; i < 2; i++)
        ml->RemoveAt(ml->GetEntries() - 4);
    for (int i = 0; i < 2; i++)
        ml->RemoveAt(ml->GetEntries() - 10);
    ml->RemoveAt(ml->GetEntries() - 15);
    for (int i = 0; i < 3; i++)
        ml->RemoveAt(ml->GetEntries() - 16);

    /// TH1D///
    cl = gROOT->GetClass("TH1D");
    cl->MakeCustomMenuList();
    ml = cl->GetMenuList();

    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Copy", "CopyObject", fCanvas, "TObject *", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Cut", "CutObject", fCanvas, "TObject *", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Undraw", "UndrawObject", fCanvas, "TObject *", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Normalize", "HistNorm", this, "TObject*", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Apply calibration", "HistCalib", this, "TObject*", 1);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Rebin", "Rebin1D", this, "Int_t, TObject*", 1);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Scale", "HistScale", this, "Float_t,TObject*", 1);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupSeparator, cl);
    ml->AddFirst(n);

    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Overlay beam flux", "PopUpFluxOverlay", this, "TObject *", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Add to Stored spectra", "AddToStoredSpectra", this, "TObject *", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Fit Peaks", "PopUpFitPeaks", this, "TObject *", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Clear Peak Markers", "PopUpClearPeaks", this, "TObject *", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Find Peaks...", "PopUpFindPeaksSettings", this, "TObject *", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Find Peaks", "PopUpFindPeaks", this, "TObject *", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Show Background", "PopUpShowBackground", this, "TObject *", 0);
    ml->AddFirst(n);

    for (int i = 0; i < 6; i++)
        ml->RemoveAt(ml->GetEntries() - 1);
    ml->RemoveAt(ml->GetEntries() - 3);
    for (int i = 0; i < 2; i++)
        ml->RemoveAt(ml->GetEntries() - 4);
    for (int i = 0; i < 2; i++)
        ml->RemoveAt(ml->GetEntries() - 10);
    ml->RemoveAt(ml->GetEntries() - 15);
    for (int i = 0; i < 3; i++)
        ml->RemoveAt(ml->GetEntries() - 16);

    /// TH1Proj ///
    cl = gROOT->GetClass("CXTH1Proj");
    cl->MakeCustomMenuList();
    ml = cl->GetMenuList();

    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Copy", "CopyObject", fCanvas, "TObject *", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Undraw", "UndrawObject", fCanvas, "TObject *", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Normalize", "HistNorm", this, "TObject*", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Rebin", "Rebin1D", this, "Int_t, TObject*", 1);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Scale", "HistScale", this, "Float_t,TObject*", 1);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupSeparator, cl);
    ml->AddFirst(n);

    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Overlay beam flux", "PopUpFluxOverlay", this, "TObject *", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Add to Stored spectra", "AddToStoredSpectra", this, "TObject *", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Fit Peaks", "PopUpFitPeaks", this, "TObject *", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Clear Peak Markers", "PopUpClearPeaks", this, "TObject *", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Find Peaks...", "PopUpFindPeaksSettings", this, "TObject *", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Find Peaks", "PopUpFindPeaks", this, "TObject *", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Show Background", "PopUpShowBackground", this, "TObject *", 0);
    ml->AddFirst(n);

    for (int i = 0; i < 6; i++)
        ml->RemoveAt(ml->GetEntries() - 1);
    ml->RemoveAt(ml->GetEntries() - 3);
    for (int i = 0; i < 2; i++)
        ml->RemoveAt(ml->GetEntries() - 4);
    for (int i = 0; i < 2; i++)
        ml->RemoveAt(ml->GetEntries() - 10);
    ml->RemoveAt(ml->GetEntries() - 15);
    for (int i = 0; i < 3; i++)
        ml->RemoveAt(ml->GetEntries() - 16);

    /// CXRadCubeTH1Proj ///
    cl = gROOT->GetClass("CXRadCubeTH1Proj");
    cl->MakeCustomMenuList();
    ml = cl->GetMenuList();

    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Copy", "CopyObject", fCanvas, "TObject *", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Undraw", "UndrawObject", fCanvas, "TObject *", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Normalize", "HistNorm", this, "TObject*", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Rebin", "Rebin1D", this, "Int_t, TObject*", 1);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Scale", "HistScale", this, "Float_t,TObject*", 1);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupSeparator, cl);
    ml->AddFirst(n);

    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Overlay beam flux", "PopUpFluxOverlay", this, "TObject *", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Add to Stored spectra", "AddToStoredSpectra", this, "TObject *", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Fit Peaks", "PopUpFitPeaks", this, "TObject *", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Clear Peak Markers", "PopUpClearPeaks", this, "TObject *", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Find Peaks...", "PopUpFindPeaksSettings", this, "TObject *", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Find Peaks", "PopUpFindPeaks", this, "TObject *", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Show Background", "PopUpShowBackground", this, "TObject *", 0);
    ml->AddFirst(n);

    for (int i = 0; i < 6; i++)
        ml->RemoveAt(ml->GetEntries() - 1);
    ml->RemoveAt(ml->GetEntries() - 3);
    for (int i = 0; i < 2; i++)
        ml->RemoveAt(ml->GetEntries() - 4);
    for (int i = 0; i < 2; i++)
        ml->RemoveAt(ml->GetEntries() - 10);
    ml->RemoveAt(ml->GetEntries() - 15);
    for (int i = 0; i < 3; i++)
        ml->RemoveAt(ml->GetEntries() - 16);

    /// TH2F ///
    cl = gROOT->GetClass("TH2F");
    cl->MakeCustomMenuList();
    ml = cl->GetMenuList();

    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Copy", "CopyObject", fCanvas, "TObject *", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Cut", "CutObject", fCanvas, "TObject *", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Undraw", "UndrawObject", fCanvas, "TObject *", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupSeparator, cl);
    ml->AddFirst(n);

    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Add to Stored spectra", "AddToStoredSpectra", this, "TObject *", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Eval Background", "PopUpEval2DBackground", this, "TObject *", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Init Radware GxG", "PopUpInitRadGG", this, "TObject *", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Init GxG", "PopUpInitGG", this, "TObject *", 0);
    ml->AddFirst(n);

    for (int i = 0; i < 6; i++)
        ml->RemoveAt(ml->GetEntries() - 1);
    for (int i = 0; i < 4; i++)
        ml->RemoveAt(ml->GetEntries() - 3);
    ml->RemoveAt(ml->GetEntries() - 9);
    for (int i = 0; i < 7; i++)
        ml->RemoveAt(ml->GetEntries() - 12);

    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Rebin", "Rebin2D", this, "Int_t, Int_t, TObject*", 2);
    ml->AddAt(n, 12);
    //    n = new TClassMenuItem(TClassMenuItem::kPopupSeparator,cl);ml->AddAt(n,ml->GetEntries()-4);

    /// TH2D ///
    cl = gROOT->GetClass("TH2D");
    cl->MakeCustomMenuList();
    ml = cl->GetMenuList();

    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Copy", "CopyObject", fCanvas, "TObject *", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Cut", "CutObject", fCanvas, "TObject *", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Undraw", "UndrawObject", fCanvas, "TObject *", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupSeparator, cl);
    ml->AddFirst(n);

    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Add to Stored spectra", "AddToStoredSpectra", this, "TObject *", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Eval Background", "PopUpEval2DBackground", this, "TObject *", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Init Radware GxG", "PopUpInitRadGG", this, "TObject *", 0);
    ml->AddFirst(n);
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Init GxG", "PopUpInitGG", this, "TObject *", 0);
    ml->AddFirst(n);

    for (int i = 0; i < 6; i++)
        ml->RemoveAt(ml->GetEntries() - 1);
    for (int i = 0; i < 4; i++)
        ml->RemoveAt(ml->GetEntries() - 3);
    ml->RemoveAt(ml->GetEntries() - 9);
    for (int i = 0; i < 7; i++)
        ml->RemoveAt(ml->GetEntries() - 12);

    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Rebin", "Rebin2D", this, "Int_t, Int_t, TObject*", 2);
    ml->AddAt(n, 12);
    //    n = new TClassMenuItem(TClassMenuItem::kPopupSeparator,cl);ml->AddAt(n,ml->GetEntries()-4);

    /// CXArrow ///
    cl = gROOT->GetClass("CXArrow");
    cl->MakeCustomMenuList();
    ml = cl->GetMenuList();

    for (int i = 0; i < 18; i++)
        ml->RemoveAt(ml->GetEntries() - 1);

    /// TGraph ///
    cl = gROOT->GetClass("TGraph");
    cl->MakeCustomMenuList();
    ml = cl->GetMenuList();
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Scale", "GraphScale", this, "Float_t,TObject*", 1);
    ml->AddAt(n, 3);

    /// TGraphErrors ///
    cl = gROOT->GetClass("TGraphErrors");
    cl->MakeCustomMenuList();
    ml = cl->GetMenuList();
    n = new TClassMenuItem(TClassMenuItem::kPopupUserFunction, cl, "Scale", "GraphScale", this, "Float_t,TObject*", 1);
    ml->AddAt(n, 3);
    //    n = new TClassMenuItem(TClassMenuItem::kPopupSeparator,cl);ml->AddAt(n,ml->GetEntries()-4);
}

void CXMainWindow::Rebin1D(Int_t RebinX, TObject *c)
{
    TH1 *hist = dynamic_cast<TH1 *>(c);
    if (hist == nullptr || RebinX < 2)
        return;

    // the range being viewed: TH1::Rebin resets it
    TAxis *ax     = hist->GetXaxis();
    Bool_t zoomed = ax->GetFirst() > 1 || ax->GetLast() < ax->GetNbins();
    double w      = ax->GetBinWidth(ax->GetFirst());
    double x1 = ax->GetBinLowEdge(ax->GetFirst()), x2 = ax->GetBinUpEdge(ax->GetLast());
    double ymin = hist->GetMinimumStored(), ymax = hist->GetMaximumStored();

    hist->Rebin(RebinX);

    if (zoomed) // just inside the old limits, so that a new bin starting exactly at x2 is not included
        hist->GetXaxis()->SetRangeUser(x1 + 1e-3 * w, x2 - 1e-3 * w);
    // a fixed y range follows the counts per bin, which grow by the rebin factor
    if (ymax != -1111)
        hist->SetMaximum(ymax * RebinX);
    if (ymin != -1111)
        hist->SetMinimum(ymin * RebinX);
    UpdateBinWidthTitle(hist);

    // no redraw: the pad keeps its other objects (overlays, fits, markers)
    for (TObject *cv : *fListOfCanvases)
        if (TVirtualPad *pad = FindPadShowing(static_cast<TVirtualPad *>(static_cast<CXCanvas *>(cv)), hist))
        {
            pad->Modified();
            pad->Update();
        }
    RefreshPads();
}

void CXMainWindow::Rebin2D(Int_t RebinX, Int_t RebinY, TObject *c)
{
    TH2 *hist = dynamic_cast<TH2 *>(c);
    if (hist == nullptr)
        return;
    TString DrawOpt = hist->GetDrawOption();
    if (DrawOpt == "")
        DrawOpt = "col";
    // Rebin2D with a name returns a new clone: the pad owns it, and drawing it clears the pad,
    // which frees the previous histogram if the pad owned that one too (kCanDelete)
    TH2 *rebinned = dynamic_cast<TH2 *>(hist->Rebin2D(RebinX, RebinY, hist->GetName()));
    if (rebinned == nullptr)
        return;
    rebinned->SetBit(kCanDelete);
    rebinned->Draw(DrawOpt);
    RefreshPads();
}

void CXMainWindow::PopUpEval2DBackground(TObject *c)
{
    TH2 *hist = dynamic_cast<TH2 *>(c);

    if (IsBkdUtilityEnabled == false)
        ToggleTab(IsBkdUtilityEnabled, fBkdToolTab, fBkdSubtract->GetName());

    fMainTab->SetTab(ToolTabLabel(fBkdSubtract->GetName()));

    fBkdSubtract->Do2DEvaluation(hist);
}

void CXMainWindow::PopUpInitGG(TObject *c)
{
    TH2 *hist = dynamic_cast<TH2 *>(c);

    if (IsHist2DPlayerEnabled == false)
        ToggleTab(IsHist2DPlayerEnabled, fHist2DPlayerTab, fHist2DPlayer->GetName());

    fMainTab->SetTab(ToolTabLabel(fHist2DPlayer->GetName()));

    fHist2DPlayer->InitGG(hist);
}

void CXMainWindow::PopUpInitRadGG(TObject *c)
{
    TH2 *hist = dynamic_cast<TH2 *>(c);

    if (IsRad2DPlayerEnabled == false)
        ToggleTab(IsRad2DPlayerEnabled, fRad2DPlayerTab, fRad2DPlayer->GetName());

    fMainTab->SetTab(ToolTabLabel(fRad2DPlayer->GetName()));

    fRad2DPlayer->Init(hist);
}

void CXMainWindow::InitRadCubePlayer(CXRadReader *radreader)
{
    if (IsRadCubePlayerEnabled == false)
        ToggleTab(IsRadCubePlayerEnabled, fRadCubePlayerTab, fRadCubePlayer->GetName());

    fMainTab->SetTab(ToolTabLabel(fRadCubePlayer->GetName()));

    fRadCubePlayer->Init(radreader);
}

void CXMainWindow::HistNorm(TObject *c)
{
    TH1 *hist = dynamic_cast<TH1 *>(c);

    Float_t x1, x2;
    x1 = gPad->GetUxmin();
    x2 = gPad->GetUxmax();
    hist->GetXaxis()->UnZoom();
    hist->Scale(1. / hist->Integral());
    hist->GetXaxis()->SetRangeUser(x1, x2);

    RefreshPads();
}

void CXMainWindow::HistScale(Float_t scaleFact, TObject *c)
{
    TH1 *hist = dynamic_cast<TH1 *>(c);

    hist->Scale(scaleFact);

    RefreshPads();
}

void CXMainWindow::HistCalib(TObject *c)
{
    TH1 *hist = dynamic_cast<TH1 *>(c);

    if (!GetWSManager()->GetActiveWorkspace())
    {
        glog << tkn::error << "No active workspace -> No energy calibration function available" << tkn::do_endl;
        return;
    }
    TF1 *func = GetWSManager()->GetActiveWorkspace()->fCalibFunction;
    if (!func)
    {
        glog << tkn::error << "No energy calibration function in the active workspace: " << GetWSManager()->GetActiveWorkspace()->GetName() << tkn::do_endl;
        return;
    }
    fHist1DCalib->ApplyCalibration(hist, func);
    UpdateBinWidthTitle(hist); // the calibration changes the bin width

    RefreshPads();
}

void CXMainWindow::GraphScale(Float_t scaleFact, TObject *c)
{
    auto *graph = dynamic_cast<TGraph *>(c);

    for (int i = 0; i < graph->GetN(); i++)
    {
        graph->SetPoint(i, graph->GetX()[i], graph->GetY()[i] * scaleFact);
    }

    RefreshPads();
}

void CXMainWindow::PopUpShowBackground(TObject *c)
{
    auto *hist = dynamic_cast<TH1 *>(c);

    if (!SelectHistoPad(hist))
        return;
    if (IsBkdUtilityEnabled == false)
        ToggleTab(IsBkdUtilityEnabled, fBkdToolTab, fBkdSubtract->GetName());

    fMainTab->SetTab(ToolTabLabel(fBkdSubtract->GetName()));

    fBkdSubtract->DoActivate();

    RefreshPads();
}

void CXMainWindow::AddToStoredSpectra(TObject *c)
{
    TString Current = fMainTab->GetCurrentTab()->GetText()->GetString();

    if (!(Current == fHist2DPlayer->GetName() ||
          Current == fRadCubePlayer->GetName() ||
          Current == fSavedList->GetName()))
    {

        if (IsSavedListEnabled == false)
            ToggleTab(IsSavedListEnabled, fSavedListTab, fSavedList->GetName());
        else
            fMainTab->SetTab(ToolTabLabel(fSavedList->GetName()));
    }

    TObject *o = c;
    TObject *clone = nullptr;
    if (o->InheritsFrom("CXRadCubeTH1Proj"))
        clone = ((CXRadCubeTH1Proj *)o)->GetTotalProj()->Clone();
    else
        clone = o->Clone();
    if (o->InheritsFrom(TH1::Class_Name()))
        ((TH1 *)clone)->SetDirectory(nullptr);
    fSavedList->AddToStoredList(clone);
}

void CXMainWindow::PopUpFindPeaks(TObject *c)
{
    auto *hist = dynamic_cast<TH1 *>(c);

    if (!SelectHistoPad(hist))
        return;

    fHist1DPlayer->PeakSearch();
}

void CXMainWindow::PopUpFindPeaksSettings(TObject *c)
{
    auto *hist = dynamic_cast<TH1 *>(c);

    if (!SelectHistoPad(hist))
        return;

    fHist1DPlayer->PeakSearchWithSettings();
}

void CXMainWindow::PopUpFluxOverlay(TObject *c)
{
    auto *hist = dynamic_cast<TH1 *>(c);
    if (hist == nullptr || !SelectHistoPad(hist))
        return;
    if (fSuiteManager)
        fSuiteManager->ToggleFluxOverlay(GetSelectedPad(), hist);
}

void CXMainWindow::PopUpClearPeaks(TObject *c)
{
    auto *hist = dynamic_cast<TH1 *>(c);

    if (!SelectHistoPad(hist))
        return;

    fHist1DPlayer->PeakSearchClear();
}

void CXMainWindow::PopUpFitPeaks(TObject *c)
{
    auto *hist = dynamic_cast<TH1 *>(c);

    if (!SelectHistoPad(hist))
        return;
    if (IsHist1DPlayerEnabled == false)
        ToggleTab(IsHist1DPlayerEnabled, fHist1DPlayerTab, fHist1DPlayer->GetName());

    fMainTab->SetTab(ToolTabLabel(fHist1DPlayer->GetName()));

    fHist1DPlayer->NewFit();
}

void CXMainWindow::ProcessedKeyEvent(Event_t *event)
{
    char input[10];
    UInt_t keysym;

    if (gPad && ((TString)gPad->GetCanvas()->GetCanvas()->GetName()) != "NuclearChartCanvas")
        SetPalette();

    // gVirtualX->LookupString(event, input, sizeof(input), keysym);
    // std::cout << "event : " << event->fCode << " " << event->fState <<" ; "<< event->fType  << "; " << keysym << " -> " << input << std::endl;

    if (event->fState & kKeyControlMask)
        fCTRL = true;
    else
        fCTRL = false;
    if (event->fState & kKeyShiftMask)
        fSHIFT = true;
    else
        fSHIFT = false;
}

void CXMainWindow::SetPalette()
{
    gStyle->SetPalette(gEnv->GetValue("CX_Palette", 57));
}

void CXMainWindow::DoDraw(TObject *obj, TString DrawOpt)
{
    SetPalette();

    TH1 *hist = nullptr;

    if (obj == nullptr)
        return;

    gPad = GetSelectedPad();
    if (gPad == nullptr)
        gPad = GetCanvas()->cd();
    if (gPad == nullptr)
        return;

    if (obj->InheritsFrom(TH2::Class()) && gPad->GetListOfPrimitives()->FindObject("ex1") == nullptr)
    {
        gPad->AddExec("ex1", "CXMainWindow::SetPalette()");
    }

    if (((TString)gPad->GetCanvas()->GetName()).BeginsWith("AngCorr"))
    {
        TGraph *g = nullptr;
        if (obj->InheritsFrom(TCanvas::Class()))
        {
            auto *canvas_in = (TCanvas *)obj;
            for (int i = 0; i < canvas_in->GetListOfPrimitives()->GetEntries(); i++)
            {
                TObject *o = canvas_in->GetListOfPrimitives()->At(i);
                if (o->InheritsFrom(TGraph::Class()))
                    g = dynamic_cast<TGraph *>(o);
                if (g)
                    break;
            }
        }
        else
        {
            if (obj->InheritsFrom(TGraph::Class()))
                g = dynamic_cast<TGraph *>(obj);
        }

        if (g)
        {
            gPad->GetCanvas()->cd(3);
            g->Draw("ape");
            g->SetMarkerStyle(20);
            g->SetMarkerColor(kRed);
            g->SetMarkerSize(1);
            RefreshPads();
            gPad->GetFrame()->SetBit(TObject::kCannotPick);
            return;
        }
        else
        {
            gbash_color->WarningMessage("Only a TGraph can be drawn in an angular correlation canvas");
            return;
        }
    }

    DrawOpt.ReplaceAll(" ", "");

    if (obj->InheritsFrom(TCanvas::Class()))
    {
        auto *canvas_in = (TCanvas *)obj;
        gPad->Clear();

        Int_t idraw = 0;

        for (int i = 0; i < canvas_in->GetListOfPrimitives()->GetEntries(); i++)
        {
            TObject *o = canvas_in->GetListOfPrimitives()->At(i);
            if (o->InheritsFrom(TFrame::Class()))
                continue;
            if (o->InheritsFrom(TPad::Class()))
                o->DrawClone();
            else
            {
                if (idraw == 0)
                {
                    idraw++;
                    if (o->InheritsFrom(TH2::Class()))
                        o->Draw("col");
                    else if (o->InheritsFrom(TH1::Class()))
                    {
                        o->Draw("hist");
                    }
                    else if (o->InheritsFrom(TGraph::Class()))
                        o->Draw("APL");
                    else
                        o->Draw();
                }
                else
                {
                    if (o->InheritsFrom(TH2::Class()))
                        o->Draw("col same");
                    else if (o->InheritsFrom(TH1::Class()))
                        o->Draw("hist same");
                    else if (o->InheritsFrom(TGraph::Class()))
                        o->Draw("PL");
                    else
                        o->Draw("same");
                }
            }
        }
    }
    else if (obj->InheritsFrom(TH1::Class()))
    {

        hist = (TH1 *)obj;
        // remember where the histogram comes from before detaching it from its file (analysis suites)
        if (hist->GetDirectory())
            SetHistSource(hist, hist->GetDirectory());
        hist->SetDirectory(nullptr);
        hist->SetStats(true);
        UpdateBinWidthTitle(hist);

        if (DrawOpt.Contains("norm"))
        {
            hist->Scale(1. / ((Float_t)hist->Integral(1, hist->GetNbinsX())));
            DrawOpt.ReplaceAll("norm", "");
        }
        if (DrawOpt.Contains("add"))
        {
            TH1 *HistToadd = GetHisto();
            if (HistToadd == nullptr)
                gbash_color->WarningMessage("No histogram to be added found in the current pad, ignored");
            else
            {
                Float_t Fact = 1;
                if (DrawOpt.Contains("(") && DrawOpt.Contains(")"))
                {
                    TObjArray *arr = DrawOpt.Copy().Tokenize("(");
                    TString opt = arr->At(1)->GetName();
                    delete arr;
                    arr = opt.Tokenize(")");
                    opt = arr->First()->GetName();
                    delete arr;
                    if (opt.IsFloat())
                        Fact = opt.Atof();
                    else
                        cout << "could not decrypt the addition factor, 1 is used" << endl;
                }
                HistToadd->Add(hist, Fact);
            }
        }
        else if (DrawOpt.Contains("div"))
        {

            TH1 *HistToDiv = GetHisto();
            if (HistToDiv == nullptr)
                gbash_color->WarningMessage("No histogram to be divided found in the current pad, ignored");
            else
            {
                Float_t Fact = 1;
                if (DrawOpt.Contains("(") && DrawOpt.Contains(")"))
                {
                    TObjArray *arr = DrawOpt.Copy().Tokenize("(");
                    TString opt = arr->At(1)->GetName();
                    delete arr;
                    arr = opt.Tokenize(")");
                    opt = arr->First()->GetName();
                    delete arr;
                    if (opt.IsFloat())
                        Fact = opt.Atof();
                    else
                        cout << "could not decrypt the addition factor, 1 is used" << endl;
                }

                HistToDiv->Divide(HistToDiv, hist, 1, Fact);
            }
        }
        else if (DrawOpt.Contains("mult"))
        {

            TH1 *HistToMult = GetHisto();
            if (HistToMult == nullptr)
                gbash_color->WarningMessage("No histogram to be multiplied found in the current pad, ignored");
            else
            {
                Float_t Fact = 1;
                if (DrawOpt.Contains("(") && DrawOpt.Contains(")"))
                {
                    TObjArray *arr = DrawOpt.Copy().Tokenize("(");
                    TString opt = arr->At(1)->GetName();
                    delete arr;
                    arr = opt.Tokenize(")");
                    opt = arr->First()->GetName();
                    delete arr;
                    if (opt.IsFloat())
                        Fact = opt.Atof();
                    else
                        cout << "could not decrypt the addition factor, 1 is used" << endl;
                }
                HistToMult->Multiply(HistToMult, hist, 1, Fact);
            }
        }
        else if (DrawOpt.Contains("colz") && hist->GetDimension() > 1)
        {
            hist->Draw(DrawOpt);
            RefreshPads();
            TPaletteAxis *palette = (TPaletteAxis *)hist->GetListOfFunctions()->FindObject("palette");
            if (palette)
            {
                if (fabs(gPad->GetRightMargin() - 0.03) < 0.001)
                { // case of a standard margin
                    gPad->SetRightMargin(0.055);
                    palette->SetX2NDC(0.97);
                    palette->SetX1NDC(0.95);
                }
                else
                {
                    palette->SetX1NDC(1. - gPad->GetRightMargin() + 0.01);
                    palette->SetX2NDC(1. - gPad->GetRightMargin() + 0.03);
                }

                hist->GetZaxis()->SetTickLength(0.02);
            }
        }
        else
        {
            hist->Draw(DrawOpt);
            // expected peaks of the open analysis suite
            if (fSuiteManager && hist->GetDimension() == 1 && !DrawOpt.Contains("same") && gPad)
                fSuiteManager->AutoMarkers(gPad);
        }
    }
    else if (obj->InheritsFrom(TGraph::Class()))
    {
        if (DrawOpt == "" || DrawOpt.Contains("hist") || DrawOpt.Contains("same"))
        {
            gbash_color->WarningMessage("For TGraph, use adapted draw option: A -> plot axis, P -> points, L -> line... refer to ROOT draw options.");
            gbash_color->WarningMessage("  => Default draw options for TGraph used: AP");
            DrawOpt = "AP";
        }
        obj->Draw(DrawOpt);
    }
    else
        obj->Draw(DrawOpt);

    RefreshPads();
    if (!fCanvas->GetPickable())
        gPad->GetFrame()->SetBit(TObject::kCannotPick);
}

namespace
{
    const char *kHistSourceKey = "__cubix_source__";
}

void CXMainWindow::SetHistSource(TH1 *hist, const TString &file, const TString &object_path)
{
    if (hist == nullptr)
        return;
    TList *funcs = hist->GetListOfFunctions();
    auto *src = dynamic_cast<TNamed *>(funcs->FindObject(kHistSourceKey));
    if (src == nullptr)
    {
        src = new TNamed(kHistSourceKey, "");
        src->SetBit(kCannotPick);
        funcs->Add(src);
    }
    src->SetTitle(file + "|" + object_path);
}

void CXMainWindow::SetHistSource(TH1 *hist, TDirectory *dir)
{
    if (hist == nullptr || dir == nullptr || dir->GetFile() == nullptr)
        return;
    TString fname = dir->GetFile()->GetName();
    if (!fname.BeginsWith("/") && !fname.Contains("://"))
        fname = Form("%s/%s", gSystem->WorkingDirectory(), dir->GetFile()->GetName());
    TString path = dir->GetPath();
    Ssiz_t colon = path.Index(":/");
    path = (colon == kNPOS) ? TString("/") : path(colon + 1, path.Length());
    if (!path.EndsWith("/"))
        path += "/";
    SetHistSource(hist, fname, path + hist->GetName());
}

Bool_t CXMainWindow::GetHistSource(TH1 *hist, TString &file, TString &object_path)
{
    file = "";
    object_path = "";
    if (hist == nullptr)
        return false;
    auto *src = dynamic_cast<TNamed *>(hist->GetListOfFunctions()->FindObject(kHistSourceKey));
    if (src == nullptr)
        return false;
    TString title = src->GetTitle();
    Ssiz_t sep = title.Last('|');
    if (sep == kNPOS)
        return false;
    file = title(0, sep);
    object_path = title(sep + 1, title.Length());
    return true;
}

void CXMainWindow::ShowSuiteManager()
{
    if (!IsSuiteManagerEnabled)
        ToggleTab(IsSuiteManagerEnabled, fSuiteManagerTab, fSuiteManager->GetName());
    else
        fMainTab->SetTab(ToolTabLabel(fSuiteManager->GetName()));
}

void CXMainWindow::OpenFile(TString filename)
{
    fFileList->DisplayFile(filename);
}

TString CXMainWindow::GetCurrentFileName()
{
    return fFileList ? fFileList->GetCurrentFileName() : TString();
}

void CXMainWindow::load_tkn_db()
{
    glog.set_warnings(false);
    int inuc = 0;
    for (auto nuc : gmanager->get_nuclei())
    {
        for (auto &lvl : nuc->get_level_scheme()->get_levels())
        {
            if (fstop_db_loading)
                return;
            while (fdb_loading_paused && !fstop_db_loading)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                continue;
            }
            glog.progress_bar(gmanager->get_nuclei().size(), inuc, "Loading tkn db...");
        }
        inuc++;
    }
    cout << endl;

    gbash_color->InfoMessage("TkN database loaded !");
    fdb_loaded = true;
    return;
}

void CXMainWindow::wait()
{
    gbash_color->WarningMessage("Waiting for the TkN database loading...");
    loadingFuture.wait();
}

ClassImp(CXMainWindow)

//==================================================================================================
// Session: the ROOT file of the file list, the canvas tabs and the histograms drawn in them
//==================================================================================================

TString CXMainWindow::SessionFile()
{
    TString f = "${HOME}/.cubix_session";
    gSystem->ExpandPathName(f);
    return f;
}

namespace
{
//! Canvas tabs saved in the session: the plain ones (not the GxG, RadGG, RadCube and AngCorr tabs)
bool IsSessionCanvas(const TString &tab_name) { return tab_name.BeginsWith("Canvas") || tab_name.BeginsWith("MultiPad"); }

//! Sub-pads of a canvas (in Divide() order) and its grid; the canvas itself when not divided
std::vector<TVirtualPad *> SessionPads(TCanvas *c, Int_t &nx, Int_t &ny)
{
    std::vector<TVirtualPad *> pads;
    std::set<long> xs, ys;
    for (TObject *o : *c->GetListOfPrimitives())
        if (auto *p = dynamic_cast<TVirtualPad *>(o))
        {
            pads.push_back(p);
            xs.insert(std::lround(p->GetXlowNDC() * 1000));
            ys.insert(std::lround(p->GetYlowNDC() * 1000));
        }
    nx = ny = 1;
    if (pads.empty())
        pads.push_back(c);
    else
    {
        nx = (Int_t)xs.size();
        ny = (Int_t)ys.size();
        if ((size_t)(nx * ny) != pads.size())
        {
            nx = 1;
            ny = (Int_t)pads.size();
        }
    }
    return pads;
}
} // namespace

void CXMainWindow::SaveSession()
{
    if (fCanvasTab == nullptr || fListOfCanvases == nullptr)
        return;
    std::ofstream out(SessionFile().Data());
    if (!out)
        return;
    out << "# cubix session, written when cubix quits and reopened at launch (Restore_Session in .cubixrc)\n";
    if (fFileList && !fFileList->GetCurrentFileName().IsNull())
        out << "file " << fFileList->GetCurrentFileName() << "\n";

    // the tool tabs (Files, WS Manager, 1DPlayer...), in their order, and the one shown
    if (fMainTab)
    {
        for (int i = 0; i < fMainTab->GetNumberOfTabs(); i++)
            if (TGTabElement *el = fMainTab->GetTabTab(i))
                out << "tooltab " << el->GetText()->Data() << "\n";
        if (TGTabElement *cur = fMainTab->GetCurrentTab())
            out << "tooltab_current " << cur->GetText()->Data() << "\n";
    }

    for (int itab = 0; itab < fListOfCanvases->GetEntries(); itab++)
    {
        auto *c = dynamic_cast<CXCanvas *>(fListOfCanvases->At(itab));
        TGTabElement *el = fCanvasTab->GetTabTab(itab);
        if (c == nullptr || el == nullptr)
            continue;
        TString name = el->GetText()->Data();
        if (!IsSessionCanvas(name))
            continue;
        Int_t nx, ny;
        std::vector<TVirtualPad *> pads = SessionPads(c, nx, ny);
        out << "canvas " << nx << " " << ny << " " << (c == fCanvas ? 1 : 0) << " " << name << "\n";
        for (size_t ip = 0; ip < pads.size(); ip++)
        {
            TVirtualPad *pad = pads[ip];
            out << "pad " << ip << " " << pad->GetLogx() << " " << pad->GetLogy() << " " << pad->GetLogz() << "\n";
            TObjLink *lnk = pad->GetListOfPrimitives()->FirstLink();
            for (; lnk; lnk = lnk->Next())
            {
                auto *h = dynamic_cast<TH1 *>(lnk->GetObject());
                if (h == nullptr || strcmp(h->GetName(), "hframe") == 0)
                    continue;
                TString file, path;
                if (!GetHistSource(h, file, path))
                    continue; // made in cubix (projection, sum...): cannot be read again
                TAxis *ax = h->GetXaxis(), *ay = h->GetYaxis();
                double x1 = ax->GetBinLowEdge(ax->GetFirst()), x2 = ax->GetBinUpEdge(ax->GetLast());
                double y1 = 0, y2 = 0;
                int yset = 0;
                if (h->GetDimension() > 1)
                {
                    y1 = ay->GetBinLowEdge(ay->GetFirst());
                    y2 = ay->GetBinUpEdge(ay->GetLast());
                    yset = 1;
                }
                else if (h->GetMaximumStored() != -1111 || h->GetMinimumStored() != -1111)
                {
                    y1 = h->GetMinimumStored() != -1111 ? h->GetMinimumStored() : pad->GetUymin();
                    y2 = h->GetMaximumStored() != -1111 ? h->GetMaximumStored() : pad->GetUymax();
                    if (pad->GetLogy() && h->GetMinimumStored() == -1111)
                        y1 = std::pow(10., y1);
                    if (pad->GetLogy() && h->GetMaximumStored() == -1111)
                        y2 = std::pow(10., y2);
                    yset = 1;
                }
                TString opt = lnk->GetOption();
                opt.ReplaceAll(" ", "");
                if (opt.IsNull())
                    opt = "-";
                out << std::setprecision(10) << "hist " << x1 << " " << x2 << " " << yset << " " << y1 << " " << y2 << " "
                    << opt << " " << file << "|" << path << "\n";
            }
        }
    }
}

Int_t CXMainWindow::ReplaceHistogramsFromFile(const TString &file_in, Int_t *kept)
{
    if (kept)
        *kept = 0;
    if (fCanvasTab == nullptr || fListOfCanvases == nullptr)
        return 0;
    TString file = file_in;
    gSystem->ExpandPathName(file);
    if (!file.BeginsWith("/") && !file.Contains("://"))
        file = Form("%s/%s", gSystem->WorkingDirectory(), file.Data());
    TDirectory *sav = gDirectory;
    std::unique_ptr<TFile> f(TFile::Open(file, "READ"));
    gDirectory = sav;
    if (!f || f->IsZombie())
        return 0;

    Int_t n = 0;
    for (int itab = 0; itab < fListOfCanvases->GetEntries(); itab++)
    {
        auto *c          = dynamic_cast<CXCanvas *>(fListOfCanvases->At(itab));
        TGTabElement *el = fCanvasTab->GetTabTab(itab);
        if (c == nullptr || el == nullptr || !IsSessionCanvas(el->GetText()->Data()))
            continue;
        Int_t nx, ny;
        bool changed = false;
        for (TVirtualPad *pad : SessionPads(c, nx, ny))
        {
            // the histograms of the pad that the file has too (same path)
            std::vector<std::pair<TObjLink *, TH1 *>> swaps;
            for (TObjLink *lnk = pad->GetListOfPrimitives()->FirstLink(); lnk; lnk = lnk->Next())
            {
                auto *h = dynamic_cast<TH1 *>(lnk->GetObject());
                if (h == nullptr || strcmp(h->GetName(), "hframe") == 0)
                    continue;
                TString src, path;
                if (!GetHistSource(h, src, path) || src == file)
                    continue;
                TH1 *nh = f->Get<TH1>(path);
                if (nh == nullptr || nh->GetDimension() != h->GetDimension())
                {
                    delete nh;
                    if (kept)
                        (*kept)++;
                    continue;
                }
                nh->SetDirectory(nullptr);
                SetHistSource(nh, file, path);
                swaps.emplace_back(lnk, nh);
            }
            if (swaps.empty())
                continue;
            // the fits of the pad were made on the old histograms
            if (fHist1DPlayer)
                fHist1DPlayer->ClearFitsOfPad(pad);
            for (auto &[lnk, nh] : swaps)
            {
                auto *h = static_cast<TH1 *>(lnk->GetObject());
                // style, axis titles, statistics box and zoom of the old one
                h->TAttLine::Copy(*nh);
                h->TAttFill::Copy(*nh);
                h->TAttMarker::Copy(*nh);
                nh->SetStats(!h->TestBit(TH1::kNoStats));
                nh->GetXaxis()->SetTitle(h->GetXaxis()->GetTitle());
                nh->GetYaxis()->SetTitle(h->GetYaxis()->GetTitle());
                std::vector<std::pair<TAxis *, TAxis *>> axes = {{h->GetXaxis(), nh->GetXaxis()}};
                if (h->GetDimension() > 1)
                    axes.emplace_back(h->GetYaxis(), nh->GetYaxis());
                for (auto &[o, a] : axes)
                    if (o->TestBit(TAxis::kAxisRange))
                        a->SetRangeUser(o->GetBinLowEdge(o->GetFirst()), o->GetBinUpEdge(o->GetLast()));
                if (h->GetMaximumStored() != -1111)
                    nh->SetMaximum(h->GetMaximumStored());
                if (h->GetMinimumStored() != -1111)
                    nh->SetMinimum(h->GetMinimumStored());
                if (fHistActionsHist == h)
                    fHistActionsHist = nullptr;
                // the old histogram is not deleted: the players and fits may still point to it
                lnk->SetObject(nh);
                n++;
            }
            if (fSuiteManager)
                fSuiteManager->InvalidatePadMarkers(pad);
            pad->Modified();
            changed = true;
        }
        if (changed)
        {
            c->Modified();
            if (c == fCanvas)
            {
                // the other tabs redraw their markers when shown (DoTab)
                if (fSuiteManager)
                    fSuiteManager->RefreshStaleMarkers(c);
                c->Update();
            }
        }
    }
    gDirectory = sav;
    return n;
}

Bool_t CXMainWindow::RestoreSession()
{
    std::ifstream in(SessionFile().Data());
    if (!in)
        return false;

    struct SHist
    {
        double x1, x2, y1, y2;
        int yset;
        TString opt, file, path;
    };
    struct SPad
    {
        int logx = 0, logy = 0, logz = 0;
        std::vector<SHist> hists;
    };
    struct SCanvas
    {
        int nx = 1, ny = 1, current = 0;
        TString name;
        std::vector<SPad> pads;
    };
    TString file;
    std::vector<SCanvas> canvases;
    std::vector<TString> tooltabs;
    TString tooltab_current;

    std::string line;
    while (std::getline(in, line))
    {
        std::istringstream ls(line);
        std::string key;
        ls >> key;
        std::string rest;
        if (key == "tooltab" || key == "tooltab_current")
        {
            std::getline(ls >> std::ws, rest);
            if (key == "tooltab")
                tooltabs.push_back(rest.c_str());
            else
                tooltab_current = rest.c_str();
        }
        else if (key == "file")
        {
            std::getline(ls >> std::ws, rest);
            file = rest.c_str();
        }
        else if (key == "canvas")
        {
            SCanvas c;
            ls >> c.nx >> c.ny >> c.current;
            std::getline(ls >> std::ws, rest);
            c.name = rest.c_str();
            if (ls.fail() && rest.empty())
                continue;
            canvases.push_back(c);
        }
        else if (key == "pad" && !canvases.empty())
        {
            SPad p;
            int ip;
            ls >> ip >> p.logx >> p.logy >> p.logz;
            canvases.back().pads.push_back(p);
        }
        else if (key == "hist" && !canvases.empty() && !canvases.back().pads.empty())
        {
            SHist h;
            std::string opt;
            ls >> h.x1 >> h.x2 >> h.yset >> h.y1 >> h.y2 >> opt;
            std::getline(ls >> std::ws, rest);
            TString src = rest.c_str();
            Ssiz_t sep = src.Last('|');
            if (ls.fail() || sep == kNPOS)
                continue;
            h.opt = (opt == "-") ? "" : opt.c_str();
            h.file = src(0, sep);
            h.path = src(sep + 1, src.Length());
            canvases.back().pads.back().hists.push_back(h);
        }
    }

    // the tool tabs: close those not saved, then open the saved ones in their order
    if (!tooltabs.empty())
    {
        std::vector<TString> open;
        for (int i = 0; i < fMainTab->GetNumberOfTabs(); i++)
            open.push_back(fMainTab->GetTabTab(i)->GetText()->Data());
        for (const TString &name : open)
            if (std::find(tooltabs.begin(), tooltabs.end(), name) == tooltabs.end())
                ToggleToolTab(name);
        for (const TString &name : tooltabs)
            if (fMainTab->GetTabTab(name) == nullptr)
                ToggleToolTab(name);
        if (!tooltab_current.IsNull() && fMainTab->GetTabTab(tooltab_current))
            fMainTab->SetTab(tooltab_current);
    }

    // the file of the file list
    if (!file.IsNull())
    {
        if (gSystem->AccessPathName(file))
            gbash_color->WarningMessage(Form("Last opened file not found, not reopened: %s", file.Data()));
        else
            OpenFile(file); // absolute path: the working directory is left alone
    }

    // the canvas tabs: a single-pad first tab reuses the empty tab of the launch
    std::map<TString, TFile *> files;
    TDirectory *sav = gDirectory;
    Int_t ninitial    = fListOfCanvases->GetEntries();
    Bool_t reuse      = !canvases.empty() && canvases[0].nx * canvases[0].ny == 1 && ninitial > 0;
    CXCanvas *current = nullptr;
    Int_t nhists = 0, nmissing = 0;
    for (size_t ic = 0; ic < canvases.size(); ic++)
    {
        SCanvas &sc = canvases[ic];
        if (ic == 0 && reuse)
        {
            fCanvasTab->SetTab(0);
            DoTab(0);
        }
        else
            NewTab(sc.nx, sc.ny, sc.name);
        CXCanvas *c = fCanvas;
        fStaleTitles.insert(c); // drawn before its tab was shown: rebuild the titles when it is
        if (sc.current)
            current = c;
        for (size_t ip = 0; ip < sc.pads.size(); ip++)
        {
            TVirtualPad *pad = (sc.nx * sc.ny > 1) ? c->GetPad((Int_t)ip + 1) : c;
            if (pad == nullptr)
                continue;
            SPad &sp = sc.pads[ip];
            pad->cd();
            fSelectedPad = pad;
            c->SetClickSelectedPad((TPad *)pad);
            Bool_t first = true;
            for (SHist &sh : sp.hists)
            {
                TFile *&f = files[sh.file];
                if (f == nullptr && !gSystem->AccessPathName(sh.file))
                    f = TFile::Open(sh.file);
                TH1 *h = (f && !f->IsZombie()) ? f->Get<TH1>(sh.path) : nullptr;
                if (h == nullptr)
                {
                    nmissing++;
                    gbash_color->WarningMessage(Form("Histogram not found, not redrawn: %s:%s", sh.file.Data(), sh.path.Data()));
                    continue;
                }
                h->SetDirectory(nullptr);
                SetHistSource(h, sh.file, sh.path);
                TString opt = sh.opt;
                if (!first && !opt.Contains("same", TString::kIgnoreCase))
                    opt += "same";
                if (first)
                    pad->Clear();
                DoDraw(h, opt);
                if (sh.x2 > sh.x1)
                    h->GetXaxis()->SetRangeUser(sh.x1, sh.x2);
                if (sh.yset && sh.y2 > sh.y1)
                {
                    if (h->GetDimension() > 1)
                        h->GetYaxis()->SetRangeUser(sh.y1, sh.y2);
                    else
                    {
                        h->SetMinimum(sh.y1);
                        h->SetMaximum(sh.y2);
                    }
                }
                first = false;
                nhists++;
            }
            pad->SetLogx(sp.logx);
            pad->SetLogy(sp.logy);
            pad->SetLogz(sp.logz);
            pad->Modified();
            pad->Update();
        }
        c->Modified();
        c->Update();
    }
    for (auto &fe : files)
        if (fe.second)
        {
            fe.second->Close();
            delete fe.second;
        }
    gDirectory = sav;

    // the empty tab of the launch is not needed when the first saved tab is a multi-pad one
    if (!canvases.empty() && !reuse && ninitial == 1)
        CloseTab(fCanvasTab, 0);

    if (current)
    {
        Int_t idx = fListOfCanvases->IndexOf(current);
        if (idx >= 0)
        {
            fCanvasTab->SetTab(idx);
            DoTab(idx);
        }
    }
    // the tab shown now gets its size only once the window is laid out: rebuild its titles a little later
    if (fCanvas)
        fStaleTitles.insert(fCanvas);
    TTimer::SingleShot(500, "CXMainWindow", this, "RefreshShownTitles()");
    if (!file.IsNull() || nhists)
        gbash_color->InfoMessage(Form("Last session restored: %d canvas tab(s), %d histogram(s)%s", (int)canvases.size(), nhists,
                                      nmissing ? Form(", %d not found", nmissing) : ""));
    return true;
}

//==================================================================================================
// Histogram Actions menu
//==================================================================================================

namespace
{
enum EHistActionKind
{
    kHAMethod,
    kHAToggle,
    kHAClassItem
};
const Int_t kHistActionsFirstId = 1000;
} // namespace

void CXMainWindow::FillHistActionsMenu()
{
    auto *menu = fMenuHistActions;
    while (menu->GetListOfEntries()->GetSize() > 0)
        menu->DeleteEntry(static_cast<TGMenuEntry *>(menu->GetListOfEntries()->First()));
    fHistActionsItems.clear();
    fHistActionsToggles->Delete();

    if (GetSelectedPad() == nullptr && fCanvas)
        fSelectedPad = fCanvas->cd(); // as GetHisto(): the current canvas when no pad was clicked
    TVirtualPad *pad = GetSelectedPad();
    TH1 *h           = pad ? GetHisto(pad) : nullptr;
    fHistActionsHist = h;
    fHistActionsPad  = pad;
    if (h == nullptr)
    {
        menu->AddLabel("No histogram in the selected pad");
        return;
    }
    menu->AddLabel(Form("%s::%s", h->ClassName(), h->GetName()));
    menu->AddSeparator();

    auto add = [&](const char *label, int kind, TObject *item) {
        Int_t id = kHistActionsFirstId + (Int_t)fHistActionsItems.size();
        fHistActionsItems.emplace_back(kind, item);
        menu->AddEntry(label, id);
        return id;
    };

    // same entries as the right-click menu (TRootContextMenu): the class menu list, with the *MENU* methods in
    // place of the standard list
    TClass *cl = h->IsA();
    for (TObject *o : *cl->GetMenuList())
    {
        auto *mi = static_cast<TClassMenuItem *>(o);
        switch (mi->GetType())
        {
        case TClassMenuItem::kPopupSeparator:
            menu->AddSeparator();
            break;
        case TClassMenuItem::kPopupUserFunction:
        {
            TString label = mi->GetTitle();
            if (mi->GetCalledObject() == nullptr && !mi->IsCallSelf())
                break;
            add(label, kHAClassItem, mi);
            break;
        }
        case TClassMenuItem::kPopupStandardList:
        {
            TList methods;
            cl->GetMenuItems(&methods);
            std::vector<TMethod *> sorted;
            for (TObject *m : methods)
                sorted.push_back(static_cast<TMethod *>(m));
            std::sort(sorted.begin(), sorted.end(), [](TMethod *a, TMethod *b) { return strcmp(a->GetName(), b->GetName()) < 0; });
            for (TMethod *m : sorted)
            {
                if (m->IsMenuItem() == kMenuToggle)
                {
                    auto *t = new TToggle;
                    t->SetToggledObject(h, m);
                    t->SetOnValue(1);
                    fHistActionsToggles->Add(t);
                    Int_t id = add(m->GetName(), kHAToggle, t);
                    if (t->GetState())
                        menu->CheckEntry(id);
                }
                else
                {
                    TString label = m->GetName();
                    if (m->GetListOfMethodArgs()->GetSize() > 0)
                        label += "...";
                    add(label, kHAMethod, m);
                }
            }
            break;
        }
        default:
            break;
        }
    }
}

void CXMainWindow::HandleHistActions(Int_t id)
{
    size_t i = (size_t)(id - kHistActionsFirstId);
    if (id < kHistActionsFirstId || i >= fHistActionsItems.size())
        return;
    TH1 *h           = fHistActionsHist;
    TVirtualPad *pad = fHistActionsPad;
    if (GetSelectedPad() == nullptr && fCanvas)
        fSelectedPad = fCanvas->cd();
    if (h == nullptr || !IsDrawn(h) || pad == nullptr || GetSelectedPad() != pad)
    {
        gbash_color->WarningMessage("The histogram of the selected pad changed: open the menu again");
        return;
    }
    if (fHistActionsCM == nullptr)
        fHistActionsCM = new TContextMenu("cx_hist_actions", "Histogram Actions");
    TContextMenu *cm = fHistActionsCM;
    cm->SetObject(h);
    cm->SetCalledObject(h);
    cm->SetCanvas(pad->GetCanvas());
    cm->SetPad(pad);
    cm->SetBrowser(nullptr);
    pad->cd();

    auto &item = fHistActionsItems[i];
    switch (item.first)
    {
    case kHAMethod:
        cm->Action(h, static_cast<TMethod *>(item.second));
        break;
    case kHAToggle:
        cm->Action(h, static_cast<TToggle *>(item.second));
        break;
    case kHAClassItem:
    {
        auto *mi = static_cast<TClassMenuItem *>(item.second);
        // as TRootContextMenu: a user function is called on the item's object (e.g. the main window)
        cm->SetCalledObject(mi->IsCallSelf() ? h : mi->GetCalledObject());
        cm->SetSelectedMenuItem(mi);
        cm->Action(mi);
        break;
    }
    }
    if (GetSelectedPad())
        RefreshPads();
}

void CXMainWindow::UpdateBinWidthTitle(TH1 *hist)
{
    if (hist == nullptr || hist->GetDimension() != 1 || strcmp(hist->GetName(), "hframe") == 0)
        return;
    TString ytitle = hist->GetYaxis()->GetTitle();
    TString base   = "Counts";
    if (!ytitle.Strip(TString::kBoth).IsNull())
    {
        // only titles that count something: keep the word, replace what follows (an older bin width)
        TPRegexp word("^\\s*(counts|entries|events)");
        TObjArray *m = word.MatchS(ytitle, "i");
        Bool_t ok = m->GetEntriesFast() > 1;
        if (ok)
            base = static_cast<TObjString *>(m->At(1))->GetString();
        delete m;
        if (!ok)
            return;
    }

    TAxis *ax = hist->GetXaxis();
    TString width;
    if (ax->GetXbins()->GetSize() > 0)
        width = "bin"; // variable bins
    else
    {
        // unit of the x axis: "Energy (keV)" or "Energy [keV]"
        TString unit;
        TPRegexp unit_re("[(\\[]\\s*([^()\\[\\]]+?)\\s*[)\\]]\\s*$");
        TObjArray *m = unit_re.MatchS(ax->GetTitle());
        if (m->GetEntriesFast() > 1)
            unit = static_cast<TObjString *>(m->At(1))->GetString();
        delete m;
        width = Form("%.4g", ax->GetBinWidth(1));
        if (!unit.IsNull())
            width += " " + unit;
    }
    hist->GetYaxis()->SetTitle(base + "/" + width);
}
