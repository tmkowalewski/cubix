/********************************************************************************
 *   Dialog to edit the corrections from the counts of the flux reference      *
 *   detector to the true gammas at the target                                  *
 *                                                                              *
 *   This software is governed by the CeCILL-B license under French law.       *
 ********************************************************************************/

#include "CXFluxCorrectionsDialog.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <sstream>

#include "TGButton.h"
#include "TGFileDialog.h"
#include "TGLabel.h"
#include "TGText.h"
#include "TGTextEdit.h"
#include "TGTextView.h"
#include "TSystem.h"

#include "CXBashColor.h"
#include "CXDialogBox.h"
#include "CXMainWindow.h"

using namespace std;

namespace
{
//! Lines of a table without comments and blank lines, separators turned into spaces (line numbers kept)
vector<pair<int, string>> TableLines(TGTextEdit *edit)
{
    vector<pair<int, string>> out;
    TString text = edit->GetText()->AsString();
    istringstream is(text.Data());
    string line;
    int n = 0;
    while (getline(is, line))
    {
        n++;
        for (auto &ch : line)
            if (ch == ',' || ch == ';' || ch == '\t') ch = ' ';
        auto first = line.find_first_not_of(' ');
        if (first == string::npos || line[first] == '#') continue;
        out.emplace_back(n, line);
    }
    return out;
}
} // namespace

