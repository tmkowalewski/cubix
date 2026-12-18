/********************************************************************************
 *   Dialog to set the full-energy add-back efficiency of the detectors of an   *
 *   analysis suite: import of a fit function (TF1) from a ROOT file            *
 *                                                                              *
 *   This software is governed by the CeCILL-B license under French law.       *
 ********************************************************************************/

#ifndef CXEfficiencyDialog_H
#define CXEfficiencyDialog_H

#include "TGFrame.h"

#include <functional>
#include <map>
#include <string>
#include <vector>

#include "CXSuiteEfficiency.h"

class TGComboBox;
class TGLabel;
class TGTextEntry;
class TGTextView;

class CXEfficiencyDialog : public TGTransientFrame
{
  public:
    //! Called once when the dialog closes: accepted (OK) and the efficiencies changed in the dialog, by detector
    //! (an empty one: removed)
    using Done = std::function<void(Bool_t accepted, const std::map<std::string, CXDetectorEfficiency> &changed)>;

  private:
    enum EButtons
    {
        kOK = 1,
        kCancel,
        kBrowse,
        kList,
        kImport,
        kImportAll,
        kRemove,
        kEvaluate,
        kPlot
    };

    std::string fDetector;                                  ///< the detector of the dialog
    std::map<std::string, CXDetectorEfficiency> fEfficiency; ///< of every detector of the suite, being edited
    std::map<std::string, CXDetectorEfficiency> fChanged;    ///< those changed in the dialog
    std::string fReport;                                    ///< of the last "Import for all detectors"
    Done fDone;                                             //! result callback

    TGTextEntry *fFile     = nullptr;
    TGComboBox *fFunctions = nullptr;
    TGTextView *fSummary   = nullptr;
    TGTextEntry *fEnergy   = nullptr;
    TGLabel *fValue        = nullptr;

    //! Lists the TF1 of the file into the combo, preselecting the one of the detector
    void ListFunctions(const std::string &preferred = "");
    std::string SelectedFunction();
    void ShowSummary();
    void Evaluate();

  public:
    //! efficiencies: of every detector of the suite (empty ones included); detector: the one to edit. Not modal:
    //! done is called when it closes
    CXEfficiencyDialog(const TGWindow *main, const std::string &detector,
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
