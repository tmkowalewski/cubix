/********************************************************************************
 *   Dialog of the full-energy add-back efficiency of the detectors of an       *
 *   analysis suite: source data and simulation (CSV files of the efficiency    *
 *   toolkit), absolute efficiencies, scaled simulation and RadWare fit         *
 *                                                                              *
 *   This software is governed by the CeCILL-B license under French law.       *
 ********************************************************************************/

#ifndef CXEfficiencyDialog_H
#define CXEfficiencyDialog_H

#include "TGFrame.h"

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <utility>

#include "CXSuiteEfficiency.h"

class TGCheckButton;
class TGComboBox;
class TGLabel;
class TGNumberEntry;
class TGTextButton;
class TGTextEntry;
class TGTextView;
class CXBayesianFitter;

class CXEfficiencyDialog : public TGTransientFrame
{
  public:
    //! Called once when the dialog closes: accepted (OK), the calibration data (with its settings) and the fits
    //! changed in the dialog, by detector (an empty one: removed)
    using Done = std::function<void(Bool_t accepted, const CXEfficiencyData &data,
                                    const std::map<std::string, CXDetectorEfficiency> &changed)>;

  private:
    enum EButtons
    {
        kOK = 1,
        kCancel,
        kBrowse,   ///< + file index (5 files)
        kImport = 10,
        kCompute,
        kFit,
        kFitAll,
        kMCMC,
        kRemove,
        kEvaluate,
        kPlot,
        kMethod,
        kFixB
    };
    static constexpr int kNFiles = 5;

    std::string fDetector;                                       ///< the detector of the dialog
    std::map<std::string, std::pair<double, double>> fAngles;    ///< theta, phi of every suite detector (deg)
    CXEfficiencyData fData;                                      ///< being edited
    std::map<std::string, CXDetectorEfficiency> fEfficiency;     ///< of every suite detector, being edited
    std::map<std::string, CXDetectorEfficiency> fChanged;        ///< those changed in the dialog
    CXEfficiencyPoints fPoints;                                  ///< of fDetector from fData
    std::string fPointsError;                                    ///< why there are none
    std::string fReport;                                         ///< of the last "Fit all detectors"
    std::shared_ptr<CXBayesianFitter> fSampler;                  ///< last MCMC of fDetector
    Done fDone;                                                  //! result callback

    TGTextEntry *fFiles[kNFiles] = {};
    TGNumberEntry *fSimMin = nullptr, *fG = nullptr, *fB = nullptr, *fScale = nullptr;
    TGNumberEntry *fSteps = nullptr, *fBurn = nullptr, *fCL = nullptr;
    TGCheckButton *fFixB     = nullptr;
    TGComboBox *fMethod      = nullptr;
    TGTextButton *fMCMCButton = nullptr;
    TGTextView *fSummary     = nullptr;
    TGTextEntry *fEnergy     = nullptr;
    TGLabel *fValue          = nullptr;

    void ReadSettings();
    void ComputePoints();
    //! Fits a detector with the current settings; false with error
    bool FitDetector(const std::string &det, std::string &error, std::string &messages, bool keep_sampler);
    void ShowSummary();
    void Evaluate();

  public:
    //! angles: theta, phi of every detector of the suite; efficiencies: their fits (empty ones included);
    //! detector: the one shown. Not modal: done is called when it closes
    CXEfficiencyDialog(const TGWindow *main, const std::string &detector,
                       const std::map<std::string, std::pair<double, double>> &angles, const CXEfficiencyData &data,
                       const std::map<std::string, CXDetectorEfficiency> &efficiencies, Done done);
    ~CXEfficiencyDialog() override;

    //! Calls done (once) and closes
    void Finish(Bool_t accepted);
    //! Closed by the window manager: as Cancel
    void CloseWindow() override { Finish(kFALSE); }
    //! The receiver of done is gone (suite closed): close without calling it
    void Detach() { fDone = nullptr; }

    void HandleButtons(Int_t id = -1);

    ClassDefOverride(CXEfficiencyDialog, 0);
};

#endif
