/********************************************************************************
 *   Beam flux of the runs of an analysis suite                                 *
 *                                                                              *
 *   - Flux calibration (one per suite): C(E) = counts in the reference         *
 *     detector (MOLLY) per beam-monitor (MPAD) count, as a function of the     *
 *     beam energy (centroid). Fitted with one polynomial per energy segment    *
 *     (e.g. one per FEL mirror setting, which makes C(E) jump), by least       *
 *     squares or Bayesian (MCMC). A point without an error gets 5 %.           *
 *   - Corrections (one set per suite): the full-energy efficiency of the       *
 *     reference detector eps(E), and the materials between the target and     *
 *     the reference detector (thickness, attenuation length lambda(E)):        *
 *     transmission T(E) = exp(-sum x / lambda).                                *
 *   - Per run: monitor counts, run time t, live fraction f_L and the beam      *
 *     energy distribution s(E) (unfolded beam shape, else a Gaussian of the    *
 *     run's FWHM). Per energy bin:                                             *
 *       gammas at the reference detector  phi_R(E) = k s(E),                   *
 *         with k such that sum phi_R eps = C(E_beam) x monitor counts          *
 *       gammas at the target              phi_T(E) = phi_R(E) / T(E)           *
 *     The monitor counts only during the live time: the true number of        *
 *     gammas at the target is N = sum phi_T / f_L and the flux N / t (1/s).    *
 *                                                                              *
 *   Uncertainties: Bayesian, by exact posterior sampling (independent draws,   *
 *   fixed seed, no Markov chain). Each input x +- s is a Gaussian likelihood   *
 *   for its true value with a flat prior on its physical range:                *
 *   - monitor counts M +- sqrt(M) (or the error given), M > 0;                 *
 *   - C(E_beam): the calibration fit's posterior (coefficients multivariate    *
 *     Gaussian, so C at one energy is Gaussian), C > 0;                        *
 *   - efficiency: each table point independently, in ]0, 1], then the linear  *
 *     interpolation of the drawn points;                                       *
 *   - absorbers: each thickness > 0; the attenuation-length table of an        *
 *     absorber shifted as a whole (systematic errors, e.g. a blanket % on      *
 *     NIST values): lambda_j + z s_j, one standard-normal z per absorber;      *
 *   - live fraction in ]0, 1] when it has an error; the run time is exact.     *
 *   Every draw gives the whole chain above; reported: posterior mean, sd and   *
 *   central 68.27 % credible interval. Each bin of the spectra: posterior      *
 *   mean, its sd as the error.                                                 *
 *                                                                              *
 *   Energies in keV. The calibration polynomials use x = E / 1000 (MeV).       *
 *                                                                              *
 *   This software is governed by the CeCILL-B license under French law.       *
 ********************************************************************************/

#ifndef CXSuiteFlux_H
#define CXSuiteFlux_H

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

class CXBayesianFitter;
class TH1;
class TH1D;
class TCanvas;
class TObject;

//! Summary of draws from a posterior
struct CXPosterior
{
    double mean = 0., sd = 0., median = 0.;
    double lo = 0., hi = 0.; ///< central credible interval at cl
    double cl   = 0.6827;
    int samples = 0;
    //! Summary of draws (reordered by the call)
    static CXPosterior Of(std::vector<double> &draws, double cl = 0.6827);
};

//! One point of the flux calibration
struct CXFluxCalPoint
{
    double energy = 0.; ///< beam energy (centroid), keV
    double value  = 0.; ///< gammas per monitor count
    double error  = 0.; ///< 0: unknown, kDefaultRelError of the value is used