CXFluxCorrectionsDialog::CXFluxCorrectionsDialog(const TGWindow *main, const CXFluxCalibration &cal,
                                                 const vector<double> &run_energies, Done done)
    : TGTransientFrame(gClient->GetRoot(), main, 760, 640), fCal(cal), fDone(std::move(done)), fRunEnergies(run_energies)
{
    SetCleanup(kDeepCleanup);
    SetWindowName("Flux corrections");
    const char *ref = fCal.reference.c_str();

    auto *head = new TGLabel(this, Form("Gammas at the target = C(E) x %s counts / %s efficiency / transmission "
                                        "(target -> %s); the flux divides them by t x f_L.",
                                        fCal.monitor.c_str(), ref, ref));
    head->SetTextJustify(kTextLeft);
    AddFrame(head, new TGLayoutHints(kLHintsTop | kLHintsLeft, 10, 10, 10, 5));

    // ---- efficiency
    auto *ge = new TGGroupFrame(this, Form("%s full-energy efficiency: E (keV)   efficiency   [error]", ref), kVerticalFrame);
    ge->SetTextColor(CXblue);
    fEfficiency = new TGTextEdit(ge, 740, 130);
    ge->AddFrame(fEfficiency, new TGLayoutHints(kLHintsExpandX | kLHintsExpandY));
    auto *ef  = new TGHorizontalFrame(ge);
    auto *imp = new TGTextButton(ef, "Import efficiency...", kImport);
    imp->SetToolTipText("Read E, efficiency [, error] columns from a text or CSV file (the header lines are skipped)");
    imp->Connect("Clicked()", "CXFluxCorrectionsDialog", this, Form("HandleButtons(=%d)", kImport));
    ef->AddFrame(imp, new TGLayoutHints(kLHintsLeft, 0, 5, 0, 0));
    auto *pe = new TGTextButton(ef, "Plot efficiency", kPlotEfficiency);
    pe->SetToolTipText("Points and the linear interpolation used, with the run energies marked");
    pe->Connect("Clicked()", "CXFluxCorrectionsDialog", this, Form("HandleButtons(=%d)", kPlotEfficiency));
    ef->AddFrame(pe, new TGLayoutHints(kLHintsLeft, 5, 0, 0, 0));
    ge->AddFrame(ef, new TGLayoutHints(kLHintsLeft, 0, 0, 5, 0));
    AddFrame(ge, new TGLayoutHints(kLHintsTop | kLHintsExpandX | kLHintsExpandY, 10, 10, 5, 5));

    // ---- absorbers
    auto *tables = new TGHorizontalFrame(this);
    auto *ga     = new TGGroupFrame(tables, Form("Absorbers target -> %s: name   thickness (cm)   [error]", ref), kVerticalFrame);
    ga->SetTextColor(CXblue);
    fAbsorbers = new TGTextEdit(ga, 330, 150);
    ga->AddFrame(fAbsorbers, new TGLayoutHints(kLHintsExpandX | kLHintsExpandY));
    auto *ia = new TGTextButton(ga, "Import absorbers...", kImportAbsorbers);
    ia->SetToolTipText("Read name, thickness [, error] columns from a text or CSV file (header lines are skipped);\n"
                       "an absorber already in the table is replaced");
    ia->Connect("Clicked()", "CXFluxCorrectionsDialog", this, Form("HandleButtons(=%d)", kImportAbsorbers));
    ga->AddFrame(ia, new TGLayoutHints(kLHintsLeft, 0, 0, 5, 0));
    tables->AddFrame(ga, new TGLayoutHints(kLHintsExpandX | kLHintsExpandY, 0, 5, 0, 0));
    auto *gl = new TGGroupFrame(tables, "Attenuation lengths: name   E (keV)   lambda (cm)   [error]", kVerticalFrame);
    gl->SetTextColor(CXblue);
    fLengths = new TGTextEdit(gl, 400, 150);
    gl->AddFrame(fLengths, new TGLayoutHints(kLHintsExpandX | kLHintsExpandY));
    auto *lf = new TGHorizontalFrame(gl);
    auto *il = new TGTextButton(lf, "Import lengths...", kImportLengths);
    il->SetToolTipText("Read name, E, lambda [, error] columns from a text or CSV file, or E, lambda [, error]\n"
                       "for one absorber whose name you give (header lines are skipped);\n"
                       "the lengths of the absorbers in the file replace their old ones");
    il->Connect("Clicked()", "CXFluxCorrectionsDialog", this, Form("HandleButtons(=%d)", kImportLengths));
    lf->AddFrame(il, new TGLayoutHints(kLHintsLeft, 0, 5, 0, 0));
    auto *pt = new TGTextButton(lf, "Plot transmission", kPlotTransmission);
    pt->SetToolTipText("exp(-x/lambda) of each absorber and their product, with the run energies marked");
    pt->Connect("Clicked()", "CXFluxCorrectionsDialog", this, Form("HandleButtons(=%d)", kPlotTransmission));
    lf->AddFrame(pt, new TGLayoutHints(kLHintsLeft, 5, 0, 0, 0));
    gl->AddFrame(lf, new TGLayoutHints(kLHintsLeft, 0, 0, 5, 0));
    tables->AddFrame(gl, new TGLayoutHints(kLHintsExpandX | kLHintsExpandY, 5, 0, 0, 0));
    AddFrame(tables, new TGLayoutHints(kLHintsTop | kLHintsExpandX | kLHintsExpandY, 10, 10, 5, 5));

    auto *note = new TGLabel(this, "lambda = 1/(mu/rho x rho). One energy: constant; several: log-log interpolation, "
                                   "the nearest value outside. Without efficiency, 1 is assumed.");
    note->SetTextJustify(kTextLeft);
    AddFrame(note, new TGLayoutHints(kLHintsTop | kLHintsLeft, 10, 10, 0, 5));

    // ---- values at the runs
    auto *gv = new TGGroupFrame(this, "At the run energies", kVerticalFrame);
    gv->SetTextColor(CXblue);
    fMessages = new TGTextView(gv, 740, 110);
    gv->AddFrame(fMessages, new TGLayoutHints(kLHintsExpandX));
    AddFrame(gv, new TGLayoutHints(kLHintsTop | kLHintsExpandX, 10, 10, 5, 5));

    // ---- buttons
    auto *bf = new TGHorizontalFrame(this);
    auto *ok = new TGTextButton(bf, "OK", kOK);
    ok->SetToolTipText("Keep these corrections in the suite (the fluxes already computed are recomputed)");
    ok->Connect("Clicked()", "CXFluxCorrectionsDialog", this, Form("HandleButtons(=%d)", kOK));
    bf->AddFrame(ok, new TGLayoutHints(kLHintsCenterY | kLHintsExpandX, 5, 5, 0, 0));
    auto *cancel = new TGTextButton(bf, "Cancel", kCancel);
    cancel->Connect("Clicked()", "CXFluxCorrectionsDialog", this, Form("HandleButtons(=%d)", kCancel));
    bf->AddFrame(cancel, new TGLayoutHints(kLHintsCenterY | kLHintsExpandX, 5, 5, 0, 0));
    bf->Resize(200, ok->GetDefaultHeight());
    AddFrame(bf, new TGLayoutHints(kLHintsBottom | kLHintsCenterX, 0, 0, 5, 10));

    FillTables();
    ShowValues();

    MapSubwindows();
    Resize(GetDefaultWidth(), GetDefaultHeight());
    CenterOnParent();
    MapWindow();
}

