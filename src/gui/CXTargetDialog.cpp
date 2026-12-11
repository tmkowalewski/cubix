/********************************************************************************
 *   Dialog to edit a target of an analysis suite (see CXTargetDialog.h)        *
 *                                                                              *
 *   This software is governed by the CeCILL-B license under French law.       *
 ********************************************************************************/

#include "CXTargetDialog.h"

#include <algorithm>
#include <cmath>
#include <sstream>

#include "TGButton.h"
#include "TGLabel.h"
#include "TGText.h"
#include "TGTextEdit.h"
#include "TGTextEntry.h"
#include "TGTextView.h"
#include "TString.h"
#include "TSystem.h"

#include "CXBashColor.h"
#include "CXMainWindow.h"

using namespace std;

namespace
{
    bool ReadValue(TGTextEntry *e, double &v, bool allow_empty)
    {
        TString s = TString(e->GetText()).Strip(TString::kBoth);
        if (s.IsNull())
        {
            v = 0.;
            return allow_empty;
        }
        if (!s.IsFloat()) return false;
        v = s.Atof();
        return std::isfinite(v);
    }

    string Number(double v)
    {
        ostringstream o;
        o.precision(10);
        o << v;
        return o.str();
    }
} // namespace

CXTargetDialog::CXTargetDialog(const TGWindow *main, CXSuiteTarget *target, const vector<string> &taken, Bool_t *accepted)
    : TGTransientFrame(gClient->GetRoot(), main, 760, 640), fResult(target), fAccepted(accepted), fTaken(taken)
{
    SetCleanup(kDeepCleanup);
    SetWindowName("Target");
    if (fAccepted) *fAccepted = kFALSE;
    if (fResult) fTarget = *fResult;

    auto *head = new TGLabel(this, "Disc target: the areal density of the isotope of interest follows from its mass, diameter, "
                                   "composition and isotopic composition.");
    head->SetTextJustify(kTextLeft);
    AddFrame(head, new TGLayoutHints(kLHintsTop | kLHintsLeft, 10, 10, 10, 5));

    // ---- name, sizes
    auto *gv = new TGGroupFrame(this, "Target", kVerticalFrame);
    gv->SetTextColor(CXblue);
    auto entry = [](TGCompositeFrame *f, const string &text, int width, const char *tip) {
        auto *e = new TGTextEntry(f, text.c_str());
        e->Resize(width, e->GetDefaultHeight());
        if (tip) e->SetToolTipText(tip);
        f->AddFrame(e, new TGLayoutHints(kLHintsCenterY | kLHintsLeft, 0, 5, 0, 0));
        return e;
    };
    auto label = [](TGCompositeFrame *f, const char *text, int width) {
        auto *l = new TGLabel(f, text);
        l->SetTextJustify(kTextLeft);
        if (width > 0)
        {
            l->ChangeOptions(l->GetOptions() | kFixedWidth);
            l->Resize(width, l->GetDefaultHeight());
        }
        f->AddFrame(l, new TGLayoutHints(kLHintsCenterY | kLHintsLeft, 0, 5, 0, 0));
    };
    auto value_row = [&](const char *text, double v, double e, TGTextEntry *&ve, TGTextEntry *&ee, const char *tip) {
        auto *hf = new TGHorizontalFrame(gv);
        label(hf, text, 190);
        ve = entry(hf, v > 0. ? Number(v) : "", 110, tip);
        label(hf, "+-", 0);
        ee = entry(hf, e > 0. ? Number(e) : "", 90, "Uncertainty (1 sd); empty or 0: exact");
        gv->AddFrame(hf, new TGLayoutHints(kLHintsTop | kLHintsLeft, 0, 0, 3, 3));
    };
    auto *hf = new TGHorizontalFrame(gv);
    label(hf, "Name", 190);
    fName = entry(hf, fTarget.name, 220, "Unique name of the target, chosen for each run");
    gv->AddFrame(hf, new TGLayoutHints(kLHintsTop | kLHintsLeft, 0, 0, 3, 3));
    value_row("Diameter (mm)", fTarget.diameter, fTarget.diameter_err, fDiameter, fDiameterErr, "Diameter of the disc");
    value_row("Total mass (g)", fTarget.mass, fTarget.mass_err, fMass, fMassErr, "Mass of the whole target (compound)");
    hf = new TGHorizontalFrame(gv);
    label(hf, "Isotope of interest", 190);
    fIsotope = entry(hf, fTarget.isotope, 110, "Isotope whose areal density is computed, e.g. 70Ge");
    gv->AddFrame(hf, new TGLayoutHints(kLHintsTop | kLHintsLeft, 0, 0, 3, 3));
    AddFrame(gv, new TGLayoutHints(kLHintsTop | kLHintsExpandX, 10, 10, 5, 5));

    // ---- composition tables
    auto *tables = new TGHorizontalFrame(this);
    auto *gc     = new TGGroupFrame(tables, "Composition: element   number   [error]", kVerticalFrame);
    gc->SetTextColor(CXblue);
    fComposition = new TGTextEdit(gc, 300, 170);
    gc->AddFrame(fComposition, new TGLayoutHints(kLHintsExpandX | kLHintsExpandY));
    auto *lc = new TGLabel(gc, "Atoms per formula unit: GeO2 is 'Ge 1' and 'O 2'.\nA formula on one line (GeO2) is also read.");
    lc->SetTextJustify(kTextLeft);
    gc->AddFrame(lc, new TGLayoutHints(kLHintsLeft, 0, 0, 5, 0));
    tables->AddFrame(gc, new TGLayoutHints(kLHintsExpandX | kLHintsExpandY, 0, 5, 0, 0));

    auto *ge = new TGGroupFrame(tables, "Isotopic composition: isotope   atom %   [error]", kVerticalFrame);
    ge->SetTextColor(CXblue);
    fEnrichment = new TGTextEdit(ge, 380, 170);
    ge->AddFrame(fEnrichment, new TGLayoutHints(kLHintsExpandX | kLHintsExpandY));
    auto *le = new TGLabel(ge, "Elements not listed: natural (TkN). Isotopes not listed of a listed\n"
                               "element share the rest, with their natural mass mix.");
    le->SetTextJustify(kTextLeft);
    ge->AddFrame(le, new TGLayoutHints(kLHintsLeft, 0, 0, 5, 0));
    auto *nat = new TGTextButton(ge, "Fill with natural abundances", kNatural);
    nat->SetToolTipText("Writes the natural isotopic composition (TkN database) of every element of the composition,\n"
                        "as a starting point to edit");
    nat->Connect("Clicked()", "CXTargetDialog", this, Form("HandleButtons(=%d)", kNatural));
    ge->AddFrame(nat, new TGLayoutHints(kLHintsLeft, 0, 0, 5, 0));
    tables->AddFrame(ge, new TGLayoutHints(kLHintsExpandX | kLHintsExpandY, 5, 0, 0, 0));
    AddFrame(tables, new TGLayoutHints(kLHintsTop | kLHintsExpandX | kLHintsExpandY, 10, 10, 5, 5));

    hf = new TGHorizontalFrame(this);
    label(hf, "Notes", 0);
    fNotes = entry(hf, fTarget.notes, 600, nullptr);
    AddFrame(hf, new TGLayoutHints(kLHintsTop | kLHintsExpandX, 10, 10, 5, 5));

    // ---- result
    auto *gr = new TGGroupFrame(this, "Areal density (Bayesian: posterior of the inputs sampled, flat physical priors)",
                                kVerticalFrame);
    gr->SetTextColor(CXblue);
    fResultView = new TGTextView(gr, 740, 170);
    gr->AddFrame(fResultView, new TGLayoutHints(kLHintsExpandX));
    auto *rf   = new TGHorizontalFrame(gr);
    auto *comp = new TGTextButton(rf, "Compute", kCompute);
    comp->SetToolTipText("Sample the posterior and show the areal density");
    comp->Connect("Clicked()", "CXTargetDialog", this, Form("HandleButtons(=%d)", kCompute));
    rf->AddFrame(comp, new TGLayoutHints(kLHintsLeft, 0, 5, 0, 0));
    auto *post = new TGTextButton(rf, "Plot posterior", kPosterior);
    post->SetToolTipText("Histogram of the posterior draws of the areal density, with the mean and the credible interval");
    post->Connect("Clicked()", "CXTargetDialog", this, Form("HandleButtons(=%d)", kPosterior));
    rf->AddFrame(post, new TGLayoutHints(kLHintsLeft, 5, 0, 0, 0));
    gr->AddFrame(rf, new TGLayoutHints(kLHintsLeft, 0, 0, 5, 0));
    AddFrame(gr, new TGLayoutHints(kLHintsTop | kLHintsExpandX, 10, 10, 5, 5));

    // ---- buttons
    auto *bf = new TGHorizontalFrame(this);
    auto *ok = new TGTextButton(bf, "OK", kOK);
    ok->SetToolTipText("Compute (if needed) and keep this target in the suite");
    ok->Connect("Clicked()", "CXTargetDialog", this, Form("HandleButtons(=%d)", kOK));
    bf->AddFrame(ok, new TGLayoutHints(kLHintsCenterY | kLHintsExpandX, 5, 5, 0, 0));
    auto *cancel = new TGTextButton(bf, "Cancel", kCancel);
    cancel->Connect("Clicked()", "CXTargetDialog", this, Form("HandleButtons(=%d)", kCancel));
    bf->AddFrame(cancel, new TGLayoutHints(kLHintsCenterY | kLHintsExpandX, 5, 5, 0, 0));
    bf->Resize(200, ok->GetDefaultHeight());
    AddFrame(bf, new TGLayoutHints(kLHintsBottom | kLHintsCenterX, 0, 0, 5, 10));

    fComposition->LoadBuffer(CXTarget::CompositionText(fTarget.elements).c_str());
    fEnrichment->LoadBuffer(CXTarget::EnrichmentText(fTarget.elements).c_str());
    ShowResult();
    if (fTarget.result.computed) fComputedState = State(); // an unchanged target keeps its result

    MapSubwindows();
    Resize(GetDefaultWidth(), GetDefaultHeight());
    CenterOnParent();
    MapWindow();
    gClient->WaitFor(this);
}

