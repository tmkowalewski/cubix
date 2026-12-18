/********************************************************************************
 *   Full-energy add-back efficiency of the detectors of an analysis suite:     *
 *   source data and simulation (the CSV files of the efficiency toolkit),      *
 *   absolute efficiencies, scaled simulation and RadWare fit                   *
 *                                                                              *
 *   The absolute efficiencies and the simulation scale follow the efficiency   *
 *   toolkit (70Ge/efficiency_calibration/EfficiencyToolkit, make_eff_curves)   *
 *   step by step; the simulation scale only uses points above an energy.       *
 *                                                                              *
 *   This software is governed by the CeCILL-B license under French law.       *
 ********************************************************************************/

#ifndef CXSuiteEfficiency_H
#define CXSuiteEfficiency_H

#include <map>
#include <memory>
#include <string>
#include <vector>

class TF1;
class TCanvas;
class CXBayesianFitter;

//! One energy and value, with their uncertainties
struct CXEffPoint
{
    double e = 0., de = 0., v = 0., dv = 0.;
};
using CXEffCurve = std::vector<CXEffPoint>;

//! Calibration data of the suite (one set for every detector), as read from the toolkit's CSV files
struct CXEfficiencyData
{
    //! A gamma line of the raw-counts CSV and its peak counts in each detector
    struct Line
    {
        double energy = 0., energy_err = 0.;      ///< keV
        double intensity = 0., intensity_err = 0.; ///< emission probability per decay (%)
        std::string source;
        std::map<std::string, std::pair<double, double>> counts; ///< detector column -> counts, error (blank: absent)
    };
    //! Exposure of a source run ("normalize": scaled to the measured sources)
    struct Source
    {
        std::string name, status; ///< status: measured, example or normalize
        double activity = 0., activity_err = 0., elapsed = 0., live = 0., live_err = 0.; ///< Bq, s
    };
    //! Source capsule: homogeneous cylinder around the source point
    struct Capsule
    {
        std::string source, material;
        double density = 0., radius = 0., thickness = 0., axis_theta = 0., axis_phi = 0.; ///< g/cm3, cm, deg
    };

    std::vector<std::string> detectors; ///< detector columns of the raw-counts CSV
    std::vector<Line> lines;
    std::map<std::string, std::map<std::string, CXEffCurve>> simulation; ///< detector -> addback / sum / single
    std::vector<Source> sources;
    std::vector<Capsule> capsules;                       ///< empty: no attenuation correction
    std::map<std::string, CXEffCurve> attenuation;       ///< material -> (keV, mass attenuation cm2/g)
    std::string raw_file, simulation_file, exposure_file, capsule_file, attenuation_file; ///< where they came from
    std::string imported_at;

    double sim_min_energy = 1000.; ///< keV, the simulation is scaled to the absolute points at or above it
    // RadWare fit
    double radware_g = 20.;   ///< G, fixed
    bool fix_b       = false; ///< B fixed at radware_b (else fitted from several starts)
    double radware_b = 1.;
    double radware_scale = 0.; ///< > 0: fixed scale, else 10000 / largest point
    std::string method   = "bayesian"; ///< "bayesian" (least squares, then MCMC) or "least_squares"
    int steps = 20000, burn_in = 2000;
    double cl = 0.6827;

    bool Empty() const { return lines.empty(); }
    bool HasAttenuation() const { return !capsules.empty(); }
};

//! What the data give for one detector (computed, not stored)
struct CXEfficiencyPoints
{
    std::map<std::string, CXEffCurve> raw;      ///< by source: peak counts
    std::map<std::string, CXEffCurve> absolute; ///< by source: absolute full-energy efficiency
    std::map<std::string, double> normalization; ///< "normalize" sources: the factor applied
    std::map<std::string, std::string> references; ///< ... and the measured sources it came from ("56Co+60Co")
    std::map<std::string, double> path_cm;       ///< capsule path to the detector, by source
    std::map<std::string, std::vector<double>> transmission; ///< by source, per point
    std::map<std::string, CXEffCurve> simulation; ///< addback / sum / single, unscaled
    std::string sim_curve;                       ///< the curve scaled to the data (addback, or single)
    double sim_scale = 0.;
    int sim_points   = 0;                        ///< points used for the scale
    double sim_min_energy = 0.;                  ///< keV, the points used for the scale are at or above it
    //! All absolute points, by energy
    CXEffCurve All() const;
};

