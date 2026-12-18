/********************************************************************************
 *   Dialog of the live fraction of each detector in a run                      *
 *                                                                              *
 *   This software is governed by the CeCILL-B license under French law.       *
 ********************************************************************************/

#include "CXLivetimeDialog.h"

#include <cmath>
#include <map>
#include <sstream>

#include "TGButton.h"
#include "TGLabel.h"
#include "TGTextEntry.h"

#include "CXBashColor.h"
#include "CXMainWindow.h"

using namespace std;

namespace
{
const int kWidths[] = {60, 150, 150, 150, 150, 75, 65, 170}; ///< columns

TGLabel *Cell(TGCompositeFrame *row, int col, const char *text, bool bold = false)
{
    auto *l = new TGLabel(row, text);
    l->SetTextJustify(kTextLeft);
    if (bold) l->SetTextColor(CXblue);
    l->ChangeOptions(l->GetOptions() | kFixedWidth);
    l->SetWidth(kWidths[col]);
    row->AddFrame(l, new TGLayoutHints(kLHintsCenterY | kLHintsLeft, 0, 6, 0, 0));
    return l;
}

TGTextEntry *EntryCell(TGCompositeFrame *row, int col, const string &text)
{
    auto *e = new TGTextEntry(row, text.c_str());
    e->Resize(kWidths[col] - 8, e->GetDefaultHeight());
    row->AddFrame(e, new TGLayoutHints(kLHintsCenterY | kLHintsLeft, 0, 14, 0, 0));
    return e;
}

TGTextButton *AddButton(TGCompositeFrame *parent, CXLivetimeDialog *dlg, const char *text, int id, const char *tip)
{
    auto *b = new TGTextButton(parent, text, id);
    if (tip) b->SetToolTipText(tip);
    b->Connect("Clicked()", "CXLivetimeDialog", dlg, Form("HandleButtons(=%d)", id));
    parent->AddFrame(b, new TGLayoutHints(kLHintsLeft | kLHintsCenterY, 0, 5, 3, 3));
    return b;
}

string Value(double v, double e) { return e > 0. ? Form("%.4f +- %.4f", v, e) : Form("%.4f", v); }
} // namespace

CXLivetimeDialog::CXLivetimeDialog(const TGWindow *main, const string &run, double line_keV, const Overrides &overrides,
                                   Provider provider, Done done)
    : TGTransientFrame(gClient->GetRoot(), main, 900, 400), fRun(run), fLine(line_keV), fProvider(std::move(provider)),
      fDone(std::move(done))
{
    SetCleanup(kDeepCleanup);
    SetWindowName(Form("Live time: run %s", run.c_str()));

    fHeader = new TGLabel(this, "");
    fHeader->SetTextJustify(kTextLeft);
    AddFrame(fHeader, new TGLayoutHints(kLHintsTop | kLHintsLeft | kLHintsExpandX, 10, 10, 10, 5));

    auto *g = new TGGroupFrame(this, "Live fraction of each detector", kVerticalFrame);
    g->SetTextColor(CXblue);
    auto *hr = new TGHorizontalFrame(g);
    const char *heads[] = {"Detector", Form("%.1f keV fit: area", line_keV), "Rate (counts/s)", "Reference (counts/s)",
                           "From the fit", "Override", "+-", "Used"};
    for (int c = 0; c < 8; c++) Cell(hr, c, heads[c], true);
    g->AddFrame(hr, new TGLayoutHints(kLHintsTop | kLHintsLeft, 0, 0, 3, 3));

    fLivetimes = fProvider ? fProvider() : vector<CXDetectorLivetime>();
    for (auto &lt : fLivetimes)
    {
        Row row;
        row.detector = lt.detector;
        auto *hf     = new TGHorizontalFrame(g);
        Cell(hf, 0, lt.detector.c_str());
        row.fit   = Cell(hf, 1, "");
        row.rate  = Cell(hf, 2, "");
        row.ref   = Cell(hf, 3, "");
        row.value = Cell(hf, 4, "");
        string v, e;
        auto it = overrides.find(lt.detector);
        if (it != overrides.end())
        {
            v = Form("%g", it->second.first);
            if (it->second.second > 0.) e = Form("%g", it->second.second);
        }
        row.override = EntryCell(hf, 5, v);
        row.override->SetToolTipText(Form("Live fraction of %s in this run entered by hand, in ]0, 1.5]\n"
                                          "(empty: the value from the fit). Enter: update 'Used'",
                                          lt.detector.c_str()));
        row.override->Connect("ReturnPressed()", "CXLivetimeDialog", this, Form("HandleButtons(=%d)", kRefresh));
        row.override_err = EntryCell(hf, 6, e);
        row.override_err->SetToolTipText("Error of the value entered (empty: none)");
        row.override_err->Connect("ReturnPressed()", "CXLivetimeDialog", this, Form("HandleButtons(=%d)", kRefresh));
        row.used = Cell(hf, 7, "");
        g->AddFrame(hf, new TGLayoutHints(kLHintsTop | kLHintsLeft, 0, 0, 1, 1));
        fRows.push_back(row);
    }
    AddFrame(g, new TGLayoutHints(kLHintsTop | kLHintsExpandX, 10, 10, 5, 5));

    fNotes = new TGLabel(this, "");
    fNotes->SetTextJustify(kTextLeft | kTextTop);
    AddFrame(fNotes, new TGLayoutHints(kLHintsTop | kLHintsLeft | kLHintsExpandX, 12, 10, 3, 3));

    auto *bf = new TGHorizontalFrame(this);
    AddButton(bf, this, "Refresh", kRefresh,
              "Recompute from the suite as it is now: fits of the line saved since the window opened,\n"
              "reference rates, run time; and update 'Used' from the overrides");
    AddButton(bf, this, "Use the fits", kUseFits, "Clear the overrides of the detectors whose value comes from a fit");
    AddButton(bf, this, "Clear overrides", kClear, "Clear every override");
    auto *right = new TGHorizontalFrame(bf);
    AddButton(right, this, "OK", kOK, "Keep the overrides in the suite");
    AddButton(right, this, "Cancel", kCancel, "Close without changing the suite");
    bf->AddFrame(right, new TGLayoutHints(kLHintsRight));
    AddFrame(bf, new TGLayoutHints(kLHintsBottom | kLHintsExpandX, 10, 10, 5, 10));

    Update();
    MapSubwindows();
    Resize(GetDefaultWidth(), GetDefaultHeight());
    CenterOnParent();
    MapWindow();
}

