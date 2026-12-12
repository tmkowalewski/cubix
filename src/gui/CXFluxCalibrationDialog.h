/********************************************************************************
 *   Dialog to edit and fit the flux calibration of an analysis suite: counts   *
 *   of the reference detector per beam-monitor count vs. beam energy, one      *
 *   polynomial per energy segment (least squares or Bayesian MCMC)             *
 *                                                                              *
 *   This software is governed by the CeCILL-B license under French law.       *
 ********************************************************************************/

#ifndef CXFluxCalibrationDialog_H
#define CXFluxCalibrationDialog_H

#include "TGFrame.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "CXSuiteFlux.h"

class CXBayesianFitter;
class TGComboBox;
class TGNumberEntry;
class TGTextButton;
class TGTextEdit;
class TGTextEntry;
class TGTextView;

class CXFluxCalibrationDialog : public TGTransientFrame
{
  public:
    //! Called once when the dialog closes: accepted (OK) and the edited calibration
    using Done = std::function<void(Bool_t accepted, const CXFluxCalibration &cal)>;

  private:
    enum EButtons
    {
        kOK = 1,
        kCancel,
        kImport,
        kFit,
        kMCMC,
        kMethod,
        kDraw
    };

    CXFluxCalibration fCal;           ///< being edited
    CXFluxCalibration fLastFit;       ///< last fit (of the suite, or done here): "Draw current fit"
    Done fDone;                       //! result callback
    std::vector<double> fRunEnergies; ///< marked on the plot

    TGTextEntry *fMonitor  = nullptr;
    TGTextEntry *fReference = nullptr;
    TGTextEdit *fPoints    = nullptr;
    TGTextEdit *fSegments  = nullptr;
    TGTextView *fMessages  = nullptr;
    TGComboBox *fMethod       = nullptr;
    TGNumberEntry *fSteps     = nullptr;
    TGNumberEntry *fBurnIn    = nullptr;
    TGNumberEntry *fBandCL    = nullptr;
    TGTextButton *fMCMCButton = nullptr;

    std::vector<std::shared_ptr<CXBayesianFitter>> fSamplers; //! MCMC samplers of the last fit (per segment)
    std::string fFittedState; //! tables and settings of the last fit: OK does not refit an unchanged calibration

    //! Reads the tables into fCal; false (and a message) when a line cannot be read
    Bool_t ReadTables();
    void FillTables();
    void ShowFit(const std::string &messages);
    //! Text of the tables and fit settings (to know if the last fit is still valid)
    std::string State();
    void UpdateMethod();
    //! Fits, shows the results and keeps the samplers
    void DoFit();

  public:
    //! Not modal (so the plots it draws can be used while it is open): done is called when it closes
    CXFluxCalibrationDialog(const TGWindow *main, const CXFluxCalibration &cal, const std::vector<double> &run_energies,
                            Done done);
    ~CXFluxCalibrationDialog() override;

    //! Calls done (once) and closes
    void Finish(Bool_t accepted);
    //! Closed by the window manager: as Cancel
    void CloseWindow() override { Finish(kFALSE); }
    //! The receiver of done is gone (suite closed): close without calling it
    void Detach() { fDone = nullptr; }

    void HandleButtons(Int_t id = -1);

    ClassDefOverride(CXFluxCalibrationDialog, 0);
};

#endif