CXTargetDialog::~CXTargetDialog() = default; // kDeepCleanup

Bool_t CXTargetDialog::ReadFields()
{
    CXSuiteTarget t = fTarget;
    t.name          = TString(fName->GetText()).Strip(TString::kBoth).Data();
    if (t.name.empty() || t.name == "<none>")
    {
        gbash_color->ErrorMessage("Target: give it a name");
        return kFALSE;
    }
    if (find(fTaken.begin(), fTaken.end(), t.name) != fTaken.end())
    {
        gbash_color->ErrorMessage(Form("Target: the name %s is already used", t.name.c_str()));
        return kFALSE;
    }
    if (!ReadValue(fDiameter, t.diameter, false) || !(t.diameter > 0.) || !ReadValue(fDiameterErr, t.diameter_err, true))
    {
        gbash_color->ErrorMessage("Target: the diameter must be a positive number (mm), its error a number");
        return kFALSE;
    }
    if (!ReadValue(fMass, t.mass, false) || !(t.mass > 0.) || !ReadValue(fMassErr, t.mass_err, true))
    {
        gbash_color->ErrorMessage("Target: the mass must be a positive number (g), its error a number");
        return kFALSE;
    }
    t.diameter_err = fabs(t.diameter_err);
    t.mass_err     = fabs(t.mass_err);
    string error;
    if (!CXTarget::ParseComposition(fComposition->GetText()->AsString().Data(), t.elements, error) ||
        !CXTarget::ParseEnrichment(fEnrichment->GetText()->AsString().Data(), t.elements, error))
    {
        gbash_color->ErrorMessage(("Target: " + error).c_str());
        return kFALSE;
    }
    string sym;
    int A = 0;
    if (!CXTarget::ParseIsotope(fIsotope->GetText(), sym, A))
    {
        gbash_color->ErrorMessage("Target: isotope of interest expected as e.g. 70Ge");
        return kFALSE;
    }
    t.isotope = to_string(A) + sym;
    t.notes   = fNotes->GetText();
    fTarget   = t;
    return kTRUE;
}