CXLivetimeDialog::~CXLivetimeDialog() = default; // kDeepCleanup

bool CXLivetimeDialog::ReadOverrides(Overrides &out, string &bad)
{
    out.clear();
    for (auto &r : fRows)
    {
        TString v = TString(r.override->GetText()).Strip(TString::kBoth), e = TString(r.override_err->GetText()).Strip(TString::kBoth);
        if (v.IsNull())
        {
            if (!e.IsNull())
            {
                bad = r.detector + ": an error without a value";
                return false;
            }
            continue;
        }
        if (!v.IsFloat() || (!e.IsNull() && !e.IsFloat()) || !(v.Atof() > 0.) || v.Atof() > 1.5 || (!e.IsNull() && e.Atof() < 0.))
        {
            bad = r.detector + ": the value must be in ]0, 1.5] and the error >= 0";
            return false;
        }
        out[r.detector] = {v.Atof(), e.IsNull() ? 0. : e.Atof()};
    }
    return true;
}

void CXLivetimeDialog::Update()
{
    // the run time is the same for every detector
    double run_time = 0.;
    for (auto &lt : fLivetimes)
        if (lt.run_time > 0.) run_time = lt.run_time;
    fHeader->SetText(Form("Run %s: live fraction = rate of the %.2f keV line / its rate in the background runs.   Run time: %s",
                          fRun.c_str(), fLine, run_time > 0. ? Form("%.0f s", run_time) : "not set (Beam flux...)"));

    Overrides ov;
    string bad;
    const bool valid = ReadOverrides(ov, bad);
    ostringstream notes;
    map<string, string> missing; ///< reason -> detectors
    for (size_t i = 0; i < fRows.size() && i < fLivetimes.size(); i++)
    {
        auto &r  = fRows[i];
        auto &lt = fLivetimes[i];
        r.fit->SetText(lt.observation_id >= 0 ? Form("%.0f +- %.0f  (#%d)", lt.area, lt.area_err, lt.observation_id) : "-");
        r.rate->SetText(lt.rate > 0. ? Form("%.4g +- %.2g", lt.rate, lt.rate_err) : "-");
        r.ref->SetText(lt.ref_rate > 0. ? Form("%.4g +- %.2g", lt.ref_rate, lt.ref_rate_err) : "not set");
        r.value->SetText(lt.computed ? Value(lt.value, lt.value_err).c_str() : "-");
        auto it = ov.find(r.detector);
        if (valid && it != ov.end())
            r.used->SetText((Value(it->second.first, it->second.second) + "  manual").c_str());
        else if (lt.computed)
            r.used->SetText((Value(lt.value, lt.value_err) + "  fit").c_str());
        else
            r.used->SetText("unknown");
        if (!lt.computed && !lt.missing.empty()) missing[lt.missing] += (missing[lt.missing].empty() ? "" : " ") + lt.detector;
        if (!lt.warning.empty()) notes << lt.detector << ": " << lt.warning << "\n";
    }
    for (auto &[why, dets] : missing) notes << dets << ": " << why << "\n";
    if (!valid) notes << "Override not valid: " << bad << "\n";
    string n = notes.str();
    fNotes->SetText(n.empty() ? " " : n.c_str());
    Layout();
    Resize(GetDefaultSize());
}

void CXLivetimeDialog::Finish(Bool_t accepted)
{
    Overrides ov;
    string bad;
    if (accepted && !ReadOverrides(ov, bad))
    {
        gbash_color->ErrorMessage(("Live time not saved: " + bad).c_str());
        return;
    }
    Done done = std::move(fDone);
    fDone     = nullptr;
    if (done) done(accepted, ov);
    DeleteWindow();
}

void CXLivetimeDialog::HandleButtons(Int_t id)
{
    switch (id)
    {
    case kRefresh:
        if (fProvider)
        {
            auto lts = fProvider();
            if (lts.size() == fLivetimes.size()) fLivetimes = lts; // detectors added or removed: reopen the window
        }
        Update();
        return;
    case kUseFits:
        for (size_t i = 0; i < fRows.size() && i < fLivetimes.size(); i++)
            if (fLivetimes[i].computed) fRows[i].override->SetText(""), fRows[i].override_err->SetText("");
        Update();
        return;
    case kClear:
        for (auto &r : fRows) r.override->SetText(""), r.override_err->SetText("");
        Update();
        return;
    case kOK: Finish(kTRUE); return;
    case kCancel: Finish(kFALSE); return;
    default: return;
    }
}
