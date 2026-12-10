/********************************************************************************
 *   Dialog to edit and fit the flux calibration of an analysis suite           *
 *                                                                              *
 *   This software is governed by the CeCILL-B license under French law.       *
 ********************************************************************************/

#include "CXFluxCalibrationDialog.h"

#include <algorithm>
#include <cmath>
#include <sstream>

#include "TGButton.h"
#include "TGFileDialog.h"
#include "TGLabel.h"
#include "TGText.h"
#include "TGTextEdit.h"
#include "TGTextEntry.h"
#include "TGTextView.h"
#include "TSystem.h"

#include "CXBashColor.h"
#include "CXDialogBox.h"
#include "CXMainWindow.h"

using namespace std;

CXFluxCalibrationDialog::CXFluxCalibrationDialog(const TGWindow *main, CXFluxCalibration *cal,
                                                 const vector<double> &run_energies, Bool_t *accepted)
    : TGTransientFrame(gClient->GetRoot(), main, 760, 600), fResult(cal), fAccepted(accepted), fRunEnergies(run_energies)
{
    SetCleanup(kDeepCleanup);
    SetWindowName("Flux calibration");
    if (fAccepted) *fAccepted = kFALSE;
    if (fResult) fCal = *fResult;

    auto *head = new TGLabel(this, "Number of gammas per beam-monitor count, C(E), for a beam of centroid E. "
                                   "One polynomial per energy segment (e.g. per mirror setting).");
    head->SetTextJustify(kTextLeft);
    AddFrame(head, new TGLayoutHints(kLHintsTop | kLHintsLeft, 10, 10, 10, 5));

    auto *hf = new TGHorizontalFrame(this);
    auto *l  = new TGLabel(hf, "Beam monitor:");
    l->SetTextColor(CXblue);
    hf->AddFrame(l, new TGLayoutHints(kLHintsCenterY | kLHintsLeft, 0, 5, 0, 0));
    fMonitor = new TGTextEntry(hf, fCal.monitor.c_str());
    fMonitor->Resize(120, fMonitor->GetDefaultHeight());
    fMonitor->SetToolTipText("Name of the beam monitor (e.g. MPAD), used in the labels");
    hf->AddFrame(fMonitor, new TGLayoutHints(kLHintsCenterY | kLHintsLeft));
    AddFrame(hf, new TGLayoutHints(kLHintsTop | kLHintsLeft, 10, 10, 5, 5));

    // ---- tables
    auto *tables = new TGHorizontalFrame(this);
    auto *gp     = new TGGroupFrame(tables, "Points: E (keV)   C   [dC]", kVerticalFrame);
    gp->SetTextColor(CXblue);
    fPoints = new TGTextEdit(gp, 330, 260);
    gp->AddFrame(fPoints, new TGLayoutHints(kLHintsExpandX | kLHintsExpandY));
    auto *imp = new TGTextButton(gp, "Import points...", kImport);
    imp->SetToolTipText("Read E, C [, dC] columns from a text or CSV file (the header lines are skipped)");
    imp->Connect("Clicked()", "CXFluxCalibrationDialog", this, Form("HandleButtons(=%d)", kImport));
    gp->AddFrame(imp, new TGLayoutHints(kLHintsLeft, 0, 0, 5, 0));
    tables->AddFrame(gp, new TGLayoutHints(kLHintsExpandX | kLHintsExpandY, 0, 5, 0, 0));

    auto *gs = new TGGroupFrame(tables, "Segments: Emin (keV)   Emax (keV)   degree   [label]", kVerticalFrame);
    gs->SetTextColor(CXblue);
    fSegments = new TGTextEdit(gs, 380, 260);
    gs->AddFrame(fSegments, new TGLayoutHints(kLHintsExpandX | kLHintsExpandY));
    auto *fit = new TGTextButton(gs, "Fit and plot", kFit);
    fit->Connect("Clicked()", "CXFluxCalibrationDialog", this, Form("HandleButtons(=%d)", kFit));
    gs->AddFrame(fit, new TGLayoutHints(kLHintsLeft, 0, 0, 5, 0));
    tables->AddFrame(gs, new TGLayoutHints(kLHintsExpandX | kLHintsExpandY, 5, 0, 0, 0));
    AddFrame(tables, new TGLayoutHints(kLHintsTop | kLHintsExpandX | kLHintsExpandY, 10, 10, 5, 5));

    // ---- fit results
    auto *gr = new TGGroupFrame(this, "Fit", kVerticalFrame);
    gr->SetTextColor(CXblue);
    fMessages = new TGTextView(gr, 740, 120);
    gr->AddFrame(fMessages, new TGLayoutHints(kLHintsExpandX));
    AddFrame(gr, new TGLayoutHints(kLHintsTop | kLHintsExpandX, 10, 10, 5, 5));

    // ---- buttons
    auto *bf = new TGHorizontalFrame(this);
    auto *ok = new TGTextButton(bf, "OK", kOK);
    ok->SetToolTipText("Fit and keep this calibration in the suite");
    ok->Connect("Clicked()", "CXFluxCalibrationDialog", this, Form("HandleButtons(=%d)", kOK));
    bf->AddFrame(ok, new TGLayoutHints(kLHintsCenterY | kLHintsExpandX, 5, 5, 0, 0));
    auto *cancel = new TGTextButton(bf, "Cancel", kCancel);
    cancel->Connect("Clicked()", "CXFluxCalibrationDialog", this, Form("HandleButtons(=%d)", kCancel));
    bf->AddFrame(cancel, new TGLayoutHints(kLHintsCenterY | kLHintsExpandX, 5, 5, 0, 0));
    bf->Resize(200, ok->GetDefaultHeight());
    AddFrame(bf, new TGLayoutHints(kLHintsBottom | kLHintsCenterX, 0, 0, 5, 10));

    FillTables();
    ShowFit("");

    MapSubwindows();
    Resize(GetDefaultWidth(), GetDefaultHeight());
    CenterOnParent();
    MapWindow();
    gClient->WaitFor(this);
}

