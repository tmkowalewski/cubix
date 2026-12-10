/********************************************************************************
 *   Dialog to edit and fit the flux calibration of an analysis suite: gammas   *
 *   per beam-monitor count as a function of the beam energy, fitted with one   *
 *   polynomial per energy segment (least squares or Bayesian MCMC)             *
 *                                                                              *
 *   This software is governed by the CeCILL-B license under French law.       *
 ********************************************************************************/

#ifndef CXFluxCalibrationDialog_H
#define CXFluxCalibrationDialog_H

#include "TGFrame.h"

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
    enum EButtons
    {
        kOK = 1,
        kCancel,
        kImport,
        kFit,
        kMCMC,
        kMethod
    };

    CXFluxCalibration fCal;           ///< being edited
    CXFluxCalibration *fResult;       ///< written on OK
    Bool_t *fAccepted;
    std::vector<double> fRunEnergies; ///< marked on the plot

    TGTextEntry *fMonitor  = nullptr;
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
    //! Modal: returns when closed. accepted tells if cal was replaced by the edited calibration
    CXFluxCalibrationDialog(const TGWindow *main, CXFluxCalibration *cal, const std::vector<double> &run_energies,
                            Bool_t *accepted);
    ~CXFluxCalibrationDialog() override;

    void HandleButtons(Int_t id = -1);

    ClassDefOverride(CXFluxCalibrationDialog, 0);
};

#endif
