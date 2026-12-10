/********************************************************************************
 *   Beam flux of the runs of an analysis suite                                 *
 *                                                                              *
 *   - Flux calibration (one per suite): number of gammas per beam-monitor      *
 *     count, C(E), as a function of the beam energy (centroid). Fitted with    *
 *     one polynomial per energy segment (e.g. one per FEL mirror setting,      *
 *     which makes C(E) jump).                                                  *
 *   - Per run: monitor counts, run time and the beam energy distribution       *
 *     (unfolded beam shape). The total number of gammas is                     *
 *     N = C(E_beam) x monitor counts, and the beam shape scaled to an          *
 *     integral of N, divided by the bin width, gives the gammas per keV.       *
 *                                                                              *
 *   Energies in keV. The calibration polynomials use x = E / 1000 (MeV).       *
 *                                                                              *
 *   This software is governed by the CeCILL-B license under French law.       *
 ********************************************************************************/

#ifndef CXSuiteFlux_H
#define CXSuiteFlux_H

#include <string>
#include <vector>

class TH1;
class TH1D;
class TCanvas;

//! One point of the flux calibration
struct CXFluxCalPoint
{
    double energy = 0.; ///< beam energy (centroid), keV
    double value  = 0.; ///< gammas per monitor count
    double error  = 0.; ///< 0: unknown (unweighted fit, errors scaled by the scatter)
};

//! Energy range fitted by one polynomial: C(E) = sum_k p_k x^k, x = E / 1000
struct CXFluxCalSegment
{
    double emin = 0., emax = 0.; ///< keV; a point belongs to the segment when emin <= E < emax (E <= emax for the last)
    int degree  = 1;
    std::string label;           ///< e.g. "mirror set 1"
    // fit result
    bool fitted = false;
    std::vector<double> params;  ///< degree + 1 coefficients
    std::vector<double> cov;     ///< (degree + 1)^2, row major
    double chi2 = 0.;   ///< weighted fit: chi2; unweighted (no point errors): sum of the squared residuals
    int ndf     = 0;
    int npoints = 0;
    bool weighted = false; ///< every point had an error
    //! Unweighted fit: rms residual relative to the mean value of the points (0 if not available)
    double rel_rms = 0.;
};

//! Flux calibration of a suite: points and segment fits
struct CXFluxCalibration
{
    std::string monitor = "MPAD"; ///< name of the beam monitor
    std::string notes;
    std::vector<CXFluxCalPoint> points;
    std::vector<CXFluxCalSegment> segments;

    bool Empty() const { return points.empty(); }
    //! Index of the segment that contains e (-1: none)
    int SegmentOf(double e_keV) const;
    //! Fits every segment to its points. Returns false on error (no segment, too few points...); messages lists
    //! the problems and warnings, one per line
    bool Fit(std::string &messages);
    //! C(E) and its error (fit covariance). Outside every segment the nearest one is used and warning is set.
    //! False when no fitted segment exists
    bool Eval(double e_keV, double &c, double &err, std::string *warning = nullptr) const;
    //! Value of segment i at e (no range check)
    double EvalSegment(size_t i, double e_keV, double *err = nullptr) const;
    //! Reads points from a text or CSV file: columns E, C [, dC]; lines starting with # are skipped, as are lines
    //! that do not start with a number (headers). energy_unit converts the first column to keV (1000 for MeV)
    static bool ReadPoints(const std::string &file, double energy_unit, std::vector<CXFluxCalPoint> &points,
                           std::string &error);
};

//! Beam flux of one run
struct CXRunFlux
{
    // ---- beam monitor counts
    std::string monitor_mode = "manual"; ///< "manual", "hist1d" (whole integral) or "hist2d" (one channel)
    double monitor_counts = 0., monitor_err = 0.;
    std::string monitor_file, monitor_hist; ///< source histogram (file, path in the file)
    double monitor_channel = 0.;            ///< hist2d: channel (y value)

    // ---- run time
    std::string time_mode = "manual"; ///< "manual" or "run_info"
    double run_time       = 0.;       ///< s
    std::string time_file;            ///< run_info: the file it was read from

