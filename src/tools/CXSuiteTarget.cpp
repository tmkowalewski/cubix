/********************************************************************************
 *   Targets of an analysis suite (see CXSuiteTarget.h)                         *
 *                                                                              *
 *   This software is governed by the CeCILL-B license under French law.       *
 ********************************************************************************/

#include "CXSuiteTarget.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <ctime>
#include <map>
#include <regex>
#include <set>
#include <sstream>

#include "TCanvas.h"
#include "TColor.h"
#include "TH1D.h"
#include "TLatex.h"
#include "TLine.h"
#include "TMath.h"
#include "TROOT.h"
#include "TRandom3.h"
#include "TString.h"

#include "CXNRFKinematics.h"

#include "tkmanager.h"
#include "tknucleus.h"

using namespace std;

namespace
{
    string Trim(const string &s)
    {
        size_t a = s.find_first_not_of(" \t\r\n");
        if (a == string::npos) return "";
        size_t b = s.find_last_not_of(" \t\r\n");
        return s.substr(a, b - a + 1);
    }

    bool ReadNumber(const string &s, double &v)
    {
        try
        {
            size_t pos = 0;
            v          = stod(s, &pos);
            return pos == s.size() && isfinite(v);
        } catch (const exception &)
        {
            return false;
        }
    }

    //! Lines of a text, commas and semicolons also separate entries; '#' starts a comment
    vector<string> Entries(const string &text)
    {
        vector<string> out;
        string t = text;
        for (auto &c : t)
            if (c == ',' || c == ';') c = '\n';
        istringstream in(t);
        string line;
        while (getline(in, line))
        {
            size_t h = line.find('#');
            if (h != string::npos) line.erase(h);
            line = Trim(line);
            if (!line.empty()) out.push_back(line);
        }
        return out;
    }

    vector<string> Tokens(const string &s)
    {
        vector<string> v;
        istringstream in(s);
        string t;
        while (in >> t) v.push_back(t);
        return v;
    }

    string Now()
    {
        time_t t = time(nullptr);
        char buf[32];
        strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", localtime(&t));
        return buf;
    }

    string Number(double v)
    {
        ostringstream o;
        o.precision(10);
        o << v;
        return o.str();
    }

    //! Sample of a positive quantity: Gaussian likelihood x +- s times a flat prior on x > 0
    bool PositiveDraw(TRandom3 &rng, double x, double s, double &out)
    {
        if (!(s > 0.))
        {
            out = x;
            return x > 0.;
        }
        for (int i = 0; i < 10000; i++)
        {
            out = rng.Gaus(x, s);
            if (out > 0.) return true;
        }
        return false;
    }

    //! One component of the isotopic composition of an element in the sampling
    struct Component
    {
        int A       = 0;  ///< 0: the isotopes not listed, together
        double mass = 0.; ///< u
        double mu = 0., s = 0.; ///< atom percent and its error (0: fixed)
    };

    struct ElementModel
    {
        const CXTargetElement *element = nullptr;
        vector<Component> comps;
        vector<int> free_comps;  ///< with an error: sampled under the sum constraint
        double free_total = 0.;  ///< 100 % minus the fixed components
        double sum_var    = 0.;  ///< sum of the variances of the free components
        double scale      = 1.;  ///< all fixed: renormalization to 100 %
        int interest      = -1;  ///< component of the isotope of interest
    };
} // namespace

// ====================================================================== text

string CXSuiteTarget::Formula() const
{
    string f;
    for (auto &e : elements)
    {
        f += e.symbol;
        if (e.count != 1.) f += Number(e.count);
    }
    return f;
}

string CXTarget::NormalizeSymbol(const string &s)
{
    string out = Trim(s);
    for (size_t i = 0; i < out.size(); i++) out[i] = i == 0 ? toupper((unsigned char)out[i]) : tolower((unsigned char)out[i]);
    return out;
}

bool CXTarget::ParseIsotope(const string &in, string &symbol, int &A)
{
    static const regex mass_first("^\\s*([0-9]+)\\s*-?\\s*([A-Za-z]{1,3})\\s*$");
    static const regex symbol_first("^\\s*([A-Za-z]{1,3})\\s*-?\\s*([0-9]+)\\s*$");
    smatch m;
    if (regex_match(in, m, mass_first))
    {
        A      = stoi(m[1].str());
        symbol = NormalizeSymbol(m[2].str());
    } else if (regex_match(in, m, symbol_first))
    {
        A      = stoi(m[2].str());
        symbol = NormalizeSymbol(m[1].str());
    } else
        return false;
    return A > 0;
}

