/********************************************************************************
 *   Analysis suite: a project that collects the peak fits of an NRF analysis   *
 *   (several beam-energy runs, several detectors) and attaches them to the     *
 *   transitions of a level scheme.                                             *
 *                                                                              *
 *   Storage: <directory>/suite.json (human readable) and                       *
 *            <directory>/fits.root  (snapshot of every saved fit)              *
 *                                                                              *
 *   Units: energies in keV, angles in degrees.                                 *
 *   Frame: beam along +z, phi = 0 along +x, theta is the polar angle to +z.    *
 *                                                                              *
 *   This software is governed by the CeCILL-B license under French law.       *
 ********************************************************************************/

#ifndef CXAnalysisSuite_H
#define CXAnalysisSuite_H

#include <map>
#include <string>
#include <vector>

#include "CXSuiteFlux.h"
#include "CXSuiteTarget.h"

class TH1;
class TGraph;

/// State of the 1D peak fitter options when a fit was done (indices of the 3-value arrays: 0 = value, 1 = min, 2 = max)
struct CXFitSettings
{
    bool use_lt = true, fix_lt = false, link_lt = false;
    bool use_rt = false, fix_rt = false, link_rt = false;
    bool fix_fwhm = false, link_fwhm = false, fwhm_from_ws = false;
    double fwhm_sigma = 2.;
    double fwhm[3] = {5.5, 2.7, 7.5};
    double lt[3]   = {-1.2, -5.5, -0.8};
    double rt[3]   = {1.2, 0.8, 5.5};
    bool fix_mean = false, fix_ampli = false;
    bool bkg_step = true, bkg_pol1 = false, bkg_exp = false;
    std::string fit_options;
    std::string minimizer;
    std::string algorithm;
    double tolerance = 0.;
    // fitting method: "frequentist" (minimizer only) or "bayesian" (minimizer, then MCMC sampling of the posterior)
    std::string method = "frequentist";
    int mcmc_steps     = 20000;
    int mcmc_burn_in   = 2000;
    double cl          = 0.6827; ///< confidence / credibility level of the band and intervals
    bool show_band     = true;
};

/// Result for one peak of a fit
struct CXPeakResult
{
    double seed = 0.;         ///< position of the peak arrow
    bool mean_fixed = false;
    double centroid = 0., centroid_err = 0.;
    double amplitude = 0., amplitude_err = 0.;
    double fwhm = 0., fwhm_err = 0.;           ///< gaussian FWHM
    double fwhm_real = 0., fwhm_real_err = 0.; ///< FWHM including the tails
    double left_tail = 0., right_tail = 0.;
    double area = 0., area_err = 0.;
    double area_eff = 0., area_eff_err = 0.;   ///< efficiency corrected (0 when no efficiency in the workspace)
    /// Bayesian fit: central credible intervals (settings.cl) of the centroid and area; lo == hi: none
    double centroid_lo = 0., centroid_hi = 0.;
    double area_lo = 0., area_hi = 0.;
};

/// Full description of one fit of the 1D peak fitter
struct CXFitRecord
{
    std::vector<CXPeakResult> peaks;
    double range_min = 0., range_max = 0.;
    bool bind_fwhm = false, bind_lt = false, bind_rt = false;
    bool valid = false;
    double chi2 = 0., ndf = 0., pvalue = 0.;
    std::vector<double> params, param_errors;
    CXFitSettings settings;
    std::string workspace; ///< workspace active during the fit (FWHM, efficiency)
};

struct CXSuiteSettings
{
    /// Applied to the histogram name: capture group 1 holds the detector part, the first run of detector names,
    /// optionally joined by '+' (c1c5_abE -> c1c5, addbackE_C1+C5 -> C1+C5)
    std::string detector_field_regex = "([A-Za-z]+[0-9]+(?:\\+?[A-Za-z]+[0-9]+)*)";
    /// The default detector_field_regex of older versions: suites still using it get the new default
    static constexpr const char *kOldDetectorFieldRegex = "^([^_]+)";
    /// Splits the detector part into detector names (c1c5 -> c1, c5)
    std::string detector_token_regex = "[A-Za-z]+[0-9]+";
    /// Applied to the file name: capture group 1 holds the beam energy (70Ge_6.77MeV.cal.hists.root -> 6.77)
    std::string beam_energy_regex = "([0-9]+(\\.[0-9]+)?) *MeV";
    double beam_energy_unit = 1000.; ///< factor converting the captured beam energy into keV
    double match_tolerance  = 2.;    ///< keV, for the transition suggestions
    double marker_fit_halfwidth = 8.; ///< keV, half-width of the fit range started from a spectrum marker (no previous fit)
    double beam_fwhm_rel = 0.03;      ///< relative beam FWHM used when a run has none (branch markers: levels within E_beam +- FWHM)
    bool apply_recoil       = true;  ///< recoil + Doppler correction of the level energies
    double flux_fwhm_tolerance = 0.05; ///< relative difference between the measured and the given beam FWHM that is flagged
    std::string det_sums; ///< detector sums last created in the run files ("C1+C5, C3+C7, B2"), see CXSuiteDetSums.h
};