    static constexpr double kDefaultRelError = 0.05;
    //! Error used in the fit: the given one, else kDefaultRelError of the value
    double Sigma() const { return error > 0. ? error : kDefaultRelError * (value < 0. ? -value : value); }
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
    std::vector<double> cov;     ///< (degree + 1)^2, row major (posterior covariance for a Bayesian fit)
    double chi2  = 0.; ///< at the fitted parameters, with the point errors (Sigma())
    int ndf      = 0;
    int npoints  = 0;
    int nassumed = 0;         ///< points without an error (kDefaultRelError assumed)
    bool bayesian = false;    ///< parameters = posterior means (MCMC), else least squares
    double acceptance = 0.;   ///< Bayesian: MCMC acceptance rate
    //! Band of C(E) at the credibility (or confidence) level band_cl: energies (keV), lower and upper values
    std::vector<double> band_e, band_lo, band_hi;
    double band_cl = 0.6827;
};

//! Full-energy efficiency of the reference detector at one energy
struct CXFluxEfficiencyPoint
{
    double energy = 0.; ///< keV
    double value  = 0.; ///< efficiency (0..1)
    double error  = 0.;
};

//! Attenuation length of a material at one energy
struct CXFluxAttenuationLength
{
    double energy = 0.; ///< keV
    double length = 0.; ///< cm
    double error  = 0.; ///< cm
};

//! Material crossed by the beam between the target and the reference detector
struct CXFluxAbsorber
{
    std::string name;
    double thickness = 0., thickness_err = 0.;    ///< cm
    std::vector<CXFluxAttenuationLength> lengths; ///< lambda(E): one entry = constant, else log-log interpolation
    //! Attenuation length (cm) at e and its error; outside the table, the nearest entry (out_of_range set)
    bool Length(double e_keV, double &length, double &err, bool *out_of_range = nullptr) const;
};

//! Flux calibration of a suite: points and segment fits, and the corrections to the gammas at the target
struct CXFluxCalibration
{
    std::string monitor   = "MPAD";  ///< name of the beam monitor
    std::string reference = "MOLLY"; ///< detector whose counts the calibration gives (C = reference / monitor counts)
    std::vector<CXFluxEfficiencyPoint> efficiency; ///< of the reference detector; empty: 1 (with a warning)
    std::vector<CXFluxAbsorber> absorbers;         ///< between the target and the reference detector
    std::string notes;
    std::vector<CXFluxCalPoint> points;
    std::vector<CXFluxCalSegment> segments;
    //! Fitting method
    struct FitSettings
    {
        std::string method = "bayesian"; ///< "bayesian" (least squares, then MCMC) or "least_squares"
        int steps          = 20000;      ///< MCMC steps
        int burn_in        = 2000;       ///< MCMC steps discarded
        double cl          = 0.6827;     ///< level of the band
    } fit;

    bool Empty() const { return points.empty(); }
    //! Index of the segment that contains e (-1: none)
    int SegmentOf(double e_keV) const;
    //! Fits every segment to its points (weighted by Sigma()). Returns false on error (no segment, too few
    //! points...); messages lists the problems and warnings, one per line. samplers (optional) receives the MCMC
    //! sampler of each segment (nullptr when not Bayesian), e.g. for CXBayesianFitter::DrawDiagnostics
    bool Fit(std::string &messages, std::vector<std::shared_ptr<CXBayesianFitter>> *samplers = nullptr);
    //! C(E) and its error (fit covariance). Outside every segment the nearest one is used and warning is set.
    //! False when no fitted segment exists
    bool Eval(double e_keV, double &c, double &err, std::string *warning = nullptr) const;
    //! Value of segment i at e (no range check)
    double EvalSegment(size_t i, double e_keV, double *err = nullptr) const;
    //! Reads points from a text or CSV file: columns E, C [, dC]; lines starting with # are skipped, as are lines
    //! that do not start with a number (headers). energy_unit converts the first column to keV (1000 for MeV)
    static bool ReadPoints(const std::string &file, double energy_unit, std::vector<CXFluxCalPoint> &points,
                           std::string &error);
    //! Reads absorbers from a text or CSV file: columns name, thickness [, error] (no attenuation lengths).
    //! length_unit converts the thicknesses to cm (0.1 for mm). skipped: lines that could not be read (headers)
    static bool ReadAbsorbers(const std::string &file, double length_unit, std::vector<CXFluxAbsorber> &absorbers,
                              std::string &error, int *skipped = nullptr);
    //! Reads attenuation lengths from a text or CSV file: columns name, E, lambda [, error], or E, lambda [, error]
    //! for the absorber `name`. energy_unit converts E to keV, length_unit lambda to cm. Lengths sorted by energy
    static bool ReadAttenuationLengths(const std::string &file, double energy_unit, double length_unit,
                                       const std::string &name,
                                       std::map<std::string, std::vector<CXFluxAttenuationLength>> &lengths,
                                       std::string &error, int *skipped = nullptr);