CXFluxCorrectionsDialog::~CXFluxCorrectionsDialog() = default; // kDeepCleanup

void CXFluxCorrectionsDialog::Finish(Bool_t accepted)
{
    Done done = std::move(fDone);
    fDone     = nullptr;
    if (done) done(accepted, fCal);
    DeleteWindow();
}

void CXFluxCorrectionsDialog::FillTables()
{
    ostringstream e, a, l;
    for (auto *o : {&e, &a, &l}) o->precision(10);
    for (auto &p : fCal.efficiency)
    {
        e << p.energy << "  " << p.value;
        if (p.error > 0.) e << "  " << p.error;
        e << "\n";
    }
    for (auto &ab : fCal.absorbers)
    {
        a << ab.name << "  " << ab.thickness;
        if (ab.thickness_err > 0.) a << "  " << ab.thickness_err;
        a << "\n";
        for (auto &x : ab.lengths)
        {
            l << ab.name << "  " << x.energy << "  " << x.length;
            if (x.error > 0.) l << "  " << x.error;
            l << "\n";
        }
    }
    fEfficiency->LoadBuffer(e.str().c_str());
    fAbsorbers->LoadBuffer(a.str().c_str());
    fLengths->LoadBuffer(l.str().c_str());
}

Bool_t CXFluxCorrectionsDialog::ReadTables(Bool_t strict)
{
    CXFluxCalibration c = fCal;
    c.efficiency.clear();
    c.absorbers.clear();

    for (auto &[n, line] : TableLines(fEfficiency))
    {
        istringstream ls(line);
        CXFluxEfficiencyPoint p;
        double err = 0.;
        if (!(ls >> p.energy >> p.value) || p.energy <= 0. || p.value <= 0.)
        {
            gbash_color->ErrorMessage(Form("Efficiency, line %d: expected E (keV) > 0, efficiency > 0 [, error]: '%s'", n, line.c_str()));
            return kFALSE;
        }
        if (ls >> err) p.error = fabs(err);
        c.efficiency.push_back(p);
    }
    sort(c.efficiency.begin(), c.efficiency.end(),
         [](const CXFluxEfficiencyPoint &a, const CXFluxEfficiencyPoint &b) { return a.energy < b.energy; });
    for (size_t i = 1; i < c.efficiency.size(); i++)
        if (c.efficiency[i].energy == c.efficiency[i - 1].energy)
        {
            gbash_color->ErrorMessage(Form("Efficiency: two points at %g keV", c.efficiency[i].energy));
            return kFALSE;
        }

    map<string, size_t> index;
    for (auto &[n, line] : TableLines(fAbsorbers))
    {
        istringstream ls(line);
        CXFluxAbsorber a;
        double err = 0.;
        if (!(ls >> a.name >> a.thickness) || a.thickness < 0.)
        {
            gbash_color->ErrorMessage(Form("Absorbers, line %d: expected name, thickness (cm) >= 0 [, error]: '%s'", n, line.c_str()));
            return kFALSE;
        }
        if (ls >> err) a.thickness_err = fabs(err);
        if (index.count(a.name))
        {
            gbash_color->ErrorMessage(Form("Absorbers: '%s' given twice (one line per absorber; names without spaces)", a.name.c_str()));
            return kFALSE;
        }
        index[a.name] = c.absorbers.size();
        c.absorbers.push_back(a);
    }
    for (auto &[n, line] : TableLines(fLengths))
    {
        istringstream ls(line);
        string name;
        CXFluxAttenuationLength x;
        double err = 0.;
        if (!(ls >> name >> x.energy >> x.length) || x.energy <= 0. || x.length <= 0.)
        {
            gbash_color->ErrorMessage(
                Form("Attenuation lengths, line %d: expected name, E (keV) > 0, lambda (cm) > 0 [, error]: '%s'", n, line.c_str()));
            return kFALSE;
        }
        if (ls >> err) x.error = fabs(err);
        if (!index.count(name))
        {
            gbash_color->ErrorMessage(Form("Attenuation lengths, line %d: no absorber named '%s'", n, name.c_str()));
            return kFALSE;
        }
        c.absorbers[index[name]].lengths.push_back(x);
    }
    for (auto &a : c.absorbers)
    {
        if (a.lengths.empty() && strict)
        {
            gbash_color->ErrorMessage(Form("Absorber '%s': no attenuation length", a.name.c_str()));
            return kFALSE;
        }
        sort(a.lengths.begin(), a.lengths.end(),
             [](const CXFluxAttenuationLength &x, const CXFluxAttenuationLength &y) { return x.energy < y.energy; });
        for (size_t i = 1; i < a.lengths.size(); i++)
            if (a.lengths[i].energy == a.lengths[i - 1].energy)
            {
                gbash_color->ErrorMessage(Form("Absorber '%s': two attenuation lengths at %g keV", a.name.c_str(), a.lengths[i].energy));
                return kFALSE;
            }
    }
    fCal = c;
    return kTRUE;
}

