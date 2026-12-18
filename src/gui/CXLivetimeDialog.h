/********************************************************************************
 *   Dialog of the live fraction of each detector in a run of an analysis      *
 *   suite: from the rate of the 40K (1460 keV) line relative to the            *
 *   background runs, or entered by hand                                        *
 *                                                                              *
 *   This software is governed by the CeCILL-B license under French law.       *
 ********************************************************************************/

#ifndef CXLivetimeDialog_H
#define CXLivetimeDialog_H

#include "TGFrame.h"

#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "CXAnalysisSuite.h"

class TGLabel;
class TGTextEntry;

class CXLivetimeDialog : public TGTransientFrame
{
  public:
    using Overrides = std::map<std::string, std::pair<double, double>>;
    //! Live fractions of the run's detectors, computed from the suite as it is now (fits, reference rates)
    using Provider = std::function<std::vector<CXDetectorLivetime>()>;
    //! Called once when the dialog closes: accepted (OK) and the values entered by hand, by detector
    using Done = std::function<void(Bool_t accepted, const Overrides &overrides)>;

  private:
    enum EButtons
    {
        kOK = 1,
        kCancel,
        kRefresh,
        kClear,
        kUseFits
    };
    struct Row
    {
        std::string detector;
        TGLabel *fit = nullptr, *rate = nullptr, *ref = nullptr, *value = nullptr, *used = nullptr;
        TGTextEntry *override = nullptr, *override_err = nullptr;
    };

    std::string fRun;
    double fLine = 1460.82;
    Provider fProvider;
    Done fDone; //! result callback
    std::vector<CXDetectorLivetime> fLivetimes;
    std::vector<Row> fRows;
    TGLabel *fHeader = nullptr;
    TGLabel *fNotes  = nullptr;

    //! Reads the override entries: false (with the detector) when one is not valid
    bool ReadOverrides(Overrides &out, std::string &bad);
    void Update();

  public:
    CXLivetimeDialog(const TGWindow *main, const std::string &run, double line_keV, const Overrides &overrides,
                     Provider provider, Done done);
    ~CXLivetimeDialog() override;

    void Finish(Bool_t accepted);
    void CloseWindow() override { Finish(kFALSE); }
    //! The receiver of done is gone (suite closed): close without calling it
    void Detach() { fDone = nullptr, fProvider = nullptr; }
    const std::string &GetRun() const { return fRun; }

    void HandleButtons(Int_t id = -1);

    ClassDefOverride(CXLivetimeDialog, 0);
};

#endif