string CXTargetDialog::State() const
{
    ostringstream o;
    o.precision(12);
    o << fTarget.diameter << " " << fTarget.diameter_err << " " << fTarget.mass << " " << fTarget.mass_err << " " << fTarget.isotope
      << "\n"
      << CXTarget::CompositionText(fTarget.elements) << CXTarget::EnrichmentText(fTarget.elements);
    return o.str();
}

Bool_t CXTargetDialog::Compute()
{
    string error;
    gSystem->ProcessEvents();
    if (!CXTarget::Compute(fTarget, error))
    {
        fComputedState.clear();
        ShowResult(error);
        gbash_color->ErrorMessage(("Target: " + error).c_str());
        return kFALSE;
    }
    fComputedState = State();
    ShowResult();
    return kTRUE;
}

void CXTargetDialog::ShowResult(const string &error)
{
    string text;
    if (!error.empty())
        text = "Cannot compute: " + error + "\n";
    else if (!fTarget.result.computed)
        text = "Not computed yet: Compute.\n";
    else
    {
        // the result part of the summary
        string s = CXTarget::Summary(fTarget);
        size_t p = s.find("\nAreal density");
        text     = p == string::npos ? s : s.substr(p + 1);
    }
    fResultView->LoadBuffer(text.c_str());
}

void CXTargetDialog::HandleButtons(Int_t id)
{
    if (id < 0)
    {
        auto *btn = (TGButton *)gTQSender;
        id        = btn->WidgetId();
    }
    switch (id)
    {
    case kNatural:
    {
        string error;
        vector<CXTargetElement> els = fTarget.elements;
        if (!CXTarget::ParseComposition(fComposition->GetText()->AsString().Data(), els, error))
        {
            gbash_color->ErrorMessage(("Target: " + error).c_str());
            return;
        }
        string text = CXTarget::NaturalEnrichmentText(els, error);
        if (!error.empty()) gbash_color->WarningMessage(("Target: " + error).c_str());
        fEnrichment->LoadBuffer(text.c_str());
        return;
    }
    case kCompute:
        if (ReadFields()) Compute();
        return;
    case kPosterior:
        if (!ReadFields()) return;
        if (fComputedState != State() && !Compute()) return;
        CXTarget::DrawPosterior(fTarget);
        return;
    case kOK:
        if (!ReadFields()) return;
        if (fComputedState != State() && !Compute()) return;
        if (fResult) *fResult = fTarget;
        if (fAccepted) *fAccepted = kTRUE;
        DeleteWindow();
        return;
    case kCancel: DeleteWindow(); return;
    default: return;
    }
}
