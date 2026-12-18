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

#ifndef CXHist1DPlayer_H
#define CXHist1DPlayer_H

#include "CXAnalysisSuite.h"
#include "RQ_OBJECT.h"
#include "TGComboBox.h"
#include "TGFrame.h"
#include "TGNumberEntry.h"
#include "TObject.h"

#include <atomic>
#include <functional>
#include <memory>

using namespace std;

class CXMainWindow;
class TF1;
class TGraphErrors;
class TH1;
class TGCheckButton;
class TGListBox;
class TVirtualPad;
class TCanvas;
class CXArrow;
class CXHist1DPlayer;
class CXFit;
class CXBgdFit;
class CXWorkspace;
class TGLabel;
class CXBayesianFitter;
class TGTextButton;

class CXHist1DPlayer : public TGVerticalFrame
{
    RQ_OBJECT("CXHist1DPlayer");

  public:
    TGCheckButton *fUseLT, *fUseRT;
    TGCheckButton *fFixFWHM, *fFWHMFromWS, *fLinkFWHM, *fFixLT, *fFixRT, *fLinkLT, *fLinkRT, *fFixMean, *fFixAmpli;
    TGCheckButton *fBckStep, *fBckPol1, *fBckExp;
    TGCheckButton *fBckPol1_Bgd, *fBckExp_Bgd;
    TGNumberEntry* fFWHMSigma;
    TGNumberEntry* fNE_FWHM[3];
    TGNumberEntry* fNE_LT[3];
    TGNumberEntry* fNE_RT[3];
    TGTextEntry*   fFitOptions;

    bool   fUseStep        = true;
    bool   fUsePol1        = false;
    bool   fUseExp         = false;
    bool   fUseFWHM        = false;
    double fFWHMSigmaValue = 2.;

    bool fUseBgdPol1 = false;
    bool fUseBgdExp  = false;

    bool DoNewFit    = false;
    bool DoNewBgdFit = false;

  private:
    CXMainWindow* fMainWindow = nullptr;


    TGComboBox*    fMinimizer  = nullptr;
    TGComboBox*    fAlgorithm  = nullptr;
    TGNumberEntry* fTolenrance = nullptr;
    TGNumberEntry* fPrintLevel = nullptr;

    TGComboBox*    fMethod     = nullptr; ///< 0: frequentist (minimizer), 1: Bayesian (minimizer + MCMC)
    TGNumberEntry* fMCMCSteps  = nullptr;
    TGNumberEntry* fMCMCBurnIn = nullptr;
    TGCheckButton* fShowBand   = nullptr;
    TGNumberEntry* fBandCL     = nullptr; ///< percent

    // peak search (right click on a histogram: Find Peaks)
    Double_t fPeakSearchSigma     = 2.;   ///< TSpectrum sigma (bins)
    Double_t fPeakSearchThreshold = 0.05; ///< fraction of the highest peak
    Double_t fPeakSearchLabelSize = 0.03; ///< energy labels of the markers

    TList* fListOfFitObjects      = nullptr;
    TList* fListOfFitObjectsSaved = nullptr;
    TList* fListOfBgdFitObjects   = nullptr;
    TList* fTrash                 = nullptr; ///< removed fits, deleted at the end of the next HandleMouse

    vector<Float_t> fEnergies;
    vector<Float_t> fFitEnergies;
    vector<Float_t> fFitBackgd;

    TH1* fCurrentHist = nullptr;

    TF1*   fFitFunction         = nullptr;
    TF1*   fBackFunction        = nullptr;
    TF1*   fResidue             = nullptr;
    TList* fListOfPeakFunctions = nullptr;

    TGLabel*                          fSuiteLabel    = nullptr;
    TGTextButton*                     fStopFitButton    = nullptr; ///< peak fit group
    TGTextButton*                     fStopBgdFitButton = nullptr; ///< background fit group
    struct FitJobs;
    FitJobs* fJobs = nullptr; //! fits running in a worker thread (one at a time, queued)
    TGTextButton*                     fMCMCButton    = nullptr;
    std::shared_ptr<CXBayesianFitter> fLastBayes;      //! sampler of the last fit, if Bayesian
    TString                           fLastBayesTitle; //!

    CXFit*    fCurrentFit    = nullptr;
    CXBgdFit* fCurrentBgdFit = nullptr;