struct CXSuiteRun
{
    int id = -1;
    std::string name;
    double beam_energy = 0.; ///< keV
    double beam_fwhm   = 0.; ///< keV, 0 = unknown
    std::vector<std::string> files;
    std::string notes;
    CXRunFlux flux; ///< beam flux (monitor counts, run time, beam shape and the gammas per keV)
    int target_id = -1; ///< target in the beam during the run, -1: not set
};

struct CXSuiteDetector
{
    std::string name;
    double theta    = 90.; ///< deg, polar angle to the beam (+z)
    double phi      = 0.;  ///< deg, azimuth from +x
    double distance = 0.;  ///< cm, 0 = unknown
    std::string notes;
};

struct CXSuiteLevel
{
    int id = -1;
    double energy = 0., energy_err = 0.; ///< current value (manual, or computed from a transition)
    std::string energy_mode = "manual";  ///< "manual" or "transition"
    int energy_transition_id = -1;       ///< used when energy_mode == "transition"
    std::string jpi;
    bool tentative = false;
    std::string notes;
    double ensdf_energy = -1., ensdf_energy_err = 0.; ///< ENSDF (adopted) level it was taken from, < 0: none
};

//! A level of the ENSDF adopted level scheme, from the tkn database
struct CXENSDFLevel
{
    double energy = 0., energy_err = 0.;
    std::string jpi;
    bool uncertain = false;
};

struct CXSuiteTransition
{
    int id = -1;
    int from_level = -1;
    int to_level   = -1;
    std::string energy_mode = "average"; ///< "average" (weighted mean of the observations) or "observation"
    int energy_observation_id = -1;      ///< used when energy_mode == "observation"
    std::string multipolarity;
    std::string notes;
    // computed by Recompute()
    double energy = 0., energy_err = 0.;  ///< Ei - Ef, recoil corrected
    double level_energy = 0., level_energy_err = 0.; ///< Ei deduced from the observations
    int n_used = 0;                       ///< observations entering the energy
    double chi2r = 0.;                    ///< reduced chi2 of the weighted mean
    bool has_energy = false;
};

/// A gamma line that is not a transition of the suite nucleus. Without a nucleus it is a background/contaminant line
/// (room background, contamination, calibration source), possible in every run; with one ("11B") it is a line of a
/// nucleus of the targets, possible only in the runs whose target holds that element.
struct CXSuiteKnownLine
{
    int id = -1;
    std::string name;                    ///< ex: 40K
    double energy = 0., energy_err = 0.; ///< keV, emitted at rest (no Doppler shift)
    std::string kind = "background";     ///< "background", "contaminant", "calibration" or "other"
    std::string notes;
    std::string nucleus; ///< nucleus of a target emitting the line ("11B"); empty: background/contaminant line
    bool shown = true;   ///< drawn as a spectrum marker
    /// Target line (nucleus set): level excited by the beam (keV) whose momentum Doppler shifts the line; < 0: the
    /// line is the ground-state decay of the excited level itself
    double beam_level = -1.;
};

struct CXSuiteObservation
{
    int id = -1;
    int transition_id = -1; ///< -1: unassigned
    int run_id = -1;
    std::vector<std::string> detectors;
    int peak_index = 0;     ///< index of this peak in the fit
    CXPeakResult peak;
    CXFitRecord fit;
    std::string hist_name, file_path, object_path; ///< where the histogram was read
    std::string date;
    int feeding_level_id = -1; ///< level excited by the beam (-1: the initial level of the transition)
    int known_line_id    = -1; ///< known line this peak belongs to (instead of a transition), -1: none
    std::string peak_type = "full-energy"; ///< one of CXAnalysisSuite::PeakTypes()
    bool excluded = false;
    std::string notes;
};

class CXAnalysisSuite
{
  public:
    std::string fName;
    std::string fDirectory; ///< folder holding suite.json and fits.root
    std::string fNucleus;
    double fMass = 0.;      ///< rest energy of the nucleus (keV)
    std::string fCreated;
    std::string fNotes;

    CXSuiteSettings fSettings;

    std::vector<CXSuiteRun> fRuns;
    std::vector<CXSuiteDetector> fDetectors;
    std::vector<CXSuiteLevel> fLevels;
    std::vector<CXSuiteTransition> fTransitions;
    std::vector<CXSuiteObservation> fObservations;
    std::vector<CXSuiteKnownLine> fKnownLines;
    CXFluxCalibration fFluxCalibration; ///< gammas per beam-monitor count as a function of the beam energy
    std::vector<CXSuiteTarget> fTargets;