    //! Efficiency of the reference detector at e (linear interpolation; outside the table, the nearest point,
    //! out_of_range set). False when no efficiency is given
    bool Efficiency(double e_keV, double &eff, double &err, bool *out_of_range = nullptr) const;
    //! Transmission of the absorbers at e, exp(-sum x / lambda), at the central values of the inputs, and the
    //! relative error of a linear propagation (the reported errors are Bayesian: SampleTransmission). 1 without
    //! absorbers
    double Transmission(double e_keV, double *rel_err = nullptr, std::string *warning = nullptr) const;

    static constexpr int kTransmissionSamples = 20000;
    //! Posterior draws of the transmission at some energies (Bayesian, see the top of this file): for each of n
    //! draws of the absorbers, per_draw receives T at every energy. Fixed seed: the same inputs give the same draws
    void SampleTransmission(const std::vector<double> &energies_keV, int n,
                            const std::function<void(const std::vector<double> &T)> &per_draw, unsigned seed = 4357) const;
    //! Posterior of the transmission at one energy
    CXPosterior TransmissionPosterior(double e_keV, int n = kTransmissionSamples, double cl = 0.6827) const;
    //! Posterior draws of the efficiency of the reference detector at some energies: each table point drawn
    //! independently (flat prior on ]0, 1]), then linearly interpolated. 1 everywhere without a table
    void SampleEfficiency(const std::vector<double> &energies_keV, int n,
                          const std::function<void(const std::vector<double> &eff)> &per_draw, unsigned seed = 4357) const;
    //! Posterior of the efficiency at one energy
    CXPosterior EfficiencyPosterior(double e_keV, int n = kTransmissionSamples, double cl = 0.6827) const;
};

//! Fit of a beam shape: Gaussian with an exponential tail on the low-energy side,
//!   f(E) = A exp(-t^2/2)            for t = (E - mu)/sigma >= -k
//!   f(E) = A exp(k^2/2 + k t)       for t < -k
//! (continuous with its derivative at t = -k; a smaller k starts the tail closer to the centroid and makes it longer)
struct CXShapeFit
{
    bool ok = false;
    bool bayesian = false;       ///< posterior mean +- sd of an MCMC (else least squares)
    double acceptance = 0.;      ///< MCMC acceptance rate
    double cl = 0.6827;          ///< level of the band
    std::vector<double> band_e, band_lo, band_hi; ///< credible (Bayesian) or confidence band of the fit
    double amplitude = 0., centroid = 0., sigma = 0., tail = 0.;     ///< A, mu (keV), sigma (keV), k (in sigma)
    double amplitude_err = 0., centroid_err = 0., sigma_err = 0., tail_err = 0.;
    double lo = 0., hi = 0.;     ///< fit range (keV): the bins fitted
    double chi2 = 0.; int ndf = 0;
    std::string fitted_at;

    double Eval(double e_keV) const;
    //! FWHM of the fitted function (keV)
    double FWHM() const;
    //! The model as a ROOT formula ([0] A, [1] mu, [2] sigma, [3] k)
    static const char *Formula();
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
    // ---- live fraction of the acquisition that counted the monitor
    double live_fraction = 1., live_fraction_err = 0.;