  public:
    CXHist1DPlayer(const TGCompositeFrame* MotherFrame, UInt_t w, UInt_t h);
    ~CXHist1DPlayer();

    Bool_t IsCurrentFit() { return DoNewFit; }

    void PeakSearch();
    //! Asks the peak search settings (filled with the current ones), clears the markers and searches
    void PeakSearchWithSettings();
    void PeakSearchClear();
    void NewFit();
    void NewBgdFit();
    void LastFit();

    void EndFit() { DoNewFit = false; }
    void EndBgdFit() { DoNewBgdFit = false; }
    void EmptyTrash();
    void DoFit();
    void DoBgdFit();
    void ClearFits();
    void ClearFitsOfCanvas(TCanvas* canvas);
    //! Removes the fits drawn on a pad (no redraw)
    void ClearFitsOfPad(TVirtualPad* pad);
    void RemoveFit(CXFit* fit);
    void RemoveBgdFit(CXBgdFit* fit);

    void HandleMouse(Int_t EventType, Int_t EventX, Int_t EventY, TObject* selected);
    void HandleMyButton();

    //! Runs work(stop) in the worker thread after the jobs already queued, then finish(stopped) in the GUI thread.
    //! work must check stop often and return early when it is set. owner: the fit, for CancelFits
    void QueueFitJob(TObject* owner, std::function<void(const std::atomic<bool>&)> work,
                     std::function<void(bool)> finish);
    //! Stops the running fit and drops the queued ones (Stop buttons)
    void StopFit();
    //! Drops the queued jobs of owner and stops its running one, without calling their finish (owner is being
    //! cleared). Does not wait: the GUI thread must never block on the worker (ROOT holds its global lock while
    //! a slot runs, and the fit needs it: deadlock). owner stays in use until IsFitRunning(owner) is false.
    void CancelFits(TObject* owner);
    //! A job of owner is queued or running
    Bool_t IsFitPending(TObject* owner);
    //! The worker thread is still running a job of owner (possibly cancelled): owner must not be deleted
    Bool_t IsFitRunning(TObject* owner);
    Bool_t IsFitting();
    //! Calls the finish of the job that ended, starts the next one
    void CheckFitJobs();
    //! Timer slot: CheckFitJobs, then deletes the cleared fits whose job has ended (safe: nothing on the stack)
    void FitJobsTimeout();

    CXMainWindow* GetMainWindow() { return fMainWindow; }
    void          SetMainWindow(CXMainWindow* w);

    void        UpdateMinimizer();
    const char* GetMinimizer() { return fMinimizer->GetSelectedEntry()->GetTitle(); }
    const char* GetAlgorithm() { return fAlgorithm->GetSelectedEntry()->GetTitle(); }
    Double_t    GetTolerance() { return fTolenrance->GetNumber(); }
    Int_t       GetPrintLevel() { return fPrintLevel->GetNumber(); }

    void     UpdateMethod(); ///< enables the MCMC options of the Bayesian method
    Bool_t   IsBayesian();
    Int_t    GetMCMCSteps();
    Int_t    GetMCMCBurnIn();
    Bool_t   ShowBand();
    //! confidence / credibility level of the band and of the Bayesian intervals (fraction)
    Double_t GetBandCL();

    void SaveFit();

    //! Keeps the sampler of the last fit (nullptr: the last fit was not Bayesian) for ShowMCMCPlots()
    void SetLastBayesianFit(std::shared_ptr<CXBayesianFitter> fitter, const TString& title);
    //! Trace (caterpillar) plots and posteriors of the last Bayesian fit
    void ShowMCMCPlots();

    //! Current state of the peak fit options
    CXFitSettings       GetFitSettings();
    //! Sets the peak fit options (used to redo a fit saved in an analysis suite)
    void                ApplyFitSettings(const CXFitSettings& settings);
    //! Recreates a fit from its record on hist (drawn in pad) and fits it
    void                RestoreFit(TH1* hist, TVirtualPad* pad, const CXFitRecord& record);
    //! Fits with a result drawn in pad
    std::vector<CXFit*> GetFitsOfPad(TVirtualPad* pad);
    //! Shows the name of the active analysis suite ("" = none)
    void                SetSuiteLabel(const TString& name);

    ClassDef(CXHist1DPlayer, 0);
};

#endif