Bool_t CXFluxCorrectionsDialog::PickFile(string &name)
{
    static TString dir = gSystem->WorkingDirectory();
    static const char *types[] = {"CSV files", "*.csv", "Text files", "*.txt", "Data files", "*.dat",
                                  "All files", "*",     nullptr,      nullptr};
    TGFileInfo fi;
    fi.fFileTypes = types;
    fi.SetIniDir(dir);
    new TGFileDialog(gClient->GetRoot(), this, kFDOpen, &fi);
    if (fi.fFilename == nullptr) return kFALSE;
    dir  = fi.fIniDir;
    name = fi.fFilename;
    return kTRUE;
}

namespace
{
//! Factor to cm of a length unit
double ToCm(const TString &unit) { return unit == "mm" ? 0.1 : (unit == "m" ? 100. : 1.); }
} // namespace

void CXFluxCorrectionsDialog::ImportAbsorbers()
{
    if (!ReadTables(kFALSE)) return;
    string file, error;
    if (!PickFile(file)) return;
    TString unit = "cm";
    auto *diag   = new CXDialogBox(this, "Absorbers file");
    diag->AddCombo("Unit of the thickness columns", unit, {"cm", "mm", "m"});
    Bool_t ok = kFALSE;
    diag->Popup(&ok);
    if (!ok) return;
    vector<CXFluxAbsorber> read;
    int skipped = 0;
    if (!CXFluxCalibration::ReadAbsorbers(file, ToCm(unit), read, error, &skipped))
    {
        gbash_color->ErrorMessage(error.c_str());
        return;
    }
    // an absorber already in the table gets the new thickness and keeps its attenuation lengths
    for (auto &a : read)
    {
        auto it = find_if(fCal.absorbers.begin(), fCal.absorbers.end(), [&](const CXFluxAbsorber &b) { return b.name == a.name; });
        if (it == fCal.absorbers.end())
            fCal.absorbers.push_back(a);
        else
        {
            it->thickness     = a.thickness;
            it->thickness_err = a.thickness_err;
        }
    }
    FillTables();
    ShowValues();
    gbash_color->InfoMessage(Form("%zu absorber(s) read from %s%s", read.size(), file.c_str(),
                                  skipped ? Form(" (%d line(s) skipped)", skipped) : ""));
}

void CXFluxCorrectionsDialog::ImportLengths()
{
    if (!ReadTables(kFALSE)) return;
    string file, error;
    if (!PickFile(file)) return;
    TString eunit = "keV", lunit = "cm", name = fCal.absorbers.size() == 1 ? fCal.absorbers[0].name.c_str() : "";
    auto *diag = new CXDialogBox(this, "Attenuation lengths file");
    diag->AddCombo("Unit of the energy column", eunit, {"keV", "MeV"});
    diag->AddCombo("Unit of the attenuation lengths", lunit, {"cm", "mm", "m"});
    diag->Add("Absorber (when the file has no name column)", name);
    Bool_t ok = kFALSE;
    diag->Popup(&ok);
    if (!ok) return;
    map<string, vector<CXFluxAttenuationLength>> read;
    int skipped = 0;
    if (!CXFluxCalibration::ReadAttenuationLengths(file, eunit == "MeV" ? 1000. : 1., ToCm(lunit),
                                                   TString(name).Strip(TString::kBoth).Data(), read, error, &skipped))
    {
        gbash_color->ErrorMessage(error.c_str());
        return;
    }
    // the lengths of an absorber in the file replace its old ones
    size_t n = 0;
    for (auto &[absorber, lengths] : read)
    {
        auto it = find_if(fCal.absorbers.begin(), fCal.absorbers.end(), [&](const CXFluxAbsorber &a) { return a.name == absorber; });
        if (it == fCal.absorbers.end())
        {
            fCal.absorbers.emplace_back();
            it       = fCal.absorbers.end() - 1;
            it->name = absorber;
            gbash_color->WarningMessage(Form("Absorber '%s' added with a thickness of 0: set its thickness", absorber.c_str()));
        }
        it->lengths = lengths;
        n += lengths.size();
    }
    FillTables();
    ShowValues();
    gbash_color->InfoMessage(Form("%zu attenuation length(s) of %zu absorber(s) read from %s%s", n, read.size(), file.c_str(),
                                  skipped ? Form(" (%d line(s) skipped)", skipped) : ""));
}

