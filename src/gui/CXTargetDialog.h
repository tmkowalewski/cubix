/********************************************************************************
 *   Dialog to edit a target of an analysis suite and compute the areal        *
 *   density of an isotope (posterior from Bayesian sampling, CXSuiteTarget)    *
 *                                                                              *
 *   This software is governed by the CeCILL-B license under French law.       *
 ********************************************************************************/

#ifndef CXTargetDialog_H
#define CXTargetDialog_H

#include "TGFrame.h"

#include <string>
#include <vector>

#include "CXSuiteTarget.h"

class TGTextEdit;
class TGTextEntry;
class TGTextView;

class CXTargetDialog : public TGTransientFrame
{
    enum EButtons
    {
        kOK = 1,
        kCancel,
        kCompute,
        kPosterior,
        kNatural
    };

    CXSuiteTarget fTarget;            ///< being edited
    CXSuiteTarget *fResult;           ///< written on OK
    Bool_t *fAccepted;
    std::vector<std::string> fTaken;  ///< names of the other targets (must be unique)
    std::string fComputedState;       //! inputs of the last computation: OK does not recompute them

    TGTextEntry *fName = nullptr, *fDiameter = nullptr, *fDiameterErr = nullptr, *fMass = nullptr, *fMassErr = nullptr;
    TGTextEntry *fIsotope = nullptr, *fNotes = nullptr;
    TGTextEdit *fComposition = nullptr, *fEnrichment = nullptr;
    TGTextView *fResultView  = nullptr;

    //! Reads the fields into fTarget; false (and a message) when one cannot be read
    Bool_t ReadFields();
    std::string State() const;
    Bool_t Compute();
    void ShowResult(const std::string &error = "");

  public:
    //! Modal: returns when closed. taken: names of the other targets of the suite
    CXTargetDialog(const TGWindow *main, CXSuiteTarget *target, const std::vector<std::string> &taken, Bool_t *accepted);
    ~CXTargetDialog() override;

    void HandleButtons(Int_t id = -1);

    ClassDefOverride(CXTargetDialog, 0);
};

#endif