    // ---- beam shape (unfolded energy distribution of the beam)
    std::string shape_file, shape_hist; ///< where it was taken from
    double shape_energy_unit = 1.;      ///< factor to keV of its x axis (1000 when in MeV)
    std::string run_file;               ///< histogram file of the run holding flux/beam_shape and flux/gamma_per_keV

    // ---- results
    bool computed = false;
    double conversion = 0., conversion_err = 0.; ///< C(E_beam), gammas per monitor count
    double n_gamma = 0., n_gamma_err = 0.;       ///< total number of gammas
    double shape_centroid = 0.;                  ///< mean energy of the beam shape, keV
    double shape_fwhm     = 0.;                  ///< FWHM measured on the beam shape (half-maximum crossings), keV
    std::string computed_at;
    std::string warnings; ///< of the last computation, one per line

    bool HasShape() const { return !run_file.empty(); }
};

namespace CXFlux
{
//! Folder of the run file holding the flux objects, and their names
extern const char *kDirectory;      ///< "flux"
extern const char *kBeamShape;      ///< "beam_shape"
extern const char *kGammaPerKeV;    ///< "gamma_per_keV"

//! Monitor counts: integral of a 1D histogram (without under/overflows); for a 2D histogram (y = channel,
//! x = ADC or energy), integral over all x of the y bin that contains channel. err = sqrt(counts)
bool IntegrateMonitor(TH1 *h, double channel, double &counts, double &err, std::string &error);

//! Run time (s) from run_info/run_time (TParameter<Long64_t> written by CALib) of a histogram file.
//! note: warning when some sorted runs had no times (n_runs_with_times < n_runs)
bool ReadRunTime(const std::string &file, double &seconds, std::string &note, std::string &error);

//! Mean and FWHM of a beam shape: FWHM from the half-maximum crossings around the highest bin, linearly
//! interpolated between bins (no fit)
bool MeasureShape(TH1 *h, double &centroid, double &fwhm, std::string &error);

//! Copy of a beam shape as a TH1D with its x axis in keV (energy_unit: factor to keV), owned by the caller
TH1D *CopyShape(TH1 *h, double energy_unit, const char *name);

//! Gammas per keV: the shape scaled to an integral of n_gamma, divided by the bin widths; owned by the caller
TH1D *MakeGammaPerKeV(TH1 *shape, double n_gamma, const char *name);

//! Writes objects into <file>:flux/ (created if needed), replacing only the objects of the same name in flux/.
//! Nothing else of the file is changed
bool WriteRunObjects(const std::string &file, const std::vector<TH1 *> &objects, std::string &error);
//! Reads flux/<name> of a file (owned by the caller, detached from the file); nullptr if missing
TH1 *ReadRunObject(const std::string &file, const std::string &name);

//! Plot of the calibration: points, each segment's fit with its 1-sigma band, segment boundaries, and optional
//! marks at some beam energies (e.g. the runs). New canvas (an older one of the same name is replaced)
TCanvas *DrawCalibration(const CXFluxCalibration &cal, const std::vector<double> &marks = {},
                         const char *name = "cx_flux_calibration");

//! Text summary of a run's flux (inputs, results, warnings), one item per line
std::string Summary(const CXRunFlux &flux, const std::string &monitor = "monitor");
//! Plot of the gammas per keV of a run, with the beam energy and the FWHM measured on the shape. New canvas
TCanvas *DrawGammaPerKeV(TH1 *gamma_per_keV, const std::string &title, double beam_energy, const CXRunFlux &flux,
                         const char *name = "cx_beam_flux");

//! Computes conversion, n_gamma (and errors), centroid and FWHM; writes flux/gamma_per_keV into run_file.
//! beam_energy: nominal beam energy of the run (keV), user_fwhm: FWHM given by the user (keV, 0: none),
//! fwhm_tolerance: relative difference above which the measured FWHM is flagged
bool Compute(CXRunFlux &flux, const CXFluxCalibration &cal, double beam_energy, double user_fwhm,
             double fwhm_tolerance, std::string &error);
} // namespace CXFlux

#endif