CXFluxCalibrationDialog::~CXFluxCalibrationDialog() = default; // kDeepCleanup

void CXFluxCalibrationDialog::FillTables()
{
    ostringstream p, s;
    for (auto &pt : fCal.points)
    {
        p << pt.energy << "  " << pt.value;
        if (pt.error > 0.) p << "  " << pt.error;
        p << "\n";
    }
    for (auto &sg : fCal.segments) s << sg.emin << "  " << sg.emax << "  " << sg.degree << "  " << sg.label << "\n";
    fPoints->LoadBuffer(p.str().c_str());
    fSegments->LoadBuffer(s.str().c_str());
}

Bool_t CXFluxCalibrationDialog::ReadTables()
{
    CXFluxCalibration c = fCal;
    c.monitor           = fMonitor->GetText();
    if (c.monitor.empty()) c.monitor = "monitor";
    c.points.clear();
    c.segments.clear();

    TString text = fPoints->GetText()->AsString();
    istringstream ps(text.Data());
    string line;
    int n = 0;
    while (getline(ps, line))
    {
        n++;
        for (auto &ch : line)
            if (ch == ',' || ch == ';' || ch == '\t') ch = ' ';
        if (line.find_first_not_of(' ') == string::npos || line[line.find_first_not_of(' ')] == '#') continue;
        istringstream ls(line);
        CXFluxCalPoint p;
        if (!(ls >> p.energy >> p.value))
        {
            gbash_color->ErrorMessage(Form("Points, line %d: expected E (keV), C [, dC]: '%s'", n, line.c_str()));
            return kFALSE;
        }
        double e = 0.;
        if (ls >> e) p.error = fabs(e);
        c.points.push_back(p);
    }
    sort(c.points.begin(), c.points.end(), [](const CXFluxCalPoint &a, const CXFluxCalPoint &b) { return a.energy < b.energy; });

    text = fSegments->GetText()->AsString();
    istringstream ss(text.Data());
    n = 0;
    while (getline(ss, line))
    {
        n++;
        for (auto &ch : line)
            if (ch == ',' || ch == ';' || ch == '\t') ch = ' ';
        if (line.find_first_not_of(' ') == string::npos || line[line.find_first_not_of(' ')] == '#') continue;
        istringstream ls(line);
        CXFluxCalSegment s;
        if (!(ls >> s.emin >> s.emax >> s.degree) || !(s.emax > s.emin) || s.degree < 0)
        {
            gbash_color->ErrorMessage(
                Form("Segments, line %d: expected Emin < Emax (keV), degree >= 0 [, label]: '%s'", n, line.c_str()));
            return kFALSE;
        }
        getline(ls >> ws, s.label);
        c.segments.push_back(s);
    }
    sort(c.segments.begin(), c.segments.end(),
         [](const CXFluxCalSegment &a, const CXFluxCalSegment &b) { return a.emin < b.emin; });
    for (size_t i = 1; i < c.segments.size(); i++)
        if (c.segments[i].emin < c.segments[i - 1].emax)
        {
            gbash_color->ErrorMessage(Form("Segments [%g, %g] and [%g, %g] keV overlap", c.segments[i - 1].emin,
                                           c.segments[i - 1].emax, c.segments[i].emin, c.segments[i].emax));
            return kFALSE;
        }
    fCal = c;
    return kTRUE;
}