void CXFluxCorrectionsDialog::ShowValues()
{
    ostringstream out;
    set<double> energies(fRunEnergies.begin(), fRunEnergies.end());
    energies.erase(0.);
    if (energies.empty()) out << "No run with a beam energy\n";
    for (double e : energies)
    {
        out << Form("%8.1f keV:  ", e);
        double eff = 1., deff = 0.;
        bool out_of_range = false;
        if (fCal.Efficiency(e, eff, deff, &out_of_range))
        {
            CXPosterior p = fCal.EfficiencyPosterior(e);
            out << Form("efficiency %.5g +- %.2g [%.5g, %.5g]%s", p.mean, p.sd, p.lo, p.hi,
                        out_of_range ? " (outside the table: nearest point)" : "");
        } else
            out << "efficiency not given (1)";
        string warning;
        fCal.Transmission(e, nullptr, &warning);
        if (fCal.absorbers.empty())
            out << ",  transmission 1";
        else
        {
            CXPosterior p = fCal.TransmissionPosterior(e);
            out << Form(",  transmission %.5f +- %.2g, 68 %% credible interval [%.5f, %.5f]", p.mean, p.sd, p.lo, p.hi);
        }
        while (!warning.empty() && warning.back() == '\n') warning.pop_back();
        for (auto &ch : warning)
            if (ch == '\n') ch = ';';
        if (!warning.empty()) out << "  (" << warning << ")";
        out << "\n";
    }
    fMessages->LoadBuffer(out.str().c_str());
}

void CXFluxCorrectionsDialog::HandleButtons(Int_t id)
{
    switch (id)
    {
    case kImport:
    {
        static TString dir = gSystem->WorkingDirectory();
        static const char *types[] = {"CSV files", "*.csv", "Text files", "*.txt", "Data files", "*.dat",
                                      "All files", "*",     nullptr,      nullptr};
        TGFileInfo fi;
        fi.fFileTypes = types;
        fi.SetIniDir(dir);
        new TGFileDialog(gClient->GetRoot(), this, kFDOpen, &fi);
        if (fi.fFilename == nullptr) return;
        dir = fi.fIniDir;
        TString unit = "keV";
        auto *diag   = new CXDialogBox(this, "Energy unit of the file");
        diag->AddCombo("Unit of the energy column", unit, {"keV", "MeV"});
        Bool_t ok = kFALSE;
        diag->Popup(&ok);
        if (!ok) return;
        if (!ReadTables(kFALSE)) return;
        string error;
        vector<CXFluxCalPoint> pts;
        if (!CXFluxCalibration::ReadPoints(fi.fFilename, unit == "MeV" ? 1000. : 1., pts, error))
        {
            gbash_color->ErrorMessage(error.c_str());
            return;
        }
        fCal.efficiency.clear();
        for (auto &p : pts) fCal.efficiency.push_back({p.energy, p.value, p.error});
        FillTables();
        ShowValues();
        gbash_color->InfoMessage(Form("%zu efficiency points read from %s", pts.size(), fi.fFilename));
        return;
    }
    case kImportAbsorbers: ImportAbsorbers(); return;
    case kImportLengths: ImportLengths(); return;
    case kPlotEfficiency:
        if (!ReadTables()) return;
        ShowValues();
        if (fCal.efficiency.empty())
            gbash_color->WarningMessage("No efficiency point: 1 is assumed");
        else
            CXFlux::DrawEfficiency(fCal, fRunEnergies);
        return;
    case kPlotTransmission:
        if (!ReadTables()) return;
        ShowValues();
        if (fCal.absorbers.empty())
            gbash_color->WarningMessage("No absorber: transmission 1");
        else
            CXFlux::DrawTransmission(fCal, fRunEnergies);
        return;
    case kOK:
        if (!ReadTables()) return;
        Finish(kTRUE);
        return;
    case kCancel: Finish(kFALSE); return;
    default: return;
    }
}
