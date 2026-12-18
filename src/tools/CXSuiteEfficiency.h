/********************************************************************************
 *   Full-energy add-back efficiency of one detector of an analysis suite:      *
 *   a fit function imported from a ROOT file, with its covariance              *
 *                                                                              *
 *   This software is governed by the CeCILL-B license under French law.       *
 ********************************************************************************/

#ifndef CXSuiteEfficiency_H
#define CXSuiteEfficiency_H

#include <string>
#include <vector>

class TF1;
class TCanvas;

//! Efficiency of a detector: a TF1 copied from a ROOT file (formula and parameters), with the covariance of its
//! fit when the file has the TFitResult (else the parameter errors, without correlations)
struct CXDetectorEfficiency
{
    std::string formula;                  ///< TF1 expression, parameters by name ([A], [scale]...) or index
    std::vector<std::string> par_names;
    std::vector<double> params, param_errors;
    std::vector<double> covariance;       ///< npar x npar, row major; empty: none (parameter errors only)
    double xmin = 0., xmax = 0.;          ///< range of the function (keV)
    double data_lo = 0., data_hi = 0.;    ///< energy range of the data it was fitted to (keV); 0, 0: unknown
    std::string source_file, source_object; ///< where it was imported from (object path in the file)
    std::string covariance_source;        ///< "<object>_result" when the covariance came from a TFitResult
    std::string imported_at;
    std::string notes;                    ///< what the import could not take from the file (e.g. no covariance)

    bool Empty() const { return formula.empty(); }
    bool HasCovariance() const { return !covariance.empty(); }
    bool HasDataRange() const { return data_hi > data_lo; }
    //! A new TF1 of the efficiency, owned by the caller (nullptr if empty or the formula does not compile)
    TF1 *MakeTF1(const char *name = "cx_efficiency") const;
    //! Efficiency and its 1 sigma error at e (keV): error propagated with the covariance (gradient of the
    //! function in the parameters), else with the parameter errors. False if empty
    bool Eval(double e, double &eff, double &err) const;
    //! "" inside the data range; else why the value is extrapolated or outside the function's range
    std::string RangeWarning(double e) const;
};

namespace CXEfficiency
{
//! The TF1 objects of a ROOT file, by path in the file ("B2/absolute_radware_fit"), sub-directories included
std::vector<std::string> ListFunctions(const std::string &file);
//! Imports the TF1 at path of file: formula, parameters and errors, range; the covariance from the TFitResult
//! <path>_result when the file has one with the same number of parameters; the data range from the TNamed
//! <path>_range ("data_min_keV=...; data_max_keV=...") when there is one. The rebuilt function is checked
//! against the original. False with error otherwise
bool Import(const std::string &file, const std::string &path, CXDetectorEfficiency &eff, std::string &error);
//! The path of the same object for another detector: the path component equal to from (case insensitive)
//! replaced by to ("B2/absolute_radware_fit" -> "C5/absolute_radware_fit"); empty if path has no such component
std::string PathForDetector(const std::string &path, const std::string &from, const std::string &to);
//! Text summary (function, parameters, ranges, source, a few values)
std::string Summary(const CXDetectorEfficiency &eff);
//! Plot of the efficiency with its 1 sigma band and the data range marked. New canvas (an older one of the same
//! name is replaced)
TCanvas *Draw(const CXDetectorEfficiency &eff, const std::string &title, const char *name = "cx_efficiency");
} // namespace CXEfficiency

#endif
