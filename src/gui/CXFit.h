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

#ifndef CXFit_H
#define CXFit_H

#include "TObject.h"

#include "CXAnalysisSuite.h"

#include <atomic>
#include <sstream>
#include <vector>

class CXHist1DPlayer;
class TVirtualPad;
class TH1;
class TF1;
class CXArrow;
class CXWorkspace;
class TGraph;

class CXFit : public TObject
{
  private:
    CXHist1DPlayer* fPlayer       = nullptr;
    TList*          fListOfArrows = nullptr;
    TVirtualPad*    fPad          = nullptr;

    TH1* fHistogram = nullptr;

    TF1*   fFitFunction  = nullptr;
    TF1*   fBackFunction = nullptr;
    TF1*   fResidue      = nullptr;
    TGraph* fBand        = nullptr; ///< confidence / credible band of the fit function
    TList* fListOfPeaks  = nullptr;

    std::vector<Double_t> fEnergies;
    std::vector<Bool_t>   fFixedMean;
    std::vector<Double_t> fBackgd;

    CXWorkspace* fWorkspace = nullptr;

    std::ostringstream fsavedStream;

    Bool_t fBindFWHM = false;
    Bool_t fBindLT   = false;
    Bool_t fBindRT   = false;

    // state of the running fit (set by Fit(), read by the model, possibly in the worker thread)
    const std::atomic<bool>* fStopFlag      = nullptr; //! raised by Stop: the model returns 0
    Bool_t                   fUseBindFWHM   = false;   //! links of the last fit
    Bool_t                   fUseBindLT     = false;   //!
    Bool_t                   fUseBindRT     = false;   //!
    Bool_t                   fUpdatePending = false;   //! arrows changed while the fit was running

    CXFitRecord fRecord;           //! structured result of the last fit
    Bool_t      fHasResult = false; //!

  public:
    CXFit(TH1* hist, TVirtualPad* pad, CXHist1DPlayer* player, CXWorkspace* _workspace = nullptr);
    CXFit(const CXFit& other);            // Copy constructor
    CXFit& operator=(const CXFit& other) = delete;
    virtual ~CXFit();

    virtual TObject* Clone(const char* newname = "") const override;

    void UpdateFit(TH1* hist, TVirtualPad* pad, CXHist1DPlayer* player, CXWorkspace* _workspace = nullptr);

    void AddArrow(Double_t Energy, Bool_t MeanFixed = false);
    void RemoveArrow(CXArrow* arrow = nullptr);
    void DrawArrows();
    void Update();
    //! async: in the player's worker thread, results drawn when it ends (GUI); else synchronous
    void Fit(Bool_t async = kFALSE);

    Double_t DoubleTailedStepedGaussian(Double_t* xx, Double_t* pp);
    Double_t StepedBackground(Double_t* xx, Double_t* pp);
    Double_t PeakFunction(Double_t* xx, Double_t* pp);
    Double_t Residue(Double_t* xx, Double_t* pp);

    TVirtualPad* GetPad() { return fPad; }
    TH1*         GetHistogram() { return fHistogram; }
    TF1*         GetFitFunction() { return fFitFunction; }
    TF1*         GetBackFunction() { return fBackFunction; }
    TList*       GetListOfPeaks() { return fListOfPeaks; }
    TGraph*      GetBand() { return fBand; }

    //! Structured result of the last successful call to Fit()
    const CXFitRecord& GetRecord() const { return fRecord; }
    Bool_t             HasResult() const { return fHasResult; }

    void Clear(TVirtualPad* pad = nullptr);

    TString Save();

    void BindFWHM(Bool_t on);
    void BindLT(Bool_t on);
    void BindRT(Bool_t on);

    ClassDefOverride(CXFit, 0);
};

#endif