bool CXTarget::ParseComposition(const string &text, vector<CXTargetElement> &elements, string &error)
{
    static const regex formula("^([A-Z][a-z]{0,2}([0-9]*\\.?[0-9]*))+$");
    static const regex formula_part("([A-Z][a-z]{0,2})([0-9]*\\.?[0-9]*)");
    static const regex symbol_re("^[A-Za-z]{1,3}$");
    vector<CXTargetElement> out;
    set<string> seen;
    auto add = [&](const string &sym, double count, double err) {
        CXTargetElement e;
        e.symbol    = NormalizeSymbol(sym);
        e.count     = count;
        e.count_err = fabs(err);
        if (!(count > 0.))
        {
            error = "Composition: the number of " + e.symbol + " atoms must be positive";
            return false;
        }
        if (!seen.insert(e.symbol).second)
        {
            error = "Composition: " + e.symbol + " is given twice";
            return false;
        }
        // keep the isotopic composition already entered for this element
        for (auto &old : elements)
            if (old.symbol == e.symbol) e.isotopes = old.isotopes;
        out.push_back(e);
        return true;
    };
    for (auto &entry : Entries(text))
    {
        auto tok = Tokens(entry);
        if (tok.size() == 1 && regex_match(tok[0], formula))
        {
            // chemical formula: GeO2
            for (sregex_iterator it(tok[0].begin(), tok[0].end(), formula_part), end; it != end; ++it)
            {
                double n = 1.;
                if (!(*it)[2].str().empty() && !ReadNumber((*it)[2].str(), n))
                {
                    error = "Composition: cannot read '" + tok[0] + "'";
                    return false;
                }
                if (!add((*it)[1].str(), n, 0.)) return false;
            }
            continue;
        }
        double n = 0., err = 0.;
        if (tok.size() < 2 || tok.size() > 3 || !regex_match(tok[0], symbol_re) || !ReadNumber(tok[1], n) ||
            (tok.size() == 3 && !ReadNumber(tok[2], err)))
        {
            error = "Composition: expected 'element  number  [error]' or a formula (GeO2): '" + entry + "'";
            return false;
        }
        if (!add(tok[0], n, err)) return false;
    }
    if (out.empty())
    {
        error = "Composition: no element";
        return false;
    }
    elements = out;
    return true;
}

string CXTarget::CompositionText(const vector<CXTargetElement> &elements)
{
    ostringstream o;
    for (auto &e : elements)
    {
        o << e.symbol << "  " << Number(e.count);
        if (e.count_err > 0.) o << "  " << Number(e.count_err);
        o << "\n";
    }
    return o.str();
}

bool CXTarget::ParseEnrichment(const string &text, vector<CXTargetElement> &elements, string &error)
{
    map<string, vector<CXTargetIsotope>> lists;
    for (auto &entry : Entries(text))
    {
        auto tok = Tokens(entry);
        string sym;
        int A        = 0;
        double p = 0., err = 0.;
        if (tok.size() < 2 || tok.size() > 3 || !ParseIsotope(tok[0], sym, A) || !ReadNumber(tok[1], p) ||
            (tok.size() == 3 && !ReadNumber(tok[2], err)))
        {
            error = "Isotopic composition: expected 'isotope  atom %  [error]' (e.g. 70Ge 97.5 0.5): '" + entry + "'";
            return false;
        }
        if (p < 0. || p > 100.)
        {
            error = "Isotopic composition: " + tok[0] + ": the atom fraction must be in [0, 100] %";
            return false;
        }
        if (none_of(elements.begin(), elements.end(), [&](const CXTargetElement &e) { return e.symbol == sym; }))
        {
            error = "Isotopic composition: " + sym + " is not in the composition";
            return false;
        }
        auto &l = lists[sym];
        if (any_of(l.begin(), l.end(), [A](const CXTargetIsotope &i) { return i.A == A; }))
        {
            error = "Isotopic composition: " + to_string(A) + sym + " is given twice";
            return false;
        }
        l.push_back({A, p, fabs(err)});
    }
    for (auto &e : elements)
    {
        e.isotopes = lists[e.symbol];
        sort(e.isotopes.begin(), e.isotopes.end(), [](const CXTargetIsotope &a, const CXTargetIsotope &b) { return a.A < b.A; });
    }
    return true;
}

