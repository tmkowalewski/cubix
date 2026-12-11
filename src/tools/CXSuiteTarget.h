/********************************************************************************
 *   Targets of an analysis suite and the areal density of an isotope           *
 *                                                                              *
 *   A target is a disc of diameter d and mass m, made of a compound (e.g.      *
 *   GeO2: Ge 1, O 2). Each element has an isotopic composition: entered        *
 *   (enriched material) or natural (TkN database).                             *
 *                                                                              *
 *   Areal density of the isotope X of the element E (atoms per mm2):          *
 *     n = N_A m / M  x  nu_E  x  f_X  /  (pi d^2 / 4)                          *
 *   M = sum_E nu_E sum_i f_Ei M_Ei: molar mass of one formula unit (g/mol),    *
 *   nu_E: atoms of E per formula unit, f: atom fraction of an isotope in its   *
 *   element, M_Ei: atomic mass of the isotope (u = g/mol).                     *
 *                                                                              *
 *   Uncertainties: Bayesian. Each measured input x +- s is a Gaussian          *
 *   likelihood for its true value; the priors are flat on the physical         *
 *   domain: d, m and nu positive, the fractions of an element non-negative     *
 *   and summing to 100 %. The posterior of the inputs is sampled exactly       *
 *   (independent draws, no Markov chain needed): truncated Gaussians, and for  *
 *   the fractions the Gaussian conditioned on the sum, truncated at 0. The     *
 *   areal density of each draw gives its posterior: mean, standard deviation, *
 *   median and central credible interval.                                      *
 *                                                                              *
 *   This software is governed by the CeCILL-B license under French law.       *
 ********************************************************************************/

#ifndef CXSuiteTarget_H
#define CXSuiteTarget_H

#include <functional>
#include <string>
#include <vector>

class TH1D;

//! Isotope of an enriched element: atom fraction in percent
struct CXTargetIsotope
{
    int A           = 0;
    double percent  = 0.;
    double percent_err = 0.; ///< 0: exact
};

//! Element of the target compound
struct CXTargetElement
{
    std::string symbol;                    ///< "Ge"
    double count     = 1.;                 ///< atoms per formula unit (GeO2: Ge 1, O 2)
    double count_err = 0.;                 ///< 0: exact
    std::vector<CXTargetIsotope> isotopes; ///< isotopic composition; empty: natural (TkN)
};

//! Posterior of the areal density of the isotope of interest, and related quantities
struct CXTargetResult
{
    bool computed = false;
    std::string isotope;           ///< isotope of interest when computed ("70Ge")
    double mean = 0., sd = 0.;     ///< areal density, 1/mm2
    double median = 0.;
    double lo = 0., hi = 0.;       ///< central credible interval at cl
    double cl = 0.6827;
    int samples = 0;
    double molar_mass = 0., molar_mass_err = 0.; ///< g/mol of one formula unit
    double fraction = 0., fraction_err = 0.;     ///< atom fraction of the isotope in its element (%)
    double atoms = 0., atoms_err = 0.;           ///< atoms of the isotope in the target
    std::vector<std::string> notes;              ///< assumptions made (natural composition, renormalized fractions...)
    std::string date;
};

struct CXSuiteTarget
{
    int id = -1;
    std::string name;
    double diameter = 0., diameter_err = 0.; ///< mm
    double mass = 0., mass_err = 0.;         ///< g
    std::vector<CXTargetElement> elements;
    std::string isotope; ///< isotope of interest, e.g. "70Ge"
    std::string notes;
    CXTargetResult result;

    std::string Formula() const; ///< "GeO2"
};

//! Isotope of an element as known by the database
struct CXIsotopeData
{
    int A = 0;
    double mass = 0.;          ///< atomic mass (u)
    double abundance = 0.;     ///< natural abundance (%), 0: not natural
    double abundance_err = 0.;
};

//! Gives the isotopes of an element (symbol "Ge"); false and error when unknown
using CXIsotopeProvider = std::function<bool(const std::string &symbol, std::vector<CXIsotopeData> &isotopes, std::string &error)>;

namespace CXTarget
{
    constexpr double kAvogadro = 6.02214076e23; ///< 1/mol (exact)

    //! "ge" -> "Ge"
    std::string NormalizeSymbol(const std::string &s);
    //! "70Ge", "Ge70", "Ge-70", "70-ge" -> Ge, 70
    bool ParseIsotope(const std::string &s, std::string &symbol, int &A);

    //! One element per line or comma: "Ge 1", "O 2 [count error]"; a formula ("GeO2") is also read
    bool ParseComposition(const std::string &text, std::vector<CXTargetElement> &elements, std::string &error);
    std::string CompositionText(const std::vector<CXTargetElement> &elements);
    //! One isotope per line: "70Ge  97.5  [0.5]" (atom percent, error); elements not listed are natural.
    //! The elements must be in the composition (their isotope lists are replaced)
    bool ParseEnrichment(const std::string &text, std::vector<CXTargetElement> &elements, std::string &error);
    std::string EnrichmentText(const std::vector<CXTargetElement> &elements);

    //! Isotopes from the TkN database: atomic mass from the mass excess, natural abundance
    bool TkNIsotopes(const std::string &symbol, std::vector<CXIsotopeData> &isotopes, std::string &error);
    //! Natural composition text of the elements (for the enrichment table), from the provider (default: TkN)
    std::string NaturalEnrichmentText(const std::vector<CXTargetElement> &elements, std::string &error,
                                      const CXIsotopeProvider &provider = {});

    //! Samples the posterior and fills target.result. posterior: if given, filled with the areal density draws.
    //! provider: isotope data (default: TkN)
    bool Compute(CXSuiteTarget &target, std::string &error, int nsamples = 200000, TH1D *posterior = nullptr,
                 const CXIsotopeProvider &provider = {});

    //! Text of the target and its result, for the suite browser
    std::string Summary(const CXSuiteTarget &target);
    //! value(error) as elsewhere in the suite, two digits on the error: "20.00(10)", "3.665(42)e+19"
    std::string FormatValue(double value, double error);
    //! Draws the posterior of the areal density (recomputed) in a canvas
    void DrawPosterior(const CXSuiteTarget &target, const CXIsotopeProvider &provider = {});
} // namespace CXTarget

#endif
