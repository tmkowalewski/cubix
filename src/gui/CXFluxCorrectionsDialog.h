/********************************************************************************
 *   Dialog to edit the corrections from the counts of the flux reference      *
 *   detector (e.g. MOLLY) to the true gammas at the target: the efficiency    *
 *   of the reference detector and the absorbers between the target and it     *
 *                                                                              *
 *   This software is governed by the CeCILL-B license under French law.       *
 ********************************************************************************/

#ifndef CXFluxCorrectionsDialog_H
#define CXFluxCorrectionsDialog_H

#include "TGFrame.h"

#include <functional>
#include <vector>

#include "CXSuiteFlux.h"

class TGTextEdit;
class TGTextView;

class CXFluxCorrectionsDialog : public TGTransientFrame
{
  public:
    //! Called once when the dialog closes: accepted (OK) and the calibration with the edited corrections
    using Done = std::function<void(Bool_t accepted, const CXFluxCalibration &cal)>;

  private:
    enum EButtons
    {
        kOK = 1,
        kCancel,
        kImport,
        kPlotEfficiency,
        kPlotTransmission,
        kImportAbsorbers,
        kImportLengths
    };

    CXFluxCalibration fCal;           ///< being edited
    Done fDone;                       //! result callback
    std::vector<double> fRunEnergies; ///< marked on the plots, and values shown at them

    TGTextEdit *fEfficiency = nullptr;
    TGTextEdit *fAbsorbers  = nullptr;
    TGTextEdit *fLengths    = nullptr;
    TGTextView *fMessages   = nullptr;

    void FillTables();
    //! Reads the tables into fCal; false (and a message) when a line cannot be read
    //! strict: every absorber needs an attenuation length (off while importing)
    Bool_t ReadTables(Bool_t strict = kTRUE);
    //! Picks a text or CSV file
    Bool_t PickFile(std::string &name);
    void ImportAbsorbers();
    void ImportLengths();
    //! Efficiency and transmission at the run energies
    void ShowValues();

  public:
    //! Not modal (so the plots it draws can be used while it is open): done is called when it closes.
    //! Only the efficiency and the absorbers of the calibration are edited
    CXFluxCorrectionsDialog(const TGWindow *main, const CXFluxCalibration &cal, const std::vector<double> &run_energies,
                            Done done);
    ~CXFluxCorrectionsDialog() override;

    //! Calls done (once) and closes
    void Finish(Bool_t accepted);
    //! Closed by the window manager: as Cancel
    void CloseWindow() override { Finish(kFALSE); }
    //! The receiver of done is gone (suite closed): close without calling it
    void Detach() { fDone = nullptr; }

    void HandleButtons(Int_t id = -1);

    ClassDefOverride(CXFluxCorrectionsDialog, 0);
};

#endif