string CXTarget::EnrichmentText(const vector<CXTargetElement> &elements)
{
    ostringstream o;
    for (auto &e : elements)
        for (auto &i : e.isotopes)
        {
            o << i.A << e.symbol << "  " << Number(i.percent);
            if (i.percent_err > 0.) o << "  " << Number(i.percent_err);
            o << "\n";
        }
    return o.str();
}

// ====================================================================== isotope data

bool CXTarget::TkNIsotopes(const string &symbol_in, vector<CXIsotopeData> &isotopes, string &error)
{
    isotopes.clear();
    string symbol = NormalizeSymbol(symbol_in);
    int z         = 0;
    if (gmanager == nullptr || !gmanager->known_element(tkn::tkstring(symbol.c_str()), z))
    {
        error = "unknown element " + symbol + " (TkN database)";
        return false;
    }
    for (auto &nuc : gmanager->get_nuclei_for_z(z))
    {
        if (!nuc) continue;
        double excess = nuc->get_mass_excess(); // keV
        if (!isfinite(excess)) continue;
        CXIsotopeData d;
        d.A    = nuc->get_a();
        d.mass = d.A + excess / CXNRF::kAtomicMassUnit_keV; // atomic mass (u)
        double ab = nuc->get_abundance();
        if (isfinite(ab) && ab > 0.)
        {
            d.abundance = ab;
            if (auto m = nuc->get_abundance_measure())
            {
                double e = m->get_error();
                if (isfinite(e) && e > 0.) d.abundance_err = e;
            }
        }
        isotopes.push_back(d);
    }
    sort(isotopes.begin(), isotopes.end(), [](const CXIsotopeData &a, const CXIsotopeData &b) { return a.A < b.A; });
    if (isotopes.empty())
    {
        error = "no isotope masses for " + symbol + " (TkN database)";
        return false;
    }
    return true;
}

string CXTarget::NaturalEnrichmentText(const vector<CXTargetElement> &elements, string &error, const CXIsotopeProvider &p)
{
    CXIsotopeProvider provider = p ? p : CXIsotopeProvider(TkNIsotopes);
    ostringstream o;
    for (auto &e : elements)
    {
        vector<CXIsotopeData> iso;
        string err;
        if (!provider(e.symbol, iso, err))
        {
            error = err;
            continue;
        }
        bool any = false;
        for (auto &d : iso)
            if (d.abundance > 0.)
            {
                o << d.A << e.symbol << "  " << Number(d.abundance);
                if (d.abundance_err > 0.) o << "  " << Number(d.abundance_err);
                o << "\n";
                any = true;
            }
        if (!any) o << "# " << e.symbol << ": no natural isotope, enter its composition\n";
    }
    return o.str();
}

// ====================================================================== posterior

