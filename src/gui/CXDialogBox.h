/********************************************************************************
 *   Copyright (c) : Université de Lyon 1, CNRS/IN2P3, UMR5822,                 *
 *                   IP2I, F-69622 Villeurbanne Cedex, France                   *
 *   Contibutor(s) :                                                            *
 *      Jérémie Dudouet jeremie.dudouet@cnrs.fr [2023]                          *
 *                                                                              *
 *    This software is governed by the CeCILL-B license under French law and    *
 *    abiding by the  rules of distribution of free  software.  You can use,    *
 *    modify  and/ or  redistribute  the  software under  the  terms of  the    *
 *    CeCILL-B license as circulated by CEA, CNRS and INRIA at the following    *
 *    URL \"http://www.cecill.info\".                                           *
 *                                                                              *
 *    As a counterpart to the access  to the source code and rights to copy,    *
 *    modify  and redistribute granted  by the  license, users  are provided    *
 *    only with a limited warranty  and the software's author, the holder of    *
 *    the economic  rights, and the  successive licensors have  only limited    *
 *    liability.                                                                *
 *                                                                              *
 *    In this respect, the user's attention is drawn to the risks associated    *
 *    with loading,  using, modifying  and/or developing or  reproducing the    *
 *    software by the user in light of its specific status of free software,    *
 *    that  may mean that  it is  complicated to  manipulate, and  that also    *
 *    therefore  means that it  is reserved  for developers  and experienced    *
 *    professionals having in-depth  computer knowledge. Users are therefore    *
 *    encouraged  to load  and test  the software's  suitability  as regards    *
 *    their  requirements  in  conditions  enabling the  security  of  their    *
 *    systems  and/or data to  be ensured  and, more  generally, to  use and    *
 *    operate it in the same conditions as regards security.                    *
 *                                                                              *
 *    The fact that  you are presently reading this means  that you have had    *
 *    knowledge of the CeCILL-B license and that you accept its terms.          *
 ********************************************************************************/

#ifndef CXDialogBox_H
#define CXDialogBox_H

#include "TGFrame.h"

#include <map>
#include <vector>

class TGComboBox;
class TGTextEntry;

using namespace std;

class CXDialogBox : public  TGTransientFrame
{
private:

    enum EButtonsValues { kOK, kCancel };

    TGLayoutHints    *fL1;      ///< label layout
    TGLayoutHints    *fL2;      ///< text entry layout

    TList            *fWidgets; ///< label and text field widgets created in

    map<TString, TString* > fMappingOfReturnValues;
    map<TString, TGComboBox* > fCombos;
    map<TObject*, TGTextEntry* > fBrowseEntries;  ///< "Browse..." button -> its text entry
    map<TObject*, vector<TString> > fBrowseTypes; ///< "Browse..." button -> file types (description, pattern, ...)

    Bool_t *fAccepted = nullptr; ///< set to true when the dialog is closed with OK

public:
    CXDialogBox(const TGWindow *main = nullptr, const char *title = "ROOT Dialog");
    ~CXDialogBox() override;

    virtual void Add(const TString &argname, TString &value);

    //! Adds a drop-down list: value receives the text of the selected choice (initially selected if found)
    virtual void AddCombo(const TString &argname, TString &value, const std::vector<TString> &choices);
    //! Adds a file name entry with a "Browse..." button; file_types: pairs of description and pattern
    //! (e.g. {"ROOT files", "*.root"}), "All files" is added
    void AddFile(const TString &argname, TString &value, const std::vector<TString> &file_types = {});
    //! Slot of the "Browse..." buttons
    void BrowseFile();

    virtual void Popup();
    //! Same as Popup(), accepted tells if the dialog was closed with OK
    void Popup(Bool_t *accepted);

    void HandleButtons(int id=-1);

    void TabPressed();
    void ReturnPressed(){HandleButtons(kOK);}

    ClassDefOverride(CXDialogBox,0);
};

#endif