    int fNextRunId = 0, fNextLevelId = 0, fNextTransitionId = 0, fNextObservationId = 0, fNextKnownLineId = 0, fNextTargetId = 0;

  public:
    CXAnalysisSuite() = default;

    /// Creates the folder <parent>/<name> and its suite.json; returns nullptr on error
    static CXAnalysisSuite *Create(const std::string &parent, const std::string &name, const std::string &nucleus,
                                   double mass, std::string &error);
    /// Opens a suite.json file, or a folder containing one; returns nullptr on error
    static CXAnalysisSuite *Open(const std::string &path, std::string &error);

    std::string GetJSONFileName() const { return fDirectory + "/suite.json"; }
    std::string GetROOTFileName() const { return fDirectory + "/fits.root"; }

    bool Save(std::string &error) const;

    // ---- look-ups (nullptr when not found)
    CXSuiteRun *GetRun(int id);
    CXSuiteTarget *GetTarget(int id);
    CXSuiteTarget *GetTargetByName(const std::string &name);
    CXSuiteRun *GetRunFromFile(const std::string &file);
    CXSuiteRun *GetRunFromBeamEnergy(double e_keV, double tolerance = 0.5);
    /// Levels excited by the beam: E_beam +- 2 FWHM (the run's, else settings.beam_fwhm_rel). False: beam energy unknown
    bool GetBeamWindow(double beam_energy, double beam_fwhm, double &lo, double &hi) const;
    bool GetBeamWindow(int run_id, double &lo, double &hi);
    CXSuiteDetector *GetDetector(const std::string &name); ///< case insensitive
    CXSuiteLevel *GetLevel(int id);
    CXSuiteTransition *GetTransition(int id);
    CXSuiteObservation *GetObservation(int id);
    CXSuiteKnownLine *GetKnownLine(int id);

    // ---- edition
    CXSuiteRun &AddRun(const std::string &name, double beam_energy);
    CXSuiteTarget &AddTarget(const CXSuiteTarget &target); ///< assigns a new id
    CXSuiteDetector &AddDetector(const std::string &name, double theta, double phi);
    CXSuiteLevel &AddLevel(double energy, const std::string &jpi = "");
    CXSuiteTransition &AddTransition(int from, int to);
    CXSuiteObservation &AddObservation(const CXSuiteObservation &obs); ///< assigns a new id
    CXSuiteKnownLine &AddKnownLine(const std::string &name, double energy, double energy_err = 0.,
                                   const std::string &kind = "background");
    /// Adds the usual room-background lines (annihilation, 40K, 208Tl, 214Bi, 228Ac) not yet defined; returns how many
    int AddCommonBackgroundLines();

    void RemoveRun(int id);          ///< and its observations
    void RemoveTarget(int id);       ///< the runs that used it have no target
    std::vector<int> GetRunsOfTarget(int target_id) const;
    //! The target holds an isotope of the element of nucleus ("11B": B)
    static bool TargetHoldsNucleus(const CXSuiteTarget &target, const std::string &nucleus);
    //! The target of the run holds the element of nucleus. True when the run, its target or the nucleus is not known:
    //! nothing is filtered out then
    bool RunHoldsNucleus(int run_id, const std::string &nucleus);
    //! The line can be seen in the run: a background/contaminant line, or a line of a nucleus of the run's target
    bool LineInRun(const CXSuiteKnownLine &line, int run_id);
    //! Targets holding the nucleus of a line (none for a background/contaminant line)
    std::vector<int> TargetsOfLine(const CXSuiteKnownLine &line) const;
    void RemoveDetector(const std::string &name);
    void RemoveLevel(int id);        ///< and its transitions (their observations become unassigned)
    void RemoveTransition(int id);   ///< its observations become unassigned
    void RemoveObservation(int id);
    void RemoveKnownLine(int id);    ///< its observations become unassigned

    std::vector<int> GetObservationsOfTransition(int transition_id) const;
    std::vector<int> GetObservationsOfKnownLine(int line_id) const;
    //! the transition has a full-energy fit (in any run): only then its escape peaks are marked and suggested
    bool IsIdentified(int transition_id) const;
    std::vector<int> GetTransitionsFromLevel(int level_id) const;
    std::vector<int> GetTransitionsToLevel(int level_id) const;
    /// Observations of the same transition (or known line, when known_line_id >= 0), peak type, run and detector group
    std::vector<int> FindDuplicates(int transition_id, int run_id, const std::vector<std::string> &dets,
                                    const std::string &peak_type = "full-energy", int known_line_id = -1) const;