bool CXTarget::Compute(CXSuiteTarget &t, string &error, int nsamples, TH1D *posterior, const CXIsotopeProvider &p)
{
    CXIsotopeProvider provider = p ? p : CXIsotopeProvider(TkNIsotopes);
    CXTargetResult res;
    res.cl = 0.6827;
    t.result.computed = false;

    if (!(t.diameter > 0.) || !(t.mass > 0.))
    {
        error = "the diameter and the mass must be positive";
        return false;
    }
    if (t.elements.empty())
    {
        error = "no composition";
        return false;
    }
    string isym;
    int iA = 0;
    if (!ParseIsotope(t.isotope, isym, iA))
    {
        error = "isotope of interest: expected e.g. 70Ge, got '" + t.isotope + "'";
        return false;
    }
    res.isotope = to_string(iA) + isym;

    // ---- isotopic composition of each element
    vector<ElementModel> models;
    int interest_element = -1;
    for (auto &e : t.elements)
    {
        if (!(e.count > 0.))
        {
            error = "the number of " + e.symbol + " atoms must be positive";
            return false;
        }
        vector<CXIsotopeData> data;
        string err;
        if (!provider(e.symbol, data, err))
        {
            error = err;
            return false;
        }
        ElementModel m;
        m.element = &e;
        if (e.isotopes.empty())
        {
            for (auto &d : data)
                if (d.abundance > 0.) m.comps.push_back({d.A, d.mass, d.abundance, d.abundance_err});
            if (m.comps.empty())
            {
                error = e.symbol + " has no natural isotope: enter its isotopic composition";
                return false;
            }
            res.notes.push_back(e.symbol + ": natural isotopic composition (TkN)");
        } else
        {
            double listed = 0.;
            for (auto &i : e.isotopes)
            {
                auto it = find_if(data.begin(), data.end(), [&](const CXIsotopeData &d) { return d.A == i.A; });
                if (it == data.end())
                {
                    error = "unknown isotope " + to_string(i.A) + e.symbol + " (no mass in the TkN database)";
                    return false;
                }
                m.comps.push_back({i.A, it->mass, i.percent, i.percent_err});
                listed += i.percent;
            }
            // natural isotopes not listed: one component with their natural mass mix, and a flat prior
            double wsum = 0., wm = 0.;
            string names;
            for (auto &d : data)
                if (d.abundance > 0. &&
                    none_of(e.isotopes.begin(), e.isotopes.end(), [&](const CXTargetIsotope &i) { return i.A == d.A; }))
                {
                    wsum += d.abundance;
                    wm += d.abundance * d.mass;
                    names += (names.empty() ? "" : ", ") + to_string(d.A) + e.symbol;
                }
            if (wsum > 0.)
            {
                Component rest;
                rest.A    = 0;
                rest.mass = wm / wsum;
                rest.mu   = max(0., 100. - listed);
                rest.s    = 100.; // flat: the rest takes whatever the listed fractions leave
                m.comps.push_back(rest);
                res.notes.push_back(e.symbol + ": the isotopes not listed (" + names + ") make up the rest, with their natural mass mix");
            }
        }
        // sum constraint
        double fixed = 0.;
        for (size_t k = 0; k < m.comps.size(); k++)
        {
            if (m.comps[k].s > 0.)
            {
                m.free_comps.push_back(k);
                m.sum_var += m.comps[k].s * m.comps[k].s;
            } else
                fixed += m.comps[k].mu;
        }
        if (m.free_comps.empty())
        {
            if (!(fixed > 0.))
            {
                error = "the isotopic fractions of " + e.symbol + " are all 0";
                return false;
            }
            m.scale = 100. / fixed;
            if (fabs(fixed - 100.) > 0.01)
                res.notes.push_back(Form("%s: the fractions sum to %g %%, renormalized to 100 %%", e.symbol.c_str(), fixed));
        } else
        {
            m.free_total = 100. - fixed;
            if (m.free_total < 0.)
            {
                error = Form("the exact isotopic fractions of %s sum to %g %% (> 100 %%)", e.symbol.c_str(), fixed);
                return false;
            }
        }
        if (e.symbol == isym)
        {
            interest_element = models.size();
            for (size_t k = 0; k < m.comps.size(); k++)
                if (m.comps[k].A == iA) m.interest = k;
            if (m.interest < 0)
            {
                bool natural = any_of(data.begin(), data.end(), [&](const CXIsotopeData &d) { return d.A == iA && d.abundance > 0.; });
                error = natural ? "list " + res.isotope + " in the isotopic composition of " + isym
                                : res.isotope + " is not in the isotopic composition of " + isym;
                return false;
            }
        }
        models.push_back(m);
    }
    if (interest_element < 0)
    {
        error = isym + " (isotope of interest " + res.isotope + ") is not in the composition";
        return false;
    }

    // ---- draws from the posterior
    TRandom3 rng(4357); // fixed seed: the same inputs give the same result
    nsamples = max(nsamples, 1000);
    vector<double> n_draws, m_draws, f_draws, a_draws;
    n_draws.reserve(nsamples);
    vector<double> x;
    for (int k = 0; k < nsamples; k++)
    {
        double mass = 0., diam = 0.;
        if (!PositiveDraw(rng, t.mass, t.mass_err, mass) || !PositiveDraw(rng, t.diameter, t.diameter_err, diam))
        {
            error = "the mass or the diameter has almost no probability above 0: check the values";
            return false;
        }
        double M = 0., nu_i = 0., f_i = 0.;
        for (size_t ie = 0; ie < models.size(); ie++)
        {
            auto &m = models[ie];
            double nu = 0.;
            if (!PositiveDraw(rng, m.element->count, m.element->count_err, nu))
            {
                error = "the number of " + m.element->symbol + " atoms has almost no probability above 0";
                return false;
            }
            x.assign(m.comps.size(), 0.);
            for (size_t c = 0; c < m.comps.size(); c++) x[c] = m.comps[c].mu * m.scale;
            if (!m.free_comps.empty())
            {
                // Gaussian conditioned on the sum (projection of an unconstrained draw), truncated at 0
                bool ok = false;
                for (int r = 0; r < 1000 && !ok; r++)
                {
                    double sz = 0.;
                    for (int c : m.free_comps)
                    {
                        x[c] = rng.Gaus(m.comps[c].mu, m.comps[c].s);
                        sz += x[c];
                    }
                    double shift = (m.free_total - sz) / m.sum_var;
                    ok           = true;
                    for (int c : m.free_comps)
                    {
                        x[c] += m.comps[c].s * m.comps[c].s * shift;
                        if (x[c] < 0.) ok = false;
                    }
                }
                if (!ok)
                {
                    error = "the isotopic fractions of " + m.element->symbol +
                            " can hardly be non-negative and sum to 100 %: check them";
                    return false;
                }
            }
            double ME = 0.;
            for (size_t c = 0; c < m.comps.size(); c++) ME += x[c] / 100. * m.comps[c].mass;
            M += nu * ME;
            if ((int)ie == interest_element)
            {
                nu_i = nu;
                f_i  = x[m.interest] / 100.;
            }
        }
        double atoms = CXTarget::kAvogadro * mass / M * nu_i * f_i;
        double area  = TMath::Pi() * diam * diam / 4.; // mm2
        n_draws.push_back(atoms / area);
        m_draws.push_back(M);
        f_draws.push_back(100. * f_i);
        a_draws.push_back(atoms);
    }

    auto meanSd = [](const vector<double> &v, double &mean, double &sd) {
        double s = 0., s2 = 0.;
        for (double d : v) s += d;
        mean = s / v.size();
        for (double d : v) s2 += (d - mean) * (d - mean);
        sd = v.size() > 1 ? sqrt(s2 / (v.size() - 1)) : 0.;
    };
    meanSd(n_draws, res.mean, res.sd);
    meanSd(m_draws, res.molar_mass, res.molar_mass_err);
    meanSd(f_draws, res.fraction, res.fraction_err);
    meanSd(a_draws, res.atoms, res.atoms_err);
    vector<double> sorted = n_draws;
    sort(sorted.begin(), sorted.end());
    auto q = [&](double p) {
        double pos = p * (sorted.size() - 1);
        size_t i   = (size_t)pos;
        if (i + 1 >= sorted.size()) return sorted.back();
        return sorted[i] + (pos - i) * (sorted[i + 1] - sorted[i]);
    };
    res.median  = q(0.5);
    res.lo      = q((1. - res.cl) / 2.);
    res.hi      = q((1. + res.cl) / 2.);
    res.samples = nsamples;
    res.date    = Now();
    res.computed = true;
    t.result     = res;

    if (posterior)
    {
        double lo = q(0.0005), hi = q(0.9995);
        if (!(hi > lo)) hi = lo + max(1e-9 * fabs(lo), 1e-30);
        double pad = 0.05 * (hi - lo);
        posterior->Reset();
        posterior->SetBins(100, lo - pad, hi + pad);
        for (double d : n_draws) posterior->Fill(d);
    }
    return true;
}