    // ---- beam shape (unfolded energy distribution of the beam); none: a Gaussian of the run's FWHM
    std::string shape_file, shape_hist; ///< where it was taken from (empty: none)
    double shape_energy_unit = 1.;      ///< factor to keV of its x axis (1000 when in MeV)
    std::string run_file;               ///< histogram file of the run holding flux/beam_shape and flux/gamma_per_keV
    //! what of the measured shape is used: "histogram" (its bins in [shape_lo, shape_hi]) or "fit" (shape_fit,
    //! evaluated over its fitted range). Used for the gammas, the gammas per keV (and the overlay) and the FWHM check
    std::string shape_use = "histogram";
    double shape_lo = 0., shape_hi = 0.; ///< energy range of the beam shape (keV); both 0: the whole histogram
    double fit_lo = 0., fit_hi = 0.;     ///< fit range (keV); both 0: the shape's range
    std::string shape_err_hist;          ///< histogram of shape_file giving the bin errors (empty: its own errors)
    CXFluxCalibration::FitSettings shape_fit_settings; ///< method of the fit of the shape
    CXShapeFit shape_fit;                ///< the last fit of the measured shape

    // ---- results
    bool computed = false;
    double conversion = 0., conversion_err = 0.; ///< C(E_beam), reference counts per monitor count
    double n_reference = 0., n_reference_err = 0.; ///< counts in the reference detector, C x monitor counts
    double efficiency = 1., efficiency_err = 0.;   ///< efficiency of the reference detector, beam-shape average
    double transmission = 1., transmission_err = 0.; ///< target -> reference detector, effective over the beam
                                                     ///< shape: posterior mean and sd
    double transmission_lo = 1., transmission_hi = 1.; ///< its central credible interval (68.27 %)
    double inv_transmission = 1., inv_transmission_err = 0.; ///< correction factor 1/T applied: posterior mean, sd
    int transmission_samples = 0;                    ///< posterior draws (0: no absorber)
    double n_gamma = 0., n_gamma_err = 0.;       ///< true number of gammas at the target during the run
    double n_gamma_lo = 0., n_gamma_hi = 0.;     ///< its central 68.27 % credible interval
    double rate = 0., rate_err = 0.;             ///< gammas per second at the target (0: no run time)
    double rate_lo = 0., rate_hi = 0.;           ///< its central 68.27 % credible interval
    int samples = 0;                             ///< posterior draws of the computation
    double shape_centroid = 0.;                  ///< mean energy of the beam shape, keV
    double shape_fwhm     = 0.;                  ///< FWHM measured on the beam shape (half-maximum crossings), keV
    bool shape_assumed    = false;               ///< no beam shape: Gaussian of the run's FWHM used
    std::string computed_at;
    std::string warnings; ///< of the last computation, one per line

    //! A measured beam shape was chosen (stored as flux/beam_shape of run_file)
    bool HasShape() const { return !shape_hist.empty(); }
    //! A range is set
    bool HasRange() const { return shape_hi > shape_lo && (shape_lo != 0. || shape_hi != 0.); }
    bool UsesFit() const { return HasShape() && shape_use == "fit"; }
    bool HasFitRange() const { return fit_hi > fit_lo && (fit_lo != 0. || fit_hi != 0.); }
};