void CXFluxCalibrationDialog::ShowFit(const std::string &messages)
{
    ostringstream out;
    if (!messages.empty()) out << messages;
    for (size_t i = 0; i < fCal.segments.size(); i++)
    {
        const auto &s = fCal.segments[i];
        out << (s.label.empty() ? Form("segment %zu", i + 1) : s.label) << Form(" [%g, %g] keV, pol%d: ", s.emin, s.emax, s.degree);
        if (!s.fitted)
        {
            out << "not fitted\n";
            continue;
        }
        out << s.npoints << " points, ";
        if (s.weighted)
            out << Form("chi2/ndf = %.3g/%d", s.chi2, s.ndf);
        else
            out << Form("scatter %.2g %% (no point errors: unweighted)", 100. * s.rel_rms);
        out << "\n   C(E) =";
        for (size_t k = 0; k < s.params.size(); k++)
        {
            double err = sqrt(max(0., s.cov.size() == s.params.size() * s.params.size() ? s.cov[k * s.params.size() + k] : 0.));
            out << Form(" %s(%.5g +- %.2g)%s", k ? "+ " : "", s.params[k], err, k == 0 ? "" : (k == 1 ? " x" : Form(" x^%zu", k)));
        }
        out << "   (x = E/MeV)\n";
    }
    if (fCal.segments.empty()) out << "No segment: add one line per energy range, e.g. '3000 6200 2 mirror set A'\n";
    fMessages->LoadBuffer(out.str().c_str());
}

void CXFluxCalibrationDialog::HandleButtons(Int_t id)
{
    switch (id)
    {
    case kImport:
    {
        static TString dir = gSystem->WorkingDirectory();
        // one pattern per entry: TGFileDialog does not split "*.csv *.txt"
        static const char *types[] = {"CSV files", "*.csv", "Text files", "*.txt", "Data files", "*.dat",
                                      "All files", "*",     nullptr,      nullptr};
        TGFileInfo fi;
        fi.fFileTypes = types;
        fi.SetIniDir(dir);
        new TGFileDialog(gClient->GetRoot(), this, kFDOpen, &fi);
        if (fi.fFilename == nullptr) return;
        dir = fi.fIniDir;
        TString unit = "MeV";
        auto *diag   = new CXDialogBox(this, "Energy unit of the file");
        diag->AddCombo("Unit of the energy column", unit, {"MeV", "keV"});
        Bool_t ok = kFALSE;
        diag->Popup(&ok);
        if (!ok) return;
        if (!ReadTables()) return;
        string error;
        vector<CXFluxCalPoint> pts;
        if (!CXFluxCalibration::ReadPoints(fi.fFilename, unit == "MeV" ? 1000. : 1., pts, error))
        {
            gbash_color->ErrorMessage(error.c_str());
            return;
        }
        fCal.points = pts;
        FillTables();
        gbash_color->InfoMessage(Form("%zu flux calibration points read from %s", pts.size(), fi.fFilename));
        return;
    }
    case kFit:
    case kOK:
    {
        if (!ReadTables()) return;
        string messages;
        fCal.Fit(messages);
        ShowFit(messages);
        if (id == kFit)
        {
            CXFlux::DrawCalibration(fCal, fRunEnergies);
            return;
        }
        if (fResult) *fResult = fCal;
        if (fAccepted) *fAccepted = kTRUE;
        DeleteWindow();
        return;
    }
    case kCancel: DeleteWindow(); return;
    default: return;
    }
}