// ====================================================================== display

string CXTarget::FormatValue(double v, double e)
{
    if (!isfinite(v)) return "nan";
    if (!(e > 1e-9 * fabs(v))) return Form("%.6g", v); // exact (an error below 1e-9 is rounding noise of the draws)
    // very large or small values: mantissa and exponent, 3.665(42)e+19
    int ev    = v != 0. ? (int)floor(log10(fabs(v))) : (int)floor(log10(e));
    bool sci  = ev < -2 || ev > 4;
    double sc = sci ? pow(10., ev) : 1.;
    double vm = v / sc, em = e / sc;
    // as elsewhere in the suite: value(error), two significant digits on the error
    int dec = min(8, (int)max(0., -floor(log10(em)) + 1.));
    long ed = lround(em * pow(10., dec));
    if (ed >= 100 && dec > 0)
    {
        dec--;
        ed = lround(em * pow(10., dec));
    }
    TString out = Form("%.*f(%ld)", dec, vm, ed);
    if (sci) out += Form("e%+03d", ev);
    return out.Data();
}

string CXTarget::Summary(const CXSuiteTarget &t)
{
    ostringstream s;
    s << "Target " << t.name << "   (" << t.Formula() << ")\n"
      << "Diameter: " << FormatValue(t.diameter, t.diameter_err) << " mm\n"
      << "Mass:     " << FormatValue(t.mass, t.mass_err) << " g\n"
      << "Composition:";
    for (auto &e : t.elements)
    {
        s << "  " << e.symbol << " " << (e.count_err > 0. ? FormatValue(e.count, e.count_err) : Number(e.count));
    }
    s << "\nIsotopic composition (atom %):\n";
    for (auto &e : t.elements)
    {
        s << "  " << e.symbol << ": ";
        if (e.isotopes.empty())
            s << "natural";
        else
            for (size_t i = 0; i < e.isotopes.size(); i++)
            {
                auto &iso = e.isotopes[i];
                s << (i ? ", " : "") << iso.A << e.symbol << " "
                  << (iso.percent_err > 0. ? FormatValue(iso.percent, iso.percent_err) : Number(iso.percent));
            }
        s << "\n";
    }
    s << "Isotope of interest: " << t.isotope << "\n";
    const auto &r = t.result;
    if (!r.computed)
    {
        s << "\nAreal density: not computed (Edit target..., Compute)\n";
    } else
    {
        if (r.isotope != t.isotope) s << "(the result below is for " << r.isotope << ")\n";
        s << "\nAreal density of " << r.isotope << ": " << FormatValue(r.mean, r.sd) << " /mm2\n"
          << "   = " << FormatValue(r.mean * 100., r.sd * 100.) << " /cm2"
          << "   = " << FormatValue(r.mean * 1e-22, r.sd * 1e-22) << " /b\n"
          << Form("   posterior median %.5g, %.4g %% credible interval [%.5g, %.5g] /mm2\n", r.median, 100. * r.cl, r.lo, r.hi)
          << "   " << r.isotope << " fraction: " << FormatValue(r.fraction, r.fraction_err) << " %"
          << ",  molar mass of " << t.Formula() << ": " << FormatValue(r.molar_mass, r.molar_mass_err) << " g/mol\n"
          << "   " << r.isotope << " atoms in the target: " << FormatValue(r.atoms, r.atoms_err) << "\n"
          << "   Bayesian: " << r.samples << " posterior draws, " << r.date << "\n";
        for (auto &n : r.notes) s << "   - " << n << "\n";
    }
    if (!t.notes.empty()) s << "Notes: " << t.notes << "\n";
    return s.str();
}