namespace CXFlux
{
//! Folder of the run file holding the flux objects, and their names
extern const char *kDirectory;      ///< "flux"
extern const char *kBeamShape;      ///< "beam_shape"
extern const char *kBeamShapeFit;   ///< "beam_shape_fit": TF1 of the fit (when the fit is used)
extern const char *kBeamShapeUsed;  ///< "beam_shape_used": the shape the gammas per keV follow (range cut or fit)
extern const char *kGammaPerKeV;    ///< "gamma_per_keV": gammas at the target per keV during the run
extern const char *kGammaPerKeVs;   ///< "gamma_per_keV_s": the same per second (flux)
//! Posterior draws of a flux computation
constexpr int kFluxSamples = 20000;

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

//! Gaussian beam shape (bin contents = probability of each bin), owned by the caller
TH1D *GaussianShape(double centroid, double fwhm, const char *name);

//! Energy range of the beam shape (the one set, else the whole histogram) and the fit range (the one set,
//! else the shape's range)
void ShapeRange(TH1 *measured, const CXRunFlux &flux, double &lo, double &hi);
void FitRange(TH1 *measured, const CXRunFlux &flux, double &lo, double &hi);
//! Fits a beam shape (keV axis) over [lo, hi] with the model of CXShapeFit: least squares on the bin errors
//! (equal weights when the histogram has none), then, with the Bayesian method, MCMC of the posterior (flat
//! priors, chi2 likelihood) started there. sampler (optional) receives the MCMC sampler (nullptr if none)
bool FitShape(TH1 *shape, double lo, double hi, const CXFluxCalibration::FitSettings &settings, CXShapeFit &fit,
              std::string &error, std::shared_ptr<CXBayesianFitter> *sampler = nullptr);
//! The beam shape actually used, owned by the caller: the measured shape's bins whose centres are in the range,
//! or the fit (fitted over the fit range) evaluated over the shape's range (bins of at most sigma/10, contents =
//! integral of the fit over the bin)
TH1D *UsedShape(TH1 *measured, const CXRunFlux &flux, std::string &error);
//! Plot of a beam shape with its range and fit (if any). New canvas
TCanvas *DrawShape(TH1 *measured, const CXRunFlux &flux, const std::string &title, const char *name = "cx_beam_shape");

//! Gammas per keV: the shape scaled to an integral of n_gamma, divided by the bin widths; owned by the caller
TH1D *MakeGammaPerKeV(TH1 *shape, double n_gamma, const char *name);

//! Writes objects into <file>:flux/ (created if needed), replacing only the objects of the same name in flux/.
//! Nothing else of the file is changed
bool WriteRunObjects(const std::string &file, const std::vector<TObject *> &objects, std::string &error);
//! Reads flux/<name> of a file (owned by the caller, detached from the file); nullptr if missing
TH1 *ReadRunObject(const std::string &file, const std::string &name);

//! Plot of the calibration: points, each segment's fit with its 1-sigma band, segment boundaries, and optional
//! marks at some beam energies (e.g. the runs). New canvas (an older one of the same name is replaced)
TCanvas *DrawCalibration(const CXFluxCalibration &cal, const std::vector<double> &marks = {},
                         const char *name = "cx_flux_calibration");

//! Plot of the efficiency of the reference detector (points and interpolation), with marks at some energies
TCanvas *DrawEfficiency(const CXFluxCalibration &cal, const std::vector<double> &marks = {},
                        const char *name = "cx_flux_efficiency");
//! Plot of the transmission target -> reference detector, total and per absorber, with marks at some energies
TCanvas *DrawTransmission(const CXFluxCalibration &cal, const std::vector<double> &marks = {},
                          const char *name = "cx_flux_transmission");
//! Text of the corrections (efficiency table, absorbers) for the suite browser
std::string CorrectionsSummary(const CXFluxCalibration &cal);

//! Text summary of a run's flux (inputs, results, warnings), one item per line
std::string Summary(const CXRunFlux &flux, const std::string &monitor = "monitor", const std::string &reference = "reference");
//! Plot of the gammas per keV of a run, with the beam energy and the FWHM measured on the shape. New canvas
TCanvas *DrawGammaPerKeV(TH1 *gamma_per_keV, const std::string &title, double beam_energy, const CXRunFlux &flux,
                         const char *name = "cx_beam_flux");

//! Computes the gammas at the target (n_gamma, rate and errors), centroid and FWHM; writes flux/gamma_per_keV
//! (and flux/gamma_per_keV_s when the run time is known) into run_file.
//! beam_energy: nominal beam energy of the run (keV), user_fwhm: FWHM given by the user (keV, 0: none),
//! fwhm_tolerance: relative difference above which the measured FWHM is flagged.
//! Without a beam shape, a Gaussian of user_fwhm (else default_fwhm) centred on beam_energy is used
bool Compute(CXRunFlux &flux, const CXFluxCalibration &cal, double beam_energy, double user_fwhm,
             double fwhm_tolerance, std::string &error, double default_fwhm = 0.);
} // namespace CXFlux

#endif