    // ---- peak types
    static const std::vector<std::string> &PeakTypes(); ///< full-energy, single-escape, double-escape, sum, other
    static double EscapeEnergy(const std::string &peak_type); ///< 0, m_e c2 or 2 m_e c2
    static std::string PeakTypeTag(const std::string &peak_type); ///< "", "SE", "DE", "sum", "other"
    static bool HasEnergyShift(const std::string &peak_type);    ///< full-energy, single- or double-escape

    // ---- naming rules
    std::vector<std::string> ParseDetectors(const std::string &hist_name) const;
    bool ParseBeamEnergy(const std::string &file_name, double &e_keV) const;
    static std::string GroupName(const std::vector<std::string> &dets); ///< "C1+C5"
    static std::vector<std::string> SplitGroupName(const std::string &group);
    std::vector<std::string> GetDetectorGroups() const; ///< groups that have observations

    // ---- physics
    /// Mean cos(theta) of a detector group; ok = false if a detector is unknown
    double GetCosTheta(const std::vector<std::string> &dets, bool *ok = nullptr);
    /// Initial level energy deduced from one observation (recoil + Doppler corrected)
    bool GetObservationLevelEnergy(const CXSuiteObservation &obs, double &e, double &err);
    /// Expected gamma energy of a transition seen by a detector group
    bool GetExpectedGammaEnergy(const CXSuiteTransition &tr, const std::vector<std::string> &dets, double &eg);
    /// Expected gamma energy between two level energies (recoil + Doppler for these detectors when enabled)
    double ExpectedGammaEnergy(double ei, double ef, const std::vector<std::string> &dets);
    /// Expected energy of a line seen by a detector group: a target line (nucleus set) is emitted by a nucleus the
    /// beam excited, so it gets the recoil + Doppler shift with the mass of its nucleus; a background line does not
    double ExpectedLineEnergy(const CXSuiteKnownLine &line, const std::vector<std::string> &dets);
    /// Nuclear rest energy (keV) of a nucleus ("11B"): the suite's mass for the suite nucleus, else the tkn database
    double NucleusMass(const std::string &nucleus);
    /// Spin-parity selection rule for a candidate decay: dipole (E1/M1, no 0 -> 0) or E2 (same parity).
    /// Unknown or unparsable J^pi is allowed. Several values ("(1,2)+") are allowed when one of them is.
    static bool DecayAllowed(const std::string &jpi_i, const std::string &jpi_f);
    /// Expected peak position: the gamma energy minus the escape energy of the peak type
    bool GetExpectedPeakEnergy(const CXSuiteTransition &tr, const std::vector<std::string> &dets, const std::string &peak_type,
                               double &e);
    /// Updates the energies of the transitions and of the levels whose energy comes from a transition
    void Recompute();

    // ---- labels
    std::string LevelLabel(int level_id);
    std::string TransitionLabel(int transition_id);
    std::string RunLabel(int run_id);
    std::string KnownLineLabel(int line_id);       ///< "40K 1460.82"
    std::string ObservationTargetLabel(int obs_id); ///< transition or known line, with the peak type

    // ---- beam flux
    /// Histogram file of a run for the flux objects: preferred if it belongs to the run, else its first file
    std::string GetRunFluxFile(const CXSuiteRun &run, const std::string &preferred = "") const;
    /// Computes the flux of a run (CXFlux::Compute with the suite calibration and FWHM tolerance)
    bool ComputeRunFlux(int run_id, std::string &error);
    /// Run time of a run without one, from run_info/run_time of its file (CALib). True when it was filled
    bool FillRunTime(int run_id, std::string *note = nullptr);
    /// FillRunTime for every run; returns how many were filled
    int FillRunTimes();

    // ---- ROOT snapshots of the fits (fits.root)
    bool WriteSnapshot(int obs_id, TH1 *hist, TGraph *total, TGraph *background, TGraph *peak) const;
    bool ReadSnapshot(int obs_id, TH1 *&hist, TGraph *&total, TGraph *&background, TGraph *&peak) const;
    void DeleteSnapshot(int obs_id) const;

    static std::string Now();
    static double NuclearMassFromSymbol(const std::string &nucleus, bool &from_db);
    //! Adopted levels of a nucleus from the tkn ENSDF database (empty if unknown); levels with an unknown offset are skipped
    static std::vector<CXENSDFLevel> GetENSDFLevels(const std::string &nucleus);
    static double MassToU(double mass_keV);  ///< keV -> atomic mass units (u)
    static double MassFromU(double mass_u);  ///< u -> keV

  private:
    std::map<std::string, double> fMassCache; ///< NucleusMass() of the nuclei other than the suite nucleus
};

#endif