void CXTarget::DrawPosterior(const CXSuiteTarget &target, const CXIsotopeProvider &provider)
{
    CXSuiteTarget t = target;
    auto *h         = new TH1D("cx_target_posterior", "", 100, 0., 1.);
    h->SetDirectory(nullptr);
    string error;
    if (!Compute(t, error, 200000, h, provider))
    {
        delete h;
        return;
    }
    const auto &r = t.result;
    TCanvas *c    = dynamic_cast<TCanvas *>(gROOT->GetListOfCanvases()->FindObject("cx_target_posterior_c"));
    if (c == nullptr) c = new TCanvas("cx_target_posterior_c", "", 800, 550);
    c->Clear();
    c->SetTitle(Form("Target %s: posterior of the %s areal density", t.name.c_str(), r.isotope.c_str()));
    c->SetLeftMargin(0.1);
    c->SetRightMargin(0.08); // room for the x10^n of the axis
    c->cd();
    h->SetTitle(Form("Target %s;Areal density of %s (1/mm^{2});Posterior draws", t.name.c_str(), r.isotope.c_str()));
    h->SetStats(false);
    h->SetLineColor(TColor::GetColor("#1f5fbf"));
    h->SetFillColor(TColor::GetColor("#c9d9f2"));
    h->SetFillStyle(1001);
    h->GetXaxis()->SetMaxDigits(3);
    h->SetBit(kCanDelete);
    double ymax = h->GetMaximum();
    h->SetMaximum(1.3 * ymax); // room for the text above the distribution
    h->Draw("hist");
    c->Update();
    auto vline  = [&](double xv, int style) {
        auto *l = new TLine(xv, 0., xv, ymax);
        l->SetLineStyle(style);
        l->SetLineWidth(2);
        l->SetBit(kCanDelete);
        l->Draw();
    };
    vline(r.mean, 1);
    vline(r.lo, 2);
    vline(r.hi, 2);
    TString msd = FormatValue(r.mean, r.sd).c_str();
    auto *txt   = new TLatex(0.13, 0.85, Form("#splitline{mean(sd): %s /mm^{2}}{%.4g %% credible interval: [%.4g, %.4g]}",
                                            msd.Data(), 100. * r.cl, r.lo, r.hi));
    txt->SetNDC();
    txt->SetTextSize(0.035);
    txt->SetTextFont(42);
    txt->SetBit(kCanDelete);
    txt->Draw();
    c->Modified();
    c->Update();
}