//! Efficiency of a detector: the RadWare function fitted to its absolute efficiencies, with the covariance of
//! the parameters and the 1 sigma band
struct CXDetectorEfficiency
{
    std::string formula; ///< TF1 expression ([0] ... [7])
    std::vector<std::string> par_names;
    std::vector<double> params, param_errors;
    std::vector<double> covariance;       ///< npar x npar, row major
    double xmin = 0., xmax = 0.;          ///< range of the function (keV)
    double data_lo = 0., data_hi = 0.;    ///< energy range of the fitted points (keV)
    std::string method;                   ///< "least_squares" or "bayesian"
    double chi2 = 0.;
    int ndf = 0, points = 0;
    double acceptance = 0., cl = 0.6827;
    bool checks_passed = true;            ///< a least-squares start had a reliable covariance and positive branches
    std::vector<double> band_e, band_lo, band_hi; ///< 1 sigma band (credible for Bayesian), 200 keV - 10 MeV
    std::string fitted_at;
    std::string notes;                    ///< warnings of the fit, one per line

    bool Empty() const { return formula.empty(); }
    bool HasDataRange() const { return data_hi > data_lo; }
    //! A new TF1 of the efficiency, owned by the caller (nullptr if empty)
    TF1 *MakeTF1(const char *name = "cx_efficiency") const;
    //! Efficiency and its 1 sigma error at e (keV): error from the band, else propagated with the covariance
    bool Eval(double e, double &eff, double &err) const;
    //! "" inside the fitted data; else why the value is extrapolated
    std::string RangeWarning(double e) const;
};

namespace CXEfficiency
{
//! Reads the toolkit's CSV files into data (keeps its settings). capsule and attenuation files: both or none.
//! False with error (file:line and the problem) otherwise; data is unchanged then
bool Import(const std::string &raw, const std::string &simulation, const std::string &exposure, const std::string &capsules,
            const std::string &attenuation, CXEfficiencyData &data, std::string &error);
//! Absolute efficiencies of a detector (theta, phi: its direction, for the capsule attenuation) and the scaled
//! simulation, as the toolkit computes them; the simulation scale uses the points at or above data.sim_min_energy
bool Compute(const CXEfficiencyData &data, const std::string &detector, double theta, double phi, CXEfficiencyPoints &out,
             std::string &error);
//! RadWare fit of the points (least squares as the toolkit, then MCMC with the Bayesian method).
//! messages: warnings, one per line. sampler (optional) receives the MCMC sampler
bool Fit(const CXEffCurve &points, const CXEfficiencyData &settings, CXDetectorEfficiency &eff, std::string &messages,
         std::string &error, std::shared_ptr<CXBayesianFitter> *sampler = nullptr);
//! Interpolation of a curve, log-log (linear if a value is not positive), without extrapolation (toolkit's)
bool Interpolate(const CXEffCurve &curve, double x, double &y, double &ey);

std::string DataSummary(const CXEfficiencyData &data);
std::string PointsSummary(const CXEfficiencyPoints &p, const CXEfficiencyData &data);
std::string Summary(const CXDetectorEfficiency &eff);
//! Plot: absolute points by source, scaled simulation (addback, and sum when there is one) and the fit with its
//! band, over 200 keV - 10 MeV. New canvas (an older one of the same name is replaced)
TCanvas *Draw(const CXEfficiencyPoints &p, const CXDetectorEfficiency &eff, const std::string &title,
              const char *name = "cx_efficiency");
} // namespace CXEfficiency

#endif
