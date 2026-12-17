/********************************************************************************
 *   Marker of an expected peak of the analysis suite on a 1D spectrum: an      *
 *   arrow above the peak with a label. It places itself above the data each    *
 *   time the pad is painted (zoom, log scale) and a click on it fits the peak. *
 *                                                                              *
 *   This software is governed by the CeCILL-B license under French law.       *
 ********************************************************************************/

#ifndef CXSuiteMarker_H
#define CXSuiteMarker_H

#include "TArrow.h"
#include "TString.h"

class CXSuiteManager;

class CXSuiteMarker : public TArrow
{
  public:
    enum EKind
    {
        kTransition,
        kKnownLine,
        kBranch ///< candidate decay: target = initial level id, final level energy in fFinalEnergy
    };

  private:
    CXSuiteManager *fManager = nullptr; //!
    Int_t fKind = kTransition;
    Int_t fTargetId = -1;     ///< transition or known line id
    TString fPeakType;        ///< full-energy, single-escape, double-escape
    Double_t fEnergy = 0.;    ///< expected peak position (keV)
    TString fLabel;           ///< text drawn above the arrow
    TString fInfo;            ///< status bar text
    Double_t fFinalEnergy = -1.; ///< kBranch: energy of the final level (suite or ENSDF)

  public:
    CXSuiteMarker() = default;
    CXSuiteMarker(CXSuiteManager *manager, Int_t kind, Int_t target_id, const char *peak_type, Double_t energy, const char *label,
                  const char *info);
    ~CXSuiteMarker() override = default;

    Int_t GetKind() const { return fKind; }
    Int_t GetTargetId() const { return fTargetId; }
    const TString &GetPeakType() const { return fPeakType; }
    Double_t GetEnergy() const { return fEnergy; }
    Double_t GetFinalEnergy() const { return fFinalEnergy; }
    const TString &GetLabel() const { return fLabel; }
    void SetFinalEnergy(Double_t e) { fFinalEnergy = e; }

    void Paint(Option_t *option = "") override;
    void ExecuteEvent(Int_t event, Int_t px, Int_t py) override;
    Int_t DistancetoPrimitive(Int_t px, Int_t py) override;
    char *GetObjectInfo(Int_t px, Int_t py) const override;

    ClassDefOverride(CXSuiteMarker, 0);
};

#endif
