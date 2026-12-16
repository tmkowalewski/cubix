/********************************************************************************
 *   Dialog to set the beam flux of one run of an analysis suite: beam monitor  *
 *   counts, run time and beam shape, then compute the gammas per keV           *
 *                                                                              *
 *   This software is governed by the CeCILL-B license under French law.       *
 ********************************************************************************/

#ifndef CXRunFluxDialog_H
#define CXRunFluxDialog_H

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
class TGLabel;
class TGTextEntry;
class TGTextView;
class TH1;
class TH1D;

class CXRunFluxDialog : public TGTransientFrame
{
  public:
    //! Called once when the dialog closes: accepted (OK) and the edited flux (also on Cancel: the run file may
    //! have received objects)
    using Done = std::function<void(Bool_t accepted, const CXRunFlux &flux)>;

    //! What the dialog needs to know about the run
    struct RunInfo
    {
        std::string name;
        double beam_energy = 0., beam_fwhm = 0.; ///< keV
        double default_fwhm = 0.;                ///< keV, FWHM of the Gaussian beam shape when the run has none
        std::vector<std::string> files;          ///< histogram files of the run
        std::string preferred_file;              ///< the run file to propose (e.g. open in the file list)
    };

    //! Lists the histograms of a file (paths in the file), of dimension 1 and/or 2
    static std::vector<std::string> ListHistograms(const std::string &file, bool one_d, bool two_d);

  private:
    enum EButtons
    {
        kOK = 1,
        kCancel,
        kMonitorHist,
        kTimeRunInfo,
        kShapeChoose,
        kShapeNone,
        kShapeFit,
        kShapeDraw,
        kShapeMCMC,
        kShapeMethod,
        kCompute,
        kPlot
    };

    RunInfo fRun;
    CXFluxCalibration fCal;  ///< copy: updated by SetCalibration
    double fFWHMTolerance;
    CXRunFlux fFlux;         ///< being edited
    Done fDone;              //! result callback
    std::unique_ptr<TH1D> fPendingShape; ///< chosen beam shape, written into the run file at Compute / OK

    TGComboBox *fRunFile     = nullptr;
    TGTextEntry *fCounts     = nullptr;
    TGTextEntry *fCountsErr  = nullptr;
    TGLabel *fMonitorSource  = nullptr;
    TGTextEntry *fTime       = nullptr;
    TGLabel *fTimeSource     = nullptr;
    TGTextEntry *fLive       = nullptr;
    TGTextEntry *fLiveErr    = nullptr;
    TGLabel *fShapeSource    = nullptr;
    TGComboBox *fShapeUse    = nullptr; ///< histogram or fit
    TGTextEntry *fShapeLo    = nullptr; ///< range of the beam shape (keV; empty: the whole histogram)
    TGTextEntry *fShapeHi    = nullptr;
    TGTextEntry *fFitLo      = nullptr; ///< fit range (keV; empty: the shape's range)
    TGTextEntry *fFitHi      = nullptr;
    TGComboBox *fFitMethod   = nullptr; ///< least squares or Bayesian
    TGNumberEntry *fFitSteps = nullptr;
    TGNumberEntry *fFitBurn  = nullptr;
    TGNumberEntry *fFitCL    = nullptr;
    TGTextButton *fMCMCButton = nullptr;
    std::shared_ptr<CXBayesianFitter> fShapeSampler; ///< MCMC of the last Bayesian fit of the shape
    TGTextView *fResults     = nullptr;

    std::string RunFile();
    //! Reads the entries into fFlux; false on an invalid number
    Bool_t ReadEntries();
    //! The measured beam shape (pending, else flux/beam_shape of the run file); nullptr if none
    std::unique_ptr<TH1> MeasuredShape();
    //! Writes the pending beam shape into the run file
    Bool_t WritePendingShape();
    void UpdateLabels();
    void ShowResults();

  public:
    //! Not modal (so the plots it draws can be used while it is open): done is called when it closes
    CXRunFluxDialog(const TGWindow *main, const RunInfo &run, const CXFluxCalibration &cal, double fwhm_tolerance,
                    const CXRunFlux &flux, Done done);
    ~CXRunFluxDialog() override;

    //! The suite's flux calibration changed while the dialog is open: a computed flux must be computed again
    void SetCalibration(const CXFluxCalibration &cal);
    //! Calls done (once) and closes
    void Finish(Bool_t accepted);
    //! Closed by the window manager: as Cancel
    void CloseWindow() override { Finish(kFALSE); }
    //! The receiver of done is gone (suite closed): close without calling it
    void Detach() { fDone = nullptr; }

    void HandleButtons(Int_t id = -1);

    ClassDefOverride(CXRunFluxDialog, 0);
};

#endif
