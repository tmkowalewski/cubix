/********************************************************************************
 *   Detector sums of the runs of an analysis suite: see CXSuiteDetSums.h       *
 *                                                                              *
 *   This software is governed by the CeCILL-B license under French law.       *
 ********************************************************************************/

#include "CXSuiteDetSums.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <memory>
#include <set>

#include "TDirectory.h"
#include "TFile.h"
#include "TH1D.h"
#include "TH2.h"
#include "TKey.h"
#include "TROOT.h"
#include "TSystem.h"

using namespace std;

namespace
{
string Upper(string s)
{
    for (auto &c : s) c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
    return s;
}

string Trim(const string &s)
{
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

/// Name part of a CALibSort bin label: "4: C3E1" -> "C3E1"; an unnamed bin ("4", "") -> ""
string LabelName(const string &label)
{
    size_t colon = label.find(':');
    string name  = Trim(colon == string::npos ? label : label.substr(colon + 1));
    if (name.empty() || all_of(name.begin(), name.end(), [](char c) { return isdigit(static_cast<unsigned char>(c)); }))
        return "";
    return name;
}

bool SameAxis(const TAxis *a, const TAxis *b)
{
    if (a->GetNbins() != b->GetNbins()) return false;
    double tol = 1e-6 * max(1., fabs(a->GetXmax() - a->GetXmin()));
    return fabs(a->GetXmin() - b->GetXmin()) < tol && fabs(a->GetXmax() - b->GetXmax()) < tol;
}
} // namespace

map<string, vector<CXDetSums::Source>> CXDetSums::FindDetectors(TDirectory *file)
{
    map<string, vector<Source>> found;
    if (file == nullptr) return found;
    for (TObject *o : *file->GetListOfKeys())
    {
        auto *key = static_cast<TKey *>(o);
        if (string(key->GetName()) == kDirectory) continue;
        TClass *cl = TClass::GetClass(key->GetClassName());
        if (cl == nullptr || !cl->InheritsFrom(TDirectory::Class())) continue;
        auto *dir = file->GetDirectory(key->GetName());
        if (dir == nullptr) continue;
        auto *h = dir->Get<TH2>(kSource);
        if (h == nullptr) continue;
        for (int bin = 1; bin <= h->GetNbinsY(); bin++)
        {
            string name = LabelName(h->GetYaxis()->GetBinLabel(bin));
            if (!name.empty()) found[Upper(name)].push_back({key->GetName(), name, bin});
        }
    }
    return found;
}

bool CXDetSums::ParseSums(const string &text, vector<vector<string>> &sums, string &error)
{
    sums.clear();
    string cur;
    vector<string> parts;
    auto flush = [&](const string &s) { if (!Trim(s).empty()) parts.push_back(Trim(s)); };
    // a '+' with blanks around it stays inside its sum: "C1 + C5" is one sum
    string joined;
    for (size_t i = 0; i < text.size(); i++)
    {
        char c = text[i];
        if (c == ' ' || c == '\t')
        {
            size_t p = joined.find_last_not_of(" \t");
            size_t n = text.find_first_not_of(" \t", i);
            bool near_plus = (p != string::npos && joined[p] == '+') || (n != string::npos && text[n] == '+');
            if (near_plus) continue;
        }
        joined += c;
    }
    for (char c : joined)
    {
        if (c == ',' || c == ';' || c == ' ' || c == '\t' || c == '\n' || c == '\r')
        {
            flush(cur);
            cur.clear();
        }
        else
            cur += c;
    }
    flush(cur);

    set<string> seen_sums;
    for (auto &p : parts)
    {
        vector<string> dets;
        set<string> seen;
        size_t start = 0;
        while (true)
        {
            size_t plus = p.find('+', start);
            string d    = Trim(p.substr(start, plus == string::npos ? string::npos : plus - start));
            if (d.empty())
            {
                error = "empty detector name in '" + p + "'";
                return false;
            }
            if (!seen.insert(Upper(d)).second)
            {
                error = "detector " + d + " is twice in '" + p + "'";
                return false;
            }
            dets.push_back(d);
            if (plus == string::npos) break;
            start = plus + 1;
        }
        string key;
        for (auto &d : dets) key += Upper(d) + "+";
        if (seen_sums.insert(key).second) sums.push_back(dets);
    }
    if (sums.empty())
    {
        error = "no sum given";
        return false;
    }
    return true;
}

string CXDetSums::FormatSums(const vector<vector<string>> &sums)
{
    string s;
    for (size_t i = 0; i < sums.size(); i++)
    {
        if (i) s += ", ";
        for (size_t j = 0; j < sums[i].size(); j++) s += (j ? "+" : "") + sums[i][j];
    }
    return s;
}

string CXDetSums::SumName(const vector<string> &detectors)
{
    string name = kSource;
    for (size_t i = 0; i < detectors.size(); i++) name += (i == 0 ? "_" : "+") + detectors[i];
    return name;
}

TH1D *CXDetSums::Build(TDirectory *file, const vector<string> &detectors, string &error)
{
    if (detectors.empty())
    {
        error = "no detector";
        return nullptr;
    }
    auto found = FindDetectors(file);
    vector<Source> sources;
    for (auto &d : detectors)
    {
        auto it = found.find(Upper(d));
        if (it == found.end())
        {
            error = "detector " + d + " not found: no y-bin labelled '<index>: " + d + "' in any <module>/" + kSource;
            return nullptr;
        }
        if (it->second.size() > 1)
        {
            error = "detector " + d + " is in more than one module (" + it->second[0].module + ", " +
                    it->second[1].module + ")";
            return nullptr;
        }
        sources.push_back(it->second.front());
    }

    vector<string> names;
    for (auto &s : sources) names.push_back(s.name);
    string name = SumName(names), title;
    for (size_t i = 0; i < names.size(); i++) title += (i ? "+" : "") + names[i];
    title += " Add-back";

    TDirectory *sav = gDirectory;
    gROOT->cd(); // the projections must not belong to the file
    TH1D *sum         = nullptr;
    const TAxis *axis = nullptr;
    for (auto &s : sources)
    {
        auto *h2 = file->GetDirectory(s.module.c_str())->Get<TH2>(kSource);
        if (axis && !SameAxis(axis, h2->GetXaxis()))
        {
            error = "the energy axes of " + sources.front().module + "/" + kSource + " and " + s.module + "/" + kSource +
                    " differ";
            delete sum;
            sav->cd();
            return nullptr;
        }
        TH1D *p = h2->ProjectionX(Form("cx_detsum_tmp_%s", s.name.c_str()), s.bin, s.bin);
        p->SetDirectory(nullptr);
        if (sum == nullptr)
        {
            sum  = static_cast<TH1D *>(p->Clone(name.c_str()));
            sum->SetDirectory(nullptr);
            axis = h2->GetXaxis();
            sum->GetXaxis()->SetTitle(h2->GetXaxis()->GetTitle());
        }
        else
            sum->Add(p);
        delete p;
    }
    sav->cd();
    sum->SetTitle(title.c_str());
    sum->GetYaxis()->SetTitle("Counts");
    return sum;
}

bool CXDetSums::Create(const string &file, const vector<vector<string>> &sums, vector<string> &written, string &error)
{
    written.clear();
    if (file.empty() || gSystem->AccessPathName(file.c_str()))
    {
        error = "file not found: " + file;
        return false;
    }
    TDirectory *sav = gDirectory;
    unique_ptr<TFile> f(TFile::Open(file.c_str(), "UPDATE"));
    if (!f || f->IsZombie() || !f->IsWritable())
    {
        sav->cd();
        error = "cannot open " + file + " for writing";
        return false;
    }
    vector<unique_ptr<TH1D>> built;
    for (auto &dets : sums)
    {
        TH1D *h = Build(f.get(), dets, error);
        if (h == nullptr)
        {
            f->Close();
            sav->cd();
            return false;
        }
        built.emplace_back(h);
    }
    TDirectory *d = f->GetDirectory(kDirectory);
    if (d == nullptr) d = f->mkdir(kDirectory, "Detector sums of the add-back spectra (written by cubix)");
    if (d == nullptr)
    {
        f->Close();
        sav->cd();
        error = "cannot create " + file + ":" + kDirectory;
        return false;
    }
    for (auto &h : built)
    {
        d->WriteTObject(h.get(), h->GetName(), "WriteDelete"); // replaces only the older cycles of this name
        written.push_back(h->GetName());
    }
    f->Close();
    sav->cd();
    return true;
}
