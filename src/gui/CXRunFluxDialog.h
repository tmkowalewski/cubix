/********************************************************************************
 *   Dialog to set the beam flux of one run of an analysis suite: beam monitor  *
 *   counts, run time and beam shape, then compute the gammas per keV           *
 *                                                                              *
 *   This software is governed by the CeCILL-B license under French law.       *
 ********************************************************************************/

#ifndef CXRunFluxDialog_H
#define CXRunFluxDialog_H

#include "TGFrame.h"

#include <memory>
#include <string>
#include <vector>

#include "CXSuiteFlux.h"

class TGComboBox;
class TGLabel;
class TGTextEntry;
class TGTextView;
class TH1D;

class CXRunFluxDialog : public TGTransientFrame
{
  public:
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
        kCompute,
        kPlot
    };

    RunInfo fRun;
    const CXFluxCalibration &fCal;
    double fFWHMTolerance;
    CXRunFlux fFlux;         ///< being edited
    CXRunFlux *fResult;      ///< written on OK
    Bool_t *fAccepted;
    std::unique_ptr<TH1D> fPendingShape; ///< chosen beam shape, written into the run file at Compute / OK

    TGComboBox *fRunFile     = nullptr;
    TGTextEntry *fCounts     = nullptr;
    TGTextEntry *fCountsErr  = nullptr;
    TGLabel *fMonitorSource  = nullptr;
    TGTextEntry *fTime       = nullptr;
    TGLabel *fTimeSource     = nullptr;
    TGLabel *fShapeSource    = nullptr;
    TGTextView *fResults     = nullptr;

    std::string RunFile();
    //! Reads the entries into fFlux; false on an invalid number
    Bool_t ReadEntries();
    //! Writes the pending beam shape into the run file
    Bool_t WritePendingShape();
    void UpdateLabels();
    void ShowResults();

  public:
    //! Modal: returns when closed. accepted tells if flux was replaced
    CXRunFluxDialog(const TGWindow *main, const RunInfo &run, const CXFluxCalibration &cal, double fwhm_tolerance,
                    CXRunFlux *flux, Bool_t *accepted);
    ~CXRunFluxDialog() override;

    void HandleButtons(Int_t id = -1);

    ClassDefOverride(CXRunFluxDialog, 0);
};

#endif
