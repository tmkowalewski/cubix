/********************************************************************************
 *   Analysis suite: see CXAnalysisSuite.h                                      *
 *                                                                              *
 *   This software is governed by the CeCILL-B license under French law.       *
 ********************************************************************************/

#include "CXAnalysisSuite.h"
#include "CXNRFKinematics.h"

#ifdef CX_JSON_FROM_TKN
#include "json.hpp"
#else
#include <nlohmann/json.hpp>
#endif

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <map>
#include <regex>
#include <set>
#include <sstream>

#include "TDirectory.h"
#include "TFile.h"
#include "TGraph.h"
#include "TH1.h"
#include "TKey.h"
#include "TMath.h"
#include "TSystem.h"

#include "tkmanager.h"
#include "tklevel_scheme.h"
#include "tknucleus.h"

using json = nlohmann::json;
using namespace std;

namespace
{
    const int kFormatVersion = 2; // 2: several nuclei, each level has its nucleus; lines are background lines

    string ToUpper(string s)
    {
        transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return toupper(c); });
        return s;
    }

    // ------------------------------------------------------------------ JSON conversions

    json ToJSON(const CXEffCurve &c)
    {
        json a = json::array();
        for (auto &p : c) a.push_back({p.e, p.de, p.v, p.dv});
        return a;
    }

    CXEffCurve CurveFromJSON(const json &j)
    {
        CXEffCurve c;
        for (auto &p : j)
            if (p.is_array() && p.size() == 4) c.push_back({p[0].get<double>(), p[1].get<double>(), p[2].get<double>(), p[3].get<double>()});
        return c;
    }

    json ToJSON(const CXDetectorEfficiency &e)
    {
        return json{{"formula", e.formula},
                    {"par_names", e.par_names},
                    {"params", e.params},
                    {"param_errors", e.param_errors},
                    {"covariance", e.covariance},
                    {"range_keV", {e.xmin, e.xmax}},
                    {"data_range_keV", {e.data_lo, e.data_hi}},
                    {"method", e.method},
                    {"chi2", e.chi2},
                    {"ndf", e.ndf},
                    {"points", e.points},
                    {"acceptance", e.acceptance},
                    {"cl", e.cl},
                    {"checks_passed", e.checks_passed},
                    {"band_keV", e.band_e},
                    {"band_lo", e.band_lo},
                    {"band_hi", e.band_hi},
                    {"fitted_at", e.fitted_at},
                    {"notes", e.notes}};
    }

    CXDetectorEfficiency EfficiencyFromJSON(const json &j)
    {
        CXDetectorEfficiency e;
        e.formula      = j.value("formula", string());
        e.par_names    = j.value("par_names", vector<string>());
        e.params       = j.value("params", vector<double>());
        e.param_errors = j.value("param_errors", vector<double>());
        e.covariance   = j.value("covariance", vector<double>());
        auto r         = j.value("range_keV", vector<double>{0., 0.});
        auto d         = j.value("data_range_keV", vector<double>{0., 0.});
        if (r.size() == 2) e.xmin = r[0], e.xmax = r[1];
        if (d.size() == 2) e.data_lo = d[0], e.data_hi = d[1];
        e.method        = j.value("method", string());
        e.chi2          = j.value("chi2", 0.);
        e.ndf           = j.value("ndf", 0);
        e.points        = j.value("points", 0);
        e.acceptance    = j.value("acceptance", 0.);
        e.cl            = j.value("cl", 0.6827);
        e.checks_passed = j.value("checks_passed", true);
        e.band_e        = j.value("band_keV", vector<double>());
        e.band_lo       = j.value("band_lo", vector<double>());
        e.band_hi       = j.value("band_hi", vector<double>());
        if (e.band_lo.size() != e.band_e.size() || e.band_hi.size() != e.band_e.size()) e.band_e.clear(), e.band_lo.clear(), e.band_hi.clear();
        e.fitted_at = j.value("fitted_at", string());
        e.notes     = j.value("notes", string());
        if (e.params.size() != 8) return CXDetectorEfficiency(); // only the RadWare function is handled
        if (e.method.empty())
        {
            // a toolkit fit imported as a TF1 (earlier versions): the same RadWare function, its covariance kept
            e.method    = "least_squares";
            e.fitted_at = j.value("imported_at", string());
            string from = j.value("source_file", string()) + ":" + j.value("source_object", string());
            e.notes     = "imported from " + from + " (fit of the efficiency toolkit)\n" + e.notes;
        }
        return e;
    }

    json ToJSON(const CXEfficiencyData &d)
    {
        json lines = json::array();
        for (auto &l : d.lines)
        {
            json counts = json::object();
            for (auto &[det, c] : l.counts) counts[det] = {c.first, c.second};
            lines.push_back(json{{"energy_keV", l.energy},
                                 {"energy_err_keV", l.energy_err},
                                 {"intensity_percent", l.intensity},
                                 {"intensity_err_percent", l.intensity_err},
                                 {"source", l.source},
                                 {"counts", counts}});
        }
        json sim = json::object();
        for (auto &[det, types] : d.simulation)
            for (auto &[type, curve] : types) sim[det][type] = ToJSON(curve);
        json sources = json::array();
        for (auto &x : d.sources)
            sources.push_back(json{{"source", x.name},
                                   {"status", x.status},
                                   {"activity_bq", x.activity},
                                   {"activity_err_bq", x.activity_err},
                                   {"elapsed_s", x.elapsed},
                                   {"live_fraction", x.live},
                                   {"live_fraction_err", x.live_err}});
        json capsules = json::array();
        for (auto &c : d.capsules)
            capsules.push_back(json{{"source", c.source},
                                    {"material", c.material},
                                    {"density_g_cm3", c.density},
                                    {"radius_cm", c.radius},
                                    {"thickness_cm", c.thickness},
                                    {"axis_theta_deg", c.axis_theta},
                                    {"axis_phi_deg", c.axis_phi}});
        json att = json::object();
        for (auto &[m, curve] : d.attenuation) att[m] = ToJSON(curve);
        return json{{"detectors", d.detectors},
                    {"lines", lines},
                    {"simulation", sim},
                    {"sources", sources},
                    {"capsules", capsules},
                    {"attenuation", att},
                    {"files",
                     {{"raw_counts", d.raw_file},
                      {"simulation", d.simulation_file},
                      {"exposure", d.exposure_file},
                      {"capsules", d.capsule_file},
                      {"attenuation", d.attenuation_file}}},
                    {"imported_at", d.imported_at},
                    {"settings",
                     {{"sim_min_energy_keV", d.sim_min_energy},
                      {"radware_G", d.radware_g},
                      {"fix_B", d.fix_b},
                      {"radware_B", d.radware_b},
                      {"radware_scale", d.radware_scale},
                      {"method", d.method},
                      {"steps", d.steps},
                      {"burn_in", d.burn_in},
                      {"cl", d.cl}}}};
    }

    CXEfficiencyData EfficiencyDataFromJSON(const json &j)
    {
        CXEfficiencyData d;
        d.detectors = j.value("detectors", vector<string>());
        for (auto &jl : j.value("lines", json::array()))
        {
            CXEfficiencyData::Line l;
            l.energy        = jl.value("energy_keV", 0.);
            l.energy_err    = jl.value("energy_err_keV", 0.);
            l.intensity     = jl.value("intensity_percent", 0.);
            l.intensity_err = jl.value("intensity_err_percent", 0.);
            l.source        = jl.value("source", string());
            const json counts = jl.value("counts", json::object());
            for (auto &[det, c] : counts.items())
                if (c.is_array() && c.size() == 2) l.counts[det] = {c[0].get<double>(), c[1].get<double>()};
            d.lines.push_back(l);
        }
        const json sim = j.value("simulation", json::object());
        for (auto &[det, types] : sim.items())
            for (auto &[type, curve] : types.items()) d.simulation[det][type] = CurveFromJSON(curve);
        for (auto &js : j.value("sources", json::array()))
        {
            CXEfficiencyData::Source x;
            x.name         = js.value("source", string());
            x.status       = js.value("status", string());
            x.activity     = js.value("activity_bq", 0.);
            x.activity_err = js.value("activity_err_bq", 0.);
            x.elapsed      = js.value("elapsed_s", 0.);
            x.live         = js.value("live_fraction", 0.);
            x.live_err     = js.value("live_fraction_err", 0.);
            d.sources.push_back(x);
        }
        for (auto &jc : j.value("capsules", json::array()))
        {
            CXEfficiencyData::Capsule c;
            c.source     = jc.value("source", string());
            c.material   = jc.value("material", string());
            c.density    = jc.value("density_g_cm3", 0.);
            c.radius     = jc.value("radius_cm", 0.);
            c.thickness  = jc.value("thickness_cm", 0.);
            c.axis_theta = jc.value("axis_theta_deg", 0.);
            c.axis_phi   = jc.value("axis_phi_deg", 0.);
            d.capsules.push_back(c);
        }
        const json att = j.value("attenuation", json::object());
        for (auto &[m, curve] : att.items()) d.attenuation[m] = CurveFromJSON(curve);
        auto f             = j.value("files", json::object());
        d.raw_file         = f.value("raw_counts", string());
        d.simulation_file  = f.value("simulation", string());
        d.exposure_file    = f.value("exposure", string());
        d.capsule_file     = f.value("capsules", string());
        d.attenuation_file = f.value("attenuation", string());
        d.imported_at      = j.value("imported_at", string());
        auto st            = j.value("settings", json::object());
        d.sim_min_energy   = st.value("sim_min_energy_keV", d.sim_min_energy);
        d.radware_g        = st.value("radware_G", d.radware_g);
        d.fix_b            = st.value("fix_B", d.fix_b);
        d.radware_b        = st.value("radware_B", d.radware_b);
        d.radware_scale    = st.value("radware_scale", d.radware_scale);
        d.method           = st.value("method", d.method);
        d.steps            = st.value("steps", d.steps);
        d.burn_in          = st.value("burn_in", d.burn_in);
        d.cl               = st.value("cl", d.cl);
        return d;
    }

    json ToJSON(const CXSuiteTarget &t)
    {
        json elements = json::array();
        for (auto &e : t.elements)
        {
            json isotopes = json::array();
            for (auto &i : e.isotopes) isotopes.push_back(json{{"A", i.A}, {"percent", i.percent}, {"percent_err", i.percent_err}});
            elements.push_back(json{{"symbol", e.symbol}, {"count", e.count}, {"count_err", e.count_err}, {"isotopes", isotopes}});
        }
        json j{{"id", t.id},
               {"name", t.name},
               {"diameter_mm", t.diameter},
               {"diameter_err_mm", t.diameter_err},
               {"mass_g", t.mass},
               {"mass_err_g", t.mass_err},
               {"elements", elements},
               {"isotope", t.isotope},
               {"notes", t.notes}};
        const auto &r = t.result;
        // posterior summary, kept so that the suite opens without recomputing (and readable)
        if (r.computed)
            j["areal_density"] = json{{"isotope", r.isotope},
                                      {"mean_per_mm2", r.mean},
                                      {"sd_per_mm2", r.sd},
                                      {"median_per_mm2", r.median},
                                      {"interval_per_mm2", {r.lo, r.hi}},
                                      {"credible_level", r.cl},
                                      {"samples", r.samples},
                                      {"molar_mass_g_per_mol", {r.molar_mass, r.molar_mass_err}},
                                      {"isotope_percent", {r.fraction, r.fraction_err}},
                                      {"isotope_atoms", {r.atoms, r.atoms_err}},
                                      {"notes", r.notes},
                                      {"date", r.date}};
        return j;
    }

    CXSuiteTarget TargetFromJSON(const json &j)
    {
        CXSuiteTarget t;
        t.id           = j.value("id", -1);
        t.name         = j.value("name", string());
        t.diameter     = j.value("diameter_mm", 0.);
        t.diameter_err = j.value("diameter_err_mm", 0.);
        t.mass         = j.value("mass_g", 0.);
        t.mass_err     = j.value("mass_err_g", 0.);
        t.isotope      = j.value("isotope", string());
        t.notes        = j.value("notes", string());
        for (auto &je : j.value("elements", json::array()))
        {
            CXTargetElement e;
            e.symbol    = je.value("symbol", string());
            e.count     = je.value("count", 1.);
            e.count_err = je.value("count_err", 0.);
            for (auto &ji : je.value("isotopes", json::array()))
                e.isotopes.push_back({ji.value("A", 0), ji.value("percent", 0.), ji.value("percent_err", 0.)});
            t.elements.push_back(e);
        }
        if (j.contains("areal_density"))
        {
            auto &a  = j["areal_density"];
            auto &r  = t.result;
            auto two = [&a](const char *key, double &v, double &e) {
                if (a.contains(key) && a[key].is_array() && a[key].size() == 2)
                {
                    v = a[key][0].get<double>();
                    e = a[key][1].get<double>();
                }
            };
            r.computed = true;
            r.isotope  = a.value("isotope", string());
            r.mean     = a.value("mean_per_mm2", 0.);
            r.sd       = a.value("sd_per_mm2", 0.);
            r.median   = a.value("median_per_mm2", 0.);
            two("interval_per_mm2", r.lo, r.hi);
            r.cl      = a.value("credible_level", r.cl);
            r.samples = a.value("samples", 0);
            two("molar_mass_g_per_mol", r.molar_mass, r.molar_mass_err);
            two("isotope_percent", r.fraction, r.fraction_err);
            two("isotope_atoms", r.atoms, r.atoms_err);
            if (a.contains("notes")) r.notes = a["notes"].get<vector<string>>();
            r.date = a.value("date", string());
        }
        return t;
    }

    json ToJSON(const CXRunFlux &f)
    {
        return json{{"monitor_mode", f.monitor_mode},
                    {"monitor_counts", f.monitor_counts},
                    {"monitor_err", f.monitor_err},
                    {"monitor_file", f.monitor_file},
                    {"monitor_hist", f.monitor_hist},
                    {"monitor_channel", f.monitor_channel},
                    {"time_mode", f.time_mode},
                    {"run_time_s", f.run_time},
                    {"time_file", f.time_file},
                    {"live_fraction", f.live_fraction},
                    {"live_fraction_err", f.live_fraction_err},
                    {"shape_file", f.shape_file},
                    {"shape_hist", f.shape_hist},
                    {"shape_energy_unit_keV", f.shape_energy_unit},
                    {"run_file", f.run_file},
                    {"shape_use", f.shape_use},
                    {"shape_lo_keV", f.shape_lo},
                    {"shape_hi_keV", f.shape_hi},
                    {"fit_lo_keV", f.fit_lo},
                    {"fit_hi_keV", f.fit_hi},
                    {"shape_err_hist", f.shape_err_hist},
                    {"shape_fit_method", json{{"method", f.shape_fit_settings.method},
                                              {"steps", f.shape_fit_settings.steps},
                                              {"burn_in", f.shape_fit_settings.burn_in},
                                              {"cl", f.shape_fit_settings.cl}}},
                    {"shape_fit", json{{"ok", f.shape_fit.ok},
                                       {"amplitude", f.shape_fit.amplitude},
                                       {"amplitude_err", f.shape_fit.amplitude_err},
                                       {"centroid_keV", f.shape_fit.centroid},
                                       {"centroid_err_keV", f.shape_fit.centroid_err},
                                       {"sigma_keV", f.shape_fit.sigma},
                                       {"sigma_err_keV", f.shape_fit.sigma_err},
                                       {"tail_k", f.shape_fit.tail},
                                       {"tail_k_err", f.shape_fit.tail_err},
                                       {"lo_keV", f.shape_fit.lo},
                                       {"hi_keV", f.shape_fit.hi},
                                       {"chi2", f.shape_fit.chi2},
                                       {"ndf", f.shape_fit.ndf},
                                       {"bayesian", f.shape_fit.bayesian},
                                       {"acceptance", f.shape_fit.acceptance},
                                       {"band_cl", f.shape_fit.cl},
                                       {"band_keV", f.shape_fit.band_e},
                                       {"band_lo", f.shape_fit.band_lo},
                                       {"band_hi", f.shape_fit.band_hi},
                                       {"fitted_at", f.shape_fit.fitted_at}}},
                    {"computed", f.computed},
                    {"conversion", f.conversion},
                    {"conversion_err", f.conversion_err},
                    {"n_reference", f.n_reference},
                    {"n_reference_err", f.n_reference_err},
                    {"efficiency", f.efficiency},
                    {"efficiency_err", f.efficiency_err},
                    {"transmission", f.transmission},
                    {"transmission_err", f.transmission_err},
                    {"transmission_lo", f.transmission_lo},
                    {"transmission_hi", f.transmission_hi},
                    {"inv_transmission", f.inv_transmission},
                    {"inv_transmission_err", f.inv_transmission_err},
                    {"transmission_samples", f.transmission_samples},
                    {"n_gamma_at_target_lo", f.n_gamma_lo},
                    {"n_gamma_at_target_hi", f.n_gamma_hi},
                    {"rate_per_s_lo", f.rate_lo},
                    {"rate_per_s_hi", f.rate_hi},
                    {"samples", f.samples},
                    {"n_gamma_at_target", f.n_gamma},
                    {"n_gamma_at_target_err", f.n_gamma_err},
                    {"rate_per_s", f.rate},
                    {"rate_per_s_err", f.rate_err},
                    {"shape_centroid_keV", f.shape_centroid},
                    {"shape_fwhm_keV", f.shape_fwhm},
                    {"shape_assumed_gaussian", f.shape_assumed},
                    {"computed_at", f.computed_at},
                    {"warnings", f.warnings}};
    }

    CXRunFlux RunFluxFromJSON(const json &j)
    {
        CXRunFlux f;
        f.monitor_mode      = j.value("monitor_mode", f.monitor_mode);
        f.monitor_counts    = j.value("monitor_counts", 0.);
        f.monitor_err       = j.value("monitor_err", 0.);
        f.monitor_file      = j.value("monitor_file", string());
        f.monitor_hist      = j.value("monitor_hist", string());
        f.monitor_channel   = j.value("monitor_channel", 0.);
        f.time_mode         = j.value("time_mode", f.time_mode);
        f.run_time          = j.value("run_time_s", 0.);
        f.time_file         = j.value("time_file", string());
        f.live_fraction     = j.value("live_fraction", 1.);
        f.live_fraction_err = j.value("live_fraction_err", 0.);
        f.shape_file        = j.value("shape_file", string());
        f.shape_hist        = j.value("shape_hist", string());
        f.shape_energy_unit = j.value("shape_energy_unit_keV", 1.);
        f.run_file          = j.value("run_file", string());
        f.shape_use         = j.value("shape_use", f.shape_use);
        f.shape_lo          = j.value("shape_lo_keV", 0.);
        f.shape_hi          = j.value("shape_hi_keV", 0.);
        f.fit_lo            = j.value("fit_lo_keV", 0.);
        f.fit_hi            = j.value("fit_hi_keV", 0.);
        f.shape_err_hist    = j.value("shape_err_hist", string());
        if (j.contains("shape_fit_method") && j["shape_fit_method"].is_object())
        {
            const json &m = j["shape_fit_method"];
            auto &st      = f.shape_fit_settings;
            st.method     = m.value("method", st.method);
            st.steps      = m.value("steps", st.steps);
            st.burn_in    = m.value("burn_in", st.burn_in);
            st.cl         = m.value("cl", st.cl);
        }
        if (j.contains("shape_fit") && j["shape_fit"].is_object())
        {
            const json &sf = j["shape_fit"];
            CXShapeFit &t  = f.shape_fit;
            t.ok            = sf.value("ok", false);
            t.amplitude     = sf.value("amplitude", 0.);
            t.amplitude_err = sf.value("amplitude_err", 0.);
            t.centroid      = sf.value("centroid_keV", 0.);
            t.centroid_err  = sf.value("centroid_err_keV", 0.);
            t.sigma         = sf.value("sigma_keV", 0.);
            t.sigma_err     = sf.value("sigma_err_keV", 0.);
            t.tail          = sf.value("tail_k", 0.);
            t.tail_err      = sf.value("tail_k_err", 0.);
            t.lo            = sf.value("lo_keV", 0.);
            t.hi            = sf.value("hi_keV", 0.);
            t.chi2          = sf.value("chi2", 0.);
            t.ndf           = sf.value("ndf", 0);
            t.fitted_at     = sf.value("fitted_at", string());
            t.bayesian      = sf.value("bayesian", false);
            t.acceptance    = sf.value("acceptance", 0.);
            t.cl            = sf.value("band_cl", 0.6827);
            t.band_e        = sf.value("band_keV", vector<double>());
            t.band_lo       = sf.value("band_lo", vector<double>());
            t.band_hi       = sf.value("band_hi", vector<double>());
        }
        f.computed          = j.value("computed", false);
        f.conversion        = j.value("conversion", 0.);
        f.conversion_err    = j.value("conversion_err", 0.);
        f.n_reference       = j.value("n_reference", 0.);
        f.n_reference_err   = j.value("n_reference_err", 0.);
        f.efficiency        = j.value("efficiency", 1.);
        f.efficiency_err    = j.value("efficiency_err", 0.);
        f.transmission      = j.value("transmission", 1.);
        f.transmission_err  = j.value("transmission_err", 0.);
        f.transmission_lo   = j.value("transmission_lo", f.transmission);
        f.transmission_hi   = j.value("transmission_hi", f.transmission);
        f.inv_transmission     = j.value("inv_transmission", 1.);
        f.inv_transmission_err = j.value("inv_transmission_err", 0.);
        f.transmission_samples = j.value("transmission_samples", 0);
        f.n_gamma_lo           = j.value("n_gamma_at_target_lo", 0.);
        f.n_gamma_hi           = j.value("n_gamma_at_target_hi", 0.);
        f.rate_lo              = j.value("rate_per_s_lo", 0.);
        f.rate_hi              = j.value("rate_per_s_hi", 0.);
        f.samples              = j.value("samples", 0);
        f.n_gamma           = j.value("n_gamma_at_target", 0.);
        f.n_gamma_err       = j.value("n_gamma_at_target_err", 0.);
        f.rate              = j.value("rate_per_s", 0.);
        f.rate_err          = j.value("rate_per_s_err", 0.);
        // computed by an older cubix (no corrections, or a linear transmission error): to compute again
        if (!j.contains("n_gamma_at_target") || !j.contains("samples")) f.computed = false;
        f.shape_centroid    = j.value("shape_centroid_keV", 0.);
        f.shape_fwhm        = j.value("shape_fwhm_keV", 0.);
        f.shape_assumed     = j.value("shape_assumed_gaussian", false);
        f.computed_at       = j.value("computed_at", string());
        f.warnings          = j.value("warnings", string());
        return f;
    }

    json ToJSON(const CXFluxCalibration &c)
    {
        json pts = json::array(), segs = json::array();
        for (auto &p : c.points) pts.push_back(json{{"energy_keV", p.energy}, {"value", p.value}, {"error", p.error}});
        for (auto &s : c.segments)
            segs.push_back(json{{"emin_keV", s.emin},
                                {"emax_keV", s.emax},
                                {"degree", s.degree},
                                {"label", s.label},
                                {"fitted", s.fitted},
                                {"params", s.params},
                                {"cov", s.cov},
                                {"chi2", s.chi2},
                                {"ndf", s.ndf},
                                {"npoints", s.npoints},
                                {"n_assumed_errors", s.nassumed},
                                {"bayesian", s.bayesian},
                                {"acceptance", s.acceptance},
                                {"band_cl", s.band_cl},
                                {"band_keV", s.band_e},
                                {"band_lo", s.band_lo},
                                {"band_hi", s.band_hi}});
        json eff = json::array(), abs = json::array();
        for (auto &p : c.efficiency) eff.push_back(json{{"energy_keV", p.energy}, {"value", p.value}, {"error", p.error}});
        for (auto &a : c.absorbers)
        {
            json ls = json::array();
            for (auto &l : a.lengths) ls.push_back(json{{"energy_keV", l.energy}, {"length_cm", l.length}, {"error_cm", l.error}});
            abs.push_back(json{{"name", a.name}, {"thickness_cm", a.thickness}, {"thickness_err_cm", a.thickness_err},
                               {"attenuation_lengths", ls}});
        }
        return json{{"monitor", c.monitor},
                    {"reference", c.reference},
                    {"notes", c.notes},
                    {"units", "value: reference counts per monitor count; polynomials in x = E / 1000 (MeV); error 0: 5 % assumed"},
                    {"reference_efficiency", eff},
                    {"absorbers", abs},
                    {"fit", json{{"method", c.fit.method},
                                 {"mcmc_steps", c.fit.steps},
                                 {"mcmc_burn_in", c.fit.burn_in},
                                 {"band_cl", c.fit.cl}}},
                    {"points", pts},
                    {"segments", segs}};
    }

    CXFluxCalibration FluxCalibrationFromJSON(const json &j)
    {
        CXFluxCalibration c;
        c.monitor   = j.value("monitor", c.monitor);
        c.reference = j.value("reference", c.reference);
        c.notes     = j.value("notes", string());
        for (auto &je : j.value("reference_efficiency", json::array()))
            c.efficiency.push_back(CXFluxEfficiencyPoint{je.value("energy_keV", 0.), je.value("value", 0.), je.value("error", 0.)});
        for (auto &ja : j.value("absorbers", json::array()))
        {
            CXFluxAbsorber a;
            a.name          = ja.value("name", string());
            a.thickness     = ja.value("thickness_cm", 0.);
            a.thickness_err = ja.value("thickness_err_cm", 0.);
            for (auto &jl : ja.value("attenuation_lengths", json::array()))
                a.lengths.push_back(CXFluxAttenuationLength{jl.value("energy_keV", 0.), jl.value("length_cm", 0.), jl.value("error_cm", 0.)});
            c.absorbers.push_back(a);
        }
        if (j.contains("fit"))
        {
            const json &jf = j["fit"];
            c.fit.method   = jf.value("method", c.fit.method);
            c.fit.steps    = jf.value("mcmc_steps", c.fit.steps);
            c.fit.burn_in  = jf.value("mcmc_burn_in", c.fit.burn_in);
            c.fit.cl       = jf.value("band_cl", c.fit.cl);
        }
        for (auto &jp : j.value("points", json::array()))
            c.points.push_back(CXFluxCalPoint{jp.value("energy_keV", 0.), jp.value("value", 0.), jp.value("error", 0.)});
        for (auto &js : j.value("segments", json::array()))
        {
            CXFluxCalSegment s;
            s.emin    = js.value("emin_keV", 0.);
            s.emax    = js.value("emax_keV", 0.);
            s.degree  = js.value("degree", 1);
            s.label   = js.value("label", string());
            s.fitted  = js.value("fitted", false);
            if (js.contains("params")) s.params = js["params"].get<vector<double>>();
            if (js.contains("cov")) s.cov = js["cov"].get<vector<double>>();
            s.chi2    = js.value("chi2", 0.);
            s.ndf     = js.value("ndf", 0);
            s.npoints = js.value("npoints", 0);
            s.nassumed   = js.value("n_assumed_errors", 0);
            s.bayesian   = js.value("bayesian", false);
            s.acceptance = js.value("acceptance", 0.);
            s.band_cl    = js.value("band_cl", 0.6827);
            if (js.contains("band_keV")) s.band_e = js["band_keV"].get<vector<double>>();
            if (js.contains("band_lo")) s.band_lo = js["band_lo"].get<vector<double>>();
            if (js.contains("band_hi")) s.band_hi = js["band_hi"].get<vector<double>>();
            if (s.band_lo.size() != s.band_e.size() || s.band_hi.size() != s.band_e.size()) s.band_e.clear();
            c.segments.push_back(s);
        }
        return c;
    }

    json ToJSON(const CXFitSettings &s)
    {
        return json{{"use_lt", s.use_lt},
                    {"fix_lt", s.fix_lt},
                    {"link_lt", s.link_lt},
                    {"use_rt", s.use_rt},
                    {"fix_rt", s.fix_rt},
                    {"link_rt", s.link_rt},
                    {"fix_fwhm", s.fix_fwhm},
                    {"link_fwhm", s.link_fwhm},
                    {"fwhm_from_ws", s.fwhm_from_ws},
                    {"fwhm_sigma", s.fwhm_sigma},
                    {"fwhm", {s.fwhm[0], s.fwhm[1], s.fwhm[2]}},
                    {"lt", {s.lt[0], s.lt[1], s.lt[2]}},
                    {"rt", {s.rt[0], s.rt[1], s.rt[2]}},
                    {"fix_mean", s.fix_mean},
                    {"fix_ampli", s.fix_ampli},
                    {"bkg_step", s.bkg_step},
                    {"bkg_pol1", s.bkg_pol1},
                    {"bkg_exp", s.bkg_exp},
                    {"fit_options", s.fit_options},
                    {"minimizer", s.minimizer},
                    {"algorithm", s.algorithm},
                    {"tolerance", s.tolerance},
                    {"method", s.method},
                    {"mcmc_steps", s.mcmc_steps},
                    {"mcmc_burn_in", s.mcmc_burn_in},
                    {"cl", s.cl},
                    {"show_band", s.show_band}};
    }

    void Get3(const json &j, const char *key, double *v)
    {
        if (j.contains(key) && j[key].is_array() && j[key].size() == 3)
            for (int i = 0; i < 3; i++) v[i] = j[key][i].get<double>();
    }

    CXFitSettings SettingsFromJSON(const json &j)
    {
        CXFitSettings s;
        s.use_lt       = j.value("use_lt", s.use_lt);
        s.fix_lt       = j.value("fix_lt", s.fix_lt);
        s.link_lt      = j.value("link_lt", s.link_lt);
        s.use_rt       = j.value("use_rt", s.use_rt);
        s.fix_rt       = j.value("fix_rt", s.fix_rt);
        s.link_rt      = j.value("link_rt", s.link_rt);
        s.fix_fwhm     = j.value("fix_fwhm", s.fix_fwhm);
        s.link_fwhm    = j.value("link_fwhm", s.link_fwhm);
        s.fwhm_from_ws = j.value("fwhm_from_ws", s.fwhm_from_ws);
        s.fwhm_sigma   = j.value("fwhm_sigma", s.fwhm_sigma);
        Get3(j, "fwhm", s.fwhm);
        Get3(j, "lt", s.lt);
        Get3(j, "rt", s.rt);
        s.fix_mean    = j.value("fix_mean", s.fix_mean);
        s.fix_ampli   = j.value("fix_ampli", s.fix_ampli);
        s.bkg_step    = j.value("bkg_step", s.bkg_step);
        s.bkg_pol1    = j.value("bkg_pol1", s.bkg_pol1);
        s.bkg_exp     = j.value("bkg_exp", s.bkg_exp);
        s.fit_options = j.value("fit_options", s.fit_options);
        s.minimizer   = j.value("minimizer", s.minimizer);
        s.algorithm   = j.value("algorithm", s.algorithm);
        s.tolerance   = j.value("tolerance", s.tolerance);
        s.method       = j.value("method", s.method);
        s.mcmc_steps   = j.value("mcmc_steps", s.mcmc_steps);
        s.mcmc_burn_in = j.value("mcmc_burn_in", s.mcmc_burn_in);
        s.cl           = j.value("cl", s.cl);
        s.show_band    = j.value("show_band", s.show_band);
        return s;
    }

    json ToJSON(const CXPeakResult &p)
    {
        return json{{"seed", p.seed},
                    {"mean_fixed", p.mean_fixed},
                    {"centroid", p.centroid},
                    {"centroid_err", p.centroid_err},
                    {"amplitude", p.amplitude},
                    {"amplitude_err", p.amplitude_err},
                    {"fwhm", p.fwhm},
                    {"fwhm_err", p.fwhm_err},
                    {"fwhm_real", p.fwhm_real},
                    {"fwhm_real_err", p.fwhm_real_err},
                    {"left_tail", p.left_tail},
                    {"right_tail", p.right_tail},
                    {"area", p.area},
                    {"area_err", p.area_err},
                    {"area_eff", p.area_eff},
                    {"area_eff_err", p.area_eff_err},
                    {"centroid_interval", {p.centroid_lo, p.centroid_hi}},
                    {"area_interval", {p.area_lo, p.area_hi}}};
    }

    CXPeakResult PeakFromJSON(const json &j)
    {
        CXPeakResult p;
        p.seed          = j.value("seed", 0.);
        p.mean_fixed    = j.value("mean_fixed", false);
        p.centroid      = j.value("centroid", 0.);
        p.centroid_err  = j.value("centroid_err", 0.);
        p.amplitude     = j.value("amplitude", 0.);
        p.amplitude_err = j.value("amplitude_err", 0.);
        p.fwhm          = j.value("fwhm", 0.);
        p.fwhm_err      = j.value("fwhm_err", 0.);
        p.fwhm_real     = j.value("fwhm_real", 0.);
        p.fwhm_real_err = j.value("fwhm_real_err", 0.);
        p.left_tail     = j.value("left_tail", 0.);
        p.right_tail    = j.value("right_tail", 0.);
        p.area          = j.value("area", 0.);
        p.area_err      = j.value("area_err", 0.);
        p.area_eff      = j.value("area_eff", 0.);
        p.area_eff_err  = j.value("area_eff_err", 0.);
        auto get2 = [&j](const char *key, double &lo, double &hi) {
            if (j.contains(key) && j[key].is_array() && j[key].size() == 2)
            {
                lo = j[key][0].get<double>();
                hi = j[key][1].get<double>();
            }
        };
        get2("centroid_interval", p.centroid_lo, p.centroid_hi);
        get2("area_interval", p.area_lo, p.area_hi);
        return p;
    }

    json ToJSON(const CXFitRecord &f)
    {
        json peaks = json::array();
        for (auto &p : f.peaks) peaks.push_back(ToJSON(p));
        return json{{"range", {f.range_min, f.range_max}},
                    {"bind_fwhm", f.bind_fwhm},
                    {"bind_lt", f.bind_lt},
                    {"bind_rt", f.bind_rt},
                    {"valid", f.valid},
                    {"chi2", f.chi2},
                    {"ndf", f.ndf},
                    {"pvalue", f.pvalue},
                    {"params", f.params},
                    {"param_errors", f.param_errors},
                    {"settings", ToJSON(f.settings)},
                    {"workspace", f.workspace},
                    {"peaks", peaks}};
    }

    CXFitRecord FitFromJSON(const json &j)
    {
        CXFitRecord f;
        if (j.contains("range") && j["range"].size() == 2)
        {
            f.range_min = j["range"][0].get<double>();
            f.range_max = j["range"][1].get<double>();
        }
        f.bind_fwhm = j.value("bind_fwhm", false);
        f.bind_lt   = j.value("bind_lt", false);
        f.bind_rt   = j.value("bind_rt", false);
        f.valid     = j.value("valid", false);
        f.chi2      = j.value("chi2", 0.);
        f.ndf       = j.value("ndf", 0.);
        f.pvalue    = j.value("pvalue", 0.);
        if (j.contains("params")) f.params = j["params"].get<vector<double>>();
        if (j.contains("param_errors")) f.param_errors = j["param_errors"].get<vector<double>>();
        if (j.contains("settings")) f.settings = SettingsFromJSON(j["settings"]);
        f.workspace = j.value("workspace", string());
        if (j.contains("peaks"))
            for (auto &p : j["peaks"]) f.peaks.push_back(PeakFromJSON(p));
        return f;
    }
} // namespace

// ====================================================================== creation / IO

string CXAnalysisSuite::Now()
{
    time_t t = time(nullptr);
    char buf[64];
    strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", localtime(&t));
    return buf;
}

double CXAnalysisSuite::MassToU(double mass_keV) { return mass_keV / CXNRF::kAtomicMassUnit_keV; }
double CXAnalysisSuite::MassFromU(double mass_u) { return mass_u * CXNRF::kAtomicMassUnit_keV; }

vector<CXENSDFLevel> CXAnalysisSuite::GetENSDFLevels(const string &nucleus)
{
    vector<CXENSDFLevel> levels;
    if (gmanager == nullptr || !gmanager->known_nucleus(tkn::tkstring(nucleus.c_str()))) return levels;
    auto nuc = gmanager->get_nucleus(tkn::tkstring(nucleus.c_str()));
    if (!nuc) return levels;
    auto scheme = nuc->get_level_scheme();
    if (!scheme) return levels;

    // dataset ids are global: select the adopted dataset by its name
    for (auto &d : scheme->get_datasets())
        if (d.second && tkn::tkstring(d.second->get_name()).contains("ADOPTED LEVELS"))
        {
            scheme->select_dataset(d.first);
            break;
        }

    for (auto &l : scheme->get_levels())
    {
        if (!l || l->is_energy_offset()) continue;
        CXENSDFLevel e;
        e.energy     = l->get_energy();
        auto m       = l->get_energy_measure();
        e.energy_err = m ? m->get_error() : 0.;
        if (!std::isfinite(e.energy_err) || e.energy_err < 0.) e.energy_err = 0.;
        e.jpi       = l->get_spin_parity_str().data();
        if (e.jpi == "?") e.jpi.clear();
        e.uncertain = l->is_uncertain();
        if (std::isfinite(e.energy)) levels.push_back(e);
    }
    sort(levels.begin(), levels.end(), [](const CXENSDFLevel &a, const CXENSDFLevel &b) { return a.energy < b.energy; });
    return levels;
}

double CXAnalysisSuite::NuclearMassFromSymbol(const string &nucleus, bool &from_db)
{
    from_db = false;
    // mass number from the leading digits (70Ge)
    int A = 0;
    size_t i = 0;
    while (i < nucleus.size() && isdigit((unsigned char)nucleus[i])) A = 10 * A + (nucleus[i++] - '0');
    if (A <= 0) return 0.;

    double mass = A * CXNRF::kAtomicMassUnit_keV;
    // the tknucleus constructor does not handle unknown nuclei: ask the manager first
    if (gmanager == nullptr || !gmanager->known_nucleus(tkn::tkstring(nucleus.c_str()))) return mass;
    auto nuc = gmanager->get_nucleus(tkn::tkstring(nucleus.c_str()));
    if (nuc && nuc->get_a() == A)
    {
        double excess = nuc->get_mass_excess();
        if (std::isfinite(excess))
        {
            // atomic mass minus the electrons (their binding energy is negligible here)
            mass    = A * CXNRF::kAtomicMassUnit_keV + excess - nuc->get_z() * CXNRF::kElectronMass_keV;
            from_db = true;
        }
    }
    return mass;
}

CXAnalysisSuite *CXAnalysisSuite::Create(const string &parent, const string &name, const vector<pair<string, double>> &nuclei,
                                         string &error)
{
    if (name.empty())
    {
        error = "empty suite name";
        return nullptr;
    }
    string dir = parent + "/" + name;
    if (!gSystem->AccessPathName((dir + "/suite.json").c_str()))
    {
        error = "a suite already exists in " + dir;
        return nullptr;
    }
    if (gSystem->mkdir(dir.c_str(), true) != 0 && gSystem->AccessPathName(dir.c_str()))
    {
        error = "cannot create the folder " + dir;
        return nullptr;
    }

    auto *suite       = new CXAnalysisSuite;
    suite->fName      = name;
    suite->fDirectory = dir;
    suite->fCreated   = Now();
    suite->fLoadedFormat = kFormatVersion;

    for (auto &n : nuclei) suite->AddNucleus(n.first, n.second); // each with its ground state
    suite->AddCommonBackgroundLines();

    if (!suite->Save(error))
    {
        delete suite;
        return nullptr;
    }
    return suite;
}

CXAnalysisSuite *CXAnalysisSuite::Open(const string &path, string &error)
{
    string file = path;
    Long_t id, flags, modtime;
    Long64_t size;
    if (gSystem->GetPathInfo(path.c_str(), &id, &size, &flags, &modtime) == 0 && (flags & 2)) file = path + "/suite.json";

    ifstream in(file);
    if (!in)
    {
        error = "cannot read " + file;
        return nullptr;
    }

    json j;
    try
    {
        in >> j;
    } catch (const exception &e)
    {
        error = string("invalid JSON in ") + file + ": " + e.what();
        return nullptr;
    }

    auto *s = new CXAnalysisSuite;
    try
    {
        TString dir = gSystem->GetDirName(file.c_str());
        if (!gSystem->IsAbsoluteFileName(dir)) dir = Form("%s/%s", gSystem->WorkingDirectory(), dir.Data());
        dir.ReplaceAll("/./", "/");
        if (dir.EndsWith("/.")) dir.Remove(dir.Length() - 2);
        s->fDirectory = dir.Data();

        s->fName         = j.value("name", string("suite"));
        s->fLoadedFormat = j.value("format_version", 1);
        if (j.contains("nuclei"))
            for (auto &jn : j["nuclei"])
            {
                CXSuiteNucleus n;
                n.name  = jn.value("name", string());
                n.mass  = jn.value("mass_keV", 0.);
                if (n.mass <= 0.) n.mass = MassFromU(jn.value("mass_u", 0.));
                n.notes = jn.value("notes", string());
                if (!n.name.empty()) s->fNuclei.push_back(n);
            }
        else if (!j.value("nucleus", string()).empty())
        {
            // format 1: the one nucleus of the suite
            CXSuiteNucleus n;
            n.name = NormalizeNucleus(j.value("nucleus", string()));
            if (n.name.empty()) n.name = j.value("nucleus", string());
            n.mass = j.value("mass_keV", 0.);
            if (n.mass <= 0.) n.mass = MassFromU(j.value("mass_u", 0.));
            s->fNuclei.push_back(n);
        }
        s->fCreated = j.value("created", string());
        s->fNotes   = j.value("notes", string());

        if (j.contains("settings"))
        {
            auto &js                            = j["settings"];
            s->fSettings.detector_field_regex = js.value("detector_field_regex", s->fSettings.detector_field_regex);
            // the old default reads the same names as the new one, which also reads addbackE_C1+C5
            if (s->fSettings.detector_field_regex == CXSuiteSettings::kOldDetectorFieldRegex)
                s->fSettings.detector_field_regex = CXSuiteSettings().detector_field_regex;
            s->fSettings.detector_token_regex = js.value("detector_token_regex", s->fSettings.detector_token_regex);
            s->fSettings.beam_energy_regex    = js.value("beam_energy_regex", s->fSettings.beam_energy_regex);
            s->fSettings.beam_energy_unit     = js.value("beam_energy_unit_keV", s->fSettings.beam_energy_unit);
            s->fSettings.match_tolerance      = js.value("match_tolerance_keV", s->fSettings.match_tolerance);
            s->fSettings.marker_fit_halfwidth = js.value("marker_fit_halfwidth_keV", s->fSettings.marker_fit_halfwidth);
            s->fSettings.beam_fwhm_rel        = js.value("beam_fwhm_rel", s->fSettings.beam_fwhm_rel);
            s->fSettings.excitation_threshold = js.value("excitation_threshold", s->fSettings.excitation_threshold);
            s->fSettings.apply_recoil         = js.value("apply_recoil", s->fSettings.apply_recoil);
            s->fSettings.flux_fwhm_tolerance  = js.value("flux_fwhm_tolerance", s->fSettings.flux_fwhm_tolerance);
            s->fSettings.det_sums             = js.value("det_sums", s->fSettings.det_sums);
            s->fSettings.livetime_line        = js.value("livetime_line_keV", s->fSettings.livetime_line);
        }

        for (auto &jr : j.value("runs", json::array()))
        {
            CXSuiteRun r;
            r.id          = jr.value("id", -1);
            r.name        = jr.value("name", string());
            r.beam_energy = jr.value("beam_energy_keV", 0.);
            r.beam_fwhm   = jr.value("beam_fwhm_keV", 0.);
            if (jr.contains("files")) r.files = jr["files"].get<vector<string>>();
            r.notes = jr.value("notes", string());
            if (jr.contains("flux")) r.flux = RunFluxFromJSON(jr["flux"]);
            r.target_id = jr.value("target", -1);
            const json overrides = jr.value("livetime_override", json::object());
            for (auto &[det, v] : overrides.items())
                if (v.is_array() && v.size() == 2) r.livetime_override[det] = {v[0].get<double>(), v[1].get<double>()};
            s->fRuns.push_back(r);
        }
        for (auto &jt : j.value("targets", json::array())) s->fTargets.push_back(TargetFromJSON(jt));
        if (j.contains("flux_calibration")) s->fFluxCalibration = FluxCalibrationFromJSON(j["flux_calibration"]);
        if (j.contains("efficiency_calibration")) s->fEfficiencyData = EfficiencyDataFromJSON(j["efficiency_calibration"]);
        for (auto &jd : j.value("detectors", json::array()))
        {
            CXSuiteDetector d;
            d.name     = jd.value("name", string());
            d.theta    = jd.value("theta_deg", 90.);
            d.phi      = jd.value("phi_deg", 0.);
            d.distance = jd.value("distance_cm", 0.);
            d.notes    = jd.value("notes", string());
            if (jd.contains("efficiency")) d.efficiency = EfficiencyFromJSON(jd["efficiency"]);
            d.livetime_ref_rate     = jd.value("livetime_reference_rate_per_s", 0.);
            d.livetime_ref_rate_err = jd.value("livetime_reference_rate_err_per_s", 0.);
            s->fDetectors.push_back(d);
        }
        for (auto &jl : j.value("levels", json::array()))
        {
            CXSuiteLevel l;
            l.id                   = jl.value("id", -1);
            l.nucleus              = jl.value("nucleus", s->fNuclei.empty() ? string() : s->fNuclei.front().name);
            l.energy               = jl.value("energy_keV", 0.);
            l.energy_err           = jl.value("energy_err_keV", 0.);
            l.energy_mode          = jl.value("energy_mode", string("manual"));
            l.energy_transition_id = jl.value("energy_transition", -1);
            l.jpi                  = jl.value("jpi", string());
            l.tentative            = jl.value("tentative", false);
            l.notes                = jl.value("notes", string());
            l.ensdf_energy         = jl.value("ensdf_energy_keV", -1.);
            l.ensdf_energy_err     = jl.value("ensdf_energy_err_keV", 0.);
            s->fLevels.push_back(l);
        }
        for (auto &jt : j.value("transitions", json::array()))
        {
            CXSuiteTransition t;
            t.id                    = jt.value("id", -1);
            t.from_level            = jt.value("from_level", -1);
            t.to_level              = jt.value("to_level", -1);
            t.energy_mode           = jt.value("energy_mode", string("average"));
            t.energy_observation_id = jt.value("energy_observation", -1);
            t.multipolarity         = jt.value("multipolarity", string());
            t.notes                 = jt.value("notes", string());
            s->fTransitions.push_back(t);
        }
        for (auto &jo : j.value("observations", json::array()))
        {
            CXSuiteObservation o;
            o.id            = jo.value("id", -1);
            o.transition_id = jo.value("transition", -1);
            o.run_id        = jo.value("run", -1);
            if (jo.contains("detectors")) o.detectors = jo["detectors"].get<vector<string>>();
            o.peak_index = jo.value("peak_index", 0);
            if (jo.contains("peak")) o.peak = PeakFromJSON(jo["peak"]);
            if (jo.contains("fit")) o.fit = FitFromJSON(jo["fit"]);
            o.hist_name        = jo.value("histogram", string());
            o.file_path        = jo.value("file", string());
            o.object_path      = jo.value("object_path", string());
            o.date             = jo.value("date", string());
            o.feeding_level_id = jo.value("feeding_level", -1);
            o.peak_type        = jo.value("peak_type", string("full-energy"));
            o.known_line_id    = jo.value("known_line", -1);
            if (find(PeakTypes().begin(), PeakTypes().end(), o.peak_type) == PeakTypes().end()) o.peak_type = "other";
            o.excluded         = jo.value("excluded", false);
            o.notes            = jo.value("notes", string());
            s->fObservations.push_back(o);
        }
        for (auto &jk : j.value("known_lines", json::array()))
        {
            CXSuiteKnownLine k;
            k.id         = jk.value("id", -1);
            k.name       = jk.value("name", string());
            k.energy     = jk.value("energy_keV", 0.);
            k.energy_err = jk.value("energy_err_keV", 0.);
            k.beam_level = jk.value("beam_level_keV", -1.);
            k.kind       = jk.value("kind", string("background"));
            k.notes      = jk.value("notes", string());
            k.nucleus    = jk.value("nucleus", string());
            k.shown      = jk.value("shown", true);
            s->fKnownLines.push_back(k);
        }
    } catch (const exception &e)
    {
        error = string("unexpected content in ") + file + ": " + e.what();
        delete s;
        return nullptr;
    }

    for (auto &r : s->fRuns) s->fNextRunId = max(s->fNextRunId, r.id + 1);
    for (auto &l : s->fLevels) s->fNextLevelId = max(s->fNextLevelId, l.id + 1);
    for (auto &t : s->fTransitions) s->fNextTransitionId = max(s->fNextTransitionId, t.id + 1);
    for (auto &o : s->fObservations) s->fNextObservationId = max(s->fNextObservationId, o.id + 1);
    for (auto &k : s->fKnownLines) s->fNextKnownLineId = max(s->fNextKnownLineId, k.id + 1);
    for (auto &t : s->fTargets) s->fNextTargetId = max(s->fNextTargetId, t.id + 1);

    // an older format is converted when saved: keep a copy of the file as it was
    if (s->fLoadedFormat < kFormatVersion)
    {
        string backup = file + Form(".format%d-backup", s->fLoadedFormat);
        if (gSystem->AccessPathName(backup.c_str()) && gSystem->CopyFile(file.c_str(), backup.c_str(), kFALSE) == 0)
            s->fBackupFile = backup;
        else if (!gSystem->AccessPathName(backup.c_str()))
            s->fBackupFile = backup; // made at an earlier opening
    }

    s->Recompute();
    return s;
}

bool CXAnalysisSuite::Save(string &error) const
{
    json j;
    j["format_version"] = kFormatVersion;
    j["name"]           = fName;
    json nuclei         = json::array();
    for (auto &n : fNuclei)
        nuclei.push_back(json{{"name", n.name}, {"mass_keV", n.mass}, {"mass_u", MassToU(n.mass)}, {"notes", n.notes}});
    j["nuclei"]         = nuclei;
    j["created"]        = fCreated;
    j["modified"]       = Now();
    j["notes"]          = fNotes;
    j["frame"] = "beam along +z, phi = 0 along +x, theta = polar angle to +z (deg); energies in keV";

    j["settings"] = json{{"detector_field_regex", fSettings.detector_field_regex},
                         {"detector_token_regex", fSettings.detector_token_regex},
                         {"beam_energy_regex", fSettings.beam_energy_regex},
                         {"beam_energy_unit_keV", fSettings.beam_energy_unit},
                         {"match_tolerance_keV", fSettings.match_tolerance},
                         {"marker_fit_halfwidth_keV", fSettings.marker_fit_halfwidth},
                         {"beam_fwhm_rel", fSettings.beam_fwhm_rel},
                         {"excitation_threshold", fSettings.excitation_threshold},
                         {"apply_recoil", fSettings.apply_recoil},
                         {"flux_fwhm_tolerance", fSettings.flux_fwhm_tolerance},
                         {"det_sums", fSettings.det_sums},
                         {"livetime_line_keV", fSettings.livetime_line}};

    json runs = json::array();
    for (auto &r : fRuns)
    {
        json overrides = json::object();
        for (auto &[det, v] : r.livetime_override) overrides[det] = {v.first, v.second};
        runs.push_back(json{{"id", r.id},
                            {"name", r.name},
                            {"beam_energy_keV", r.beam_energy},
                            {"beam_fwhm_keV", r.beam_fwhm},
                            {"files", r.files},
                            {"notes", r.notes},
                            {"flux", ToJSON(r.flux)},
                            {"target", r.target_id},
                            {"livetime_override", overrides}});
    }
    j["runs"] = runs;
    json targets = json::array();
    for (auto &t : fTargets) targets.push_back(ToJSON(t));
    j["targets"] = targets;
    if (!fFluxCalibration.Empty() || !fFluxCalibration.segments.empty()) j["flux_calibration"] = ToJSON(fFluxCalibration);
    if (!fEfficiencyData.Empty()) j["efficiency_calibration"] = ToJSON(fEfficiencyData);

    json dets = json::array();
    for (auto &d : fDetectors)
    {
        json jd{{"name", d.name}, {"theta_deg", d.theta}, {"phi_deg", d.phi}, {"distance_cm", d.distance}, {"notes", d.notes}};
        if (!d.efficiency.Empty()) jd["efficiency"] = ToJSON(d.efficiency);
        if (d.livetime_ref_rate > 0.)
        {
            jd["livetime_reference_rate_per_s"]     = d.livetime_ref_rate;
            jd["livetime_reference_rate_err_per_s"] = d.livetime_ref_rate_err;
        }
        dets.push_back(jd);
    }
    j["detectors"] = dets;

    json levels = json::array();
    for (auto &l : fLevels)
    {
        json jl{{"id", l.id},
                {"nucleus", l.nucleus},
                {"energy_keV", l.energy},
                {"energy_err_keV", l.energy_err},
                {"energy_mode", l.energy_mode},
                {"energy_transition", l.energy_transition_id},
                {"jpi", l.jpi},
                {"tentative", l.tentative},
                {"notes", l.notes}};
        if (l.ensdf_energy >= 0.)
        {
            jl["ensdf_energy_keV"]     = l.ensdf_energy;
            jl["ensdf_energy_err_keV"] = l.ensdf_energy_err;
        }
        levels.push_back(jl);
    }
    j["levels"] = levels;

    json trs = json::array();
    for (auto &t : fTransitions)
    {
        json jt{{"id", t.id},
                {"from_level", t.from_level},
                {"to_level", t.to_level},
                {"energy_mode", t.energy_mode},
                {"energy_observation", t.energy_observation_id},
                {"multipolarity", t.multipolarity},
                {"notes", t.notes}};
        // computed values, written for readability only
        if (t.has_energy)
            jt["computed"] = json{{"transition_energy_keV", t.energy},
                                  {"transition_energy_err_keV", t.energy_err},
                                  {"n_observations", t.n_used},
                                  {"chi2r", t.chi2r}};
        trs.push_back(jt);
    }
    j["transitions"] = trs;

    json obs = json::array();
    for (auto &o : fObservations)
        obs.push_back(json{{"id", o.id},
                           {"transition", o.transition_id},
                           {"run", o.run_id},
                           {"detectors", o.detectors},
                           {"peak_index", o.peak_index},
                           {"peak", ToJSON(o.peak)},
                           {"fit", ToJSON(o.fit)},
                           {"histogram", o.hist_name},
                           {"file", o.file_path},
                           {"object_path", o.object_path},
                           {"date", o.date},
                           {"feeding_level", o.feeding_level_id},
                           {"peak_type", o.peak_type},
                           {"known_line", o.known_line_id},
                           {"excluded", o.excluded},
                           {"notes", o.notes}});
    j["observations"] = obs;

    json lines = json::array();
    for (auto &k : fKnownLines)
    {
        json jk{{"id", k.id},
                {"name", k.name},
                {"energy_keV", k.energy},
                {"energy_err_keV", k.energy_err},
                {"kind", k.kind},
                {"notes", k.notes},
                {"shown", k.shown}};
        if (!k.nucleus.empty()) // a format-1 target line not moved yet (MigrateTargetLines)
        {
            jk["nucleus"]        = k.nucleus;
            jk["beam_level_keV"] = k.beam_level;
        }
        lines.push_back(jk);
    }
    j["known_lines"] = lines;

    // write to a temporary file first: a crash while writing never corrupts the suite
    string file = GetJSONFileName();
    string tmp  = file + ".tmp";
    {
        ofstream out(tmp);
        if (!out)
        {
            error = "cannot write " + tmp;
            return false;
        }
        out << j.dump(2) << endl;
        if (!out)
        {
            error = "error while writing " + tmp;
            return false;
        }
    }
    if (rename(tmp.c_str(), file.c_str()) != 0)
    {
        error = "cannot replace " + file;
        return false;
    }
    return true;
}

// ====================================================================== look-ups

CXSuiteRun *CXAnalysisSuite::GetRun(int id)
{
    for (auto &r : fRuns)
        if (r.id == id) return &r;
    return nullptr;
}

CXSuiteTarget *CXAnalysisSuite::GetTarget(int id)
{
    for (auto &t : fTargets)
        if (t.id == id) return &t;
    return nullptr;
}

CXSuiteTarget *CXAnalysisSuite::GetTargetByName(const string &name)
{
    for (auto &t : fTargets)
        if (t.name == name) return &t;
    return nullptr;
}

CXSuiteRun *CXAnalysisSuite::GetRunFromFile(const string &file)
{
    if (file.empty()) return nullptr;
    for (auto &r : fRuns)
        for (auto &f : r.files)
            if (f == file) return &r;
    return nullptr;
}

CXSuiteRun *CXAnalysisSuite::GetRunFromBeamEnergy(double e_keV, double tolerance)
{
    CXSuiteRun *best = nullptr;
    for (auto &r : fRuns)
        if (fabs(r.beam_energy - e_keV) <= tolerance && (!best || fabs(r.beam_energy - e_keV) < fabs(best->beam_energy - e_keV)))
            best = &r;
    return best;
}

CXSuiteDetector *CXAnalysisSuite::GetDetector(const string &name)
{
    string up = ToUpper(name);
    for (auto &d : fDetectors)
        if (ToUpper(d.name) == up) return &d;
    return nullptr;
}

CXSuiteLevel *CXAnalysisSuite::GetLevel(int id)
{
    for (auto &l : fLevels)
        if (l.id == id) return &l;
    return nullptr;
}

CXSuiteTransition *CXAnalysisSuite::GetTransition(int id)
{
    for (auto &t : fTransitions)
        if (t.id == id) return &t;
    return nullptr;
}

CXSuiteObservation *CXAnalysisSuite::GetObservation(int id)
{
    for (auto &o : fObservations)
        if (o.id == id) return &o;
    return nullptr;
}

// ====================================================================== edition

CXSuiteRun &CXAnalysisSuite::AddRun(const string &name, double beam_energy)
{
    CXSuiteRun r;
    r.id          = fNextRunId++;
    r.name        = name;
    r.beam_energy = beam_energy;
    fRuns.push_back(r);
    sort(fRuns.begin(), fRuns.end(), [](const CXSuiteRun &a, const CXSuiteRun &b) { return a.beam_energy < b.beam_energy; });
    return *GetRun(r.id);
}

CXSuiteDetector &CXAnalysisSuite::AddDetector(const string &name, double theta, double phi)
{
    if (auto *d = GetDetector(name))
    {
        d->theta = theta;
        d->phi   = phi;
        return *d;
    }
    CXSuiteDetector d;
    d.name  = ToUpper(name);
    d.theta = theta;
    d.phi   = phi;
    fDetectors.push_back(d);
    sort(fDetectors.begin(), fDetectors.end(), [](const CXSuiteDetector &a, const CXSuiteDetector &b) { return a.name < b.name; });
    return *GetDetector(name);
}

CXSuiteLevel &CXAnalysisSuite::AddLevel(const string &nucleus, double energy, const string &jpi)
{
    CXSuiteLevel l;
    l.id      = fNextLevelId++;
    l.nucleus = nucleus;
    l.energy  = energy;
    l.jpi     = jpi;
    fLevels.push_back(l);
    return fLevels.back();
}

string CXAnalysisSuite::NormalizeNucleus(const string &name)
{
    string symbol;
    int A = 0;
    if (!CXTarget::ParseIsotope(name, symbol, A)) return "";
    return to_string(A) + symbol;
}

CXSuiteNucleus *CXAnalysisSuite::GetNucleus(const string &name)
{
    string up = ToUpper(name);
    for (auto &n : fNuclei)
        if (ToUpper(n.name) == up) return &n;
    return nullptr;
}

CXSuiteNucleus &CXAnalysisSuite::AddNucleus(const string &name_in, double mass, const string &gs_jpi)
{
    string name = NormalizeNucleus(name_in);
    if (name.empty()) name = name_in;
    if (auto *n = GetNucleus(name)) return *n;
    CXSuiteNucleus n;
    n.name = name;
    n.mass = mass;
    fNuclei.push_back(n);
    // its ground state is always there
    bool has_gs = false;
    for (auto &l : fLevels)
        if (ToUpper(l.nucleus) == ToUpper(name) && l.energy == 0.) has_gs = true;
    if (!has_gs) AddLevel(name, 0., gs_jpi).notes = "ground state";
    return *GetNucleus(name);
}

void CXAnalysisSuite::RemoveNucleus(const string &name)
{
    for (int lid : GetLevelsOfNucleus(name)) RemoveLevel(lid);
    string up = ToUpper(name);
    fNuclei.erase(remove_if(fNuclei.begin(), fNuclei.end(), [&up](const CXSuiteNucleus &n) { return ToUpper(n.name) == up; }),
                  fNuclei.end());
}

string CXAnalysisSuite::LevelNucleus(int level_id)
{
    auto *l = GetLevel(level_id);
    return l ? l->nucleus : string();
}

string CXAnalysisSuite::TransitionNucleus(int transition_id)
{
    auto *t = GetTransition(transition_id);
    return t ? LevelNucleus(t->from_level) : string();
}

vector<int> CXAnalysisSuite::GetLevelsOfNucleus(const string &nucleus)
{
    vector<int> v;
    string up = ToUpper(nucleus);
    for (auto &l : fLevels)
        if (nucleus.empty() || ToUpper(l.nucleus) == up) v.push_back(l.id);
    sort(v.begin(), v.end(), [this](int a, int b) { return GetLevel(a)->energy < GetLevel(b)->energy; });
    return v;
}

CXSuiteTransition &CXAnalysisSuite::AddTransition(int from, int to)
{
    CXSuiteTransition t;
    t.id         = fNextTransitionId++;
    t.from_level = from;
    t.to_level   = to;
    fTransitions.push_back(t);
    return fTransitions.back();
}

CXSuiteKnownLine *CXAnalysisSuite::GetKnownLine(int id)
{
    for (auto &k : fKnownLines)
        if (k.id == id) return &k;
    return nullptr;
}

CXSuiteKnownLine &CXAnalysisSuite::AddKnownLine(const string &name, double energy, double energy_err, const string &kind)
{
    CXSuiteKnownLine k;
    k.id         = fNextKnownLineId++;
    k.name       = name;
    k.energy     = energy;
    k.energy_err = energy_err;
    k.kind       = kind;
    fKnownLines.push_back(k);
    return fKnownLines.back();
}

int CXAnalysisSuite::AddCommonBackgroundLines()
{
    struct Line
    {
        const char *name;
        double e, de;
        const char *notes;
    };
    // natural room-background lines. Precise NNDC/ENSDF energies for the strongest lines; the others are
    // tabulated to 0.1 keV (error = rounding, 0.05 keV): edit them if a better value is needed.
    // This list is the complete set of lines seen in the background run: escape peaks of known lines are not
    // marked or suggested, so the 2614.5 single escape that was seen is a line of its own.
    static const Line common[] = {
        {"235U", 185.7, 0.05, "primordial"},       {"228Ac", 209.3, 0.05, "232Th chain"},
        {"212Pb", 238.6, 0.05, "232Th chain"},     {"214Pb", 242.0, 0.05, "238U chain"},
        {"228Ac", 270.5, 0.05, "232Th chain"},     {"208Tl", 277.4, 0.05, "232Th chain"},
        {"214Pb", 295.3, 0.05, "238U chain"},      {"235U", 300.3, 0.05, "primordial"},
        {"228Ac", 328.5, 0.05, "232Th chain"},     {"228Ac", 338.4, 0.05, "232Th chain"},
        {"214Pb", 352.1, 0.05, "238U chain"},      {"228Ac", 463.1, 0.05, "232Th chain"},
        {"annihilation", 510.999, 0., ""},         {"208Tl", 583.187, 0.002, "232Th chain"},
        {"214Bi", 609.312, 0.007, "238U chain"},   {"214Bi", 665.6, 0.05, "238U chain"},
        {"212Bi", 727.3, 0.05, "232Th chain"},     {"228Ac", 755.3, 0.05, "232Th chain"},
        {"unknown", 763.8, 0.05, ""},              {"214Bi", 768.4, 0.05, "238U chain"},
        {"unknown", 772.3, 0.05, ""},              {"228Ac", 782.1, 0.05, "232Th chain"},
        {"214Bi", 786.4, 0.05, ""},                {"228Ac", 795.0, 0.05, "232Th chain"},
        {"214Bi", 806.6, 0.05, "238U chain"},      {"228Ac", 830.4, 0.05, "232Th chain"},
        {"228Ac", 835.7, 0.05, "232Th chain"},     {"214Pb", 839.9, 0.05, "238U chain"},
        {"208Tl", 860.6, 0.05, "232Th chain"},     {"214Bi", 904.4, 0.05, "238U chain"},
        {"228Ac", 911.204, 0.004, "232Th chain"},  {"214Bi", 934.2, 0.05, "238U chain"},
        {"228Ac", 964.9, 0.05, "232Th chain"},     {"228Ac", 969.0, 0.05, "232Th chain"},
        {"234mPa", 1001.1, 0.05, "238U chain"},    {"214Bi", 1120.287, 0.010, "238U chain"},
        {"214Bi", 1155.1, 0.05, "238U chain"},     {"214Bi", 1208.1, 0.05, "238U chain"},
        {"214Bi", 1238.1, 0.05, "238U chain"},     {"214Bi", 1281.2, 0.05, "238U chain"},
        {"214Bi", 1377.7, 0.05, "238U chain"},     {"214Bi", 1385.3, 0.05, "238U chain"},
        {"214Bi", 1401.9, 0.05, "238U chain"},     {"214Bi", 1408.0, 0.05, "238U chain"},
        {"40K", 1460.820, 0.005, "primordial"},    {"unknown", 1486.1, 0.05, ""},
        {"228Ac", 1496.3, 0.05, "232Th chain"},    {"unknown", 1501.9, 0.05, ""},
        {"214Bi", 1509.6, 0.05, "238U chain"},     {"unknown", 1513.1, 0.05, ""},
        {"214Bi", 1539.1, 0.05, "238U chain"},     {"214Bi", 1544.2, 0.05, "238U chain"},
        {"unknown", 1580.5, 0.05, ""},             {"214Bi", 1583.8, 0.05, "238U chain"},
        {"228Ac", 1588.2, 0.05, "232Th chain"},    {"214Bi", 1594.8, 0.05, "238U chain"},
        {"214Bi", 1600.0, 0.05, "238U chain"},     {"212Bi", 1621.2, 0.05, "232Th chain"},
        {"228Ac", 1630.9, 0.05, "232Th chain"},    {"228Ac", 1638.3, 0.05, "232Th chain"},
        {"214Bi", 1661.8, 0.05, "238U chain"},     {"214Bi", 1684.0, 0.05, "238U chain"},
        {"214Bi", 1693.4, 0.05, "238U chain"},     {"214Bi", 1729.6, 0.05, "238U chain"},
        {"214Bi", 1764.494, 0.014, "238U chain"},  {"214Bi", 1839.5, 0.05, "238U chain"},
        {"214Bi", 1847.4, 0.05, "238U chain"},     {"228Ac", 1936.8, 0.05, "232Th chain"},
        {"208Tl SE", 2103.512, 0.010, "232Th chain, single escape of 2614.511"},
        {"214Bi", 2118.5, 0.05, "238U chain"},     {"214Bi", 2204.1, 0.05, "238U chain"},
        {"214Bi", 2293.5, 0.05, "238U chain"},     {"214Bi", 2447.7, 0.05, "238U chain"},
        {"208Tl", 2614.511, 0.010, "232Th chain"}, {"207Pb", 2662.5, 0.05, "235U"},
        {"unknown", 2707.0, 0.05, ""},             {"unknown", 3054.3, 0.05, ""},
        {"unknown", 3197.8, 0.05, ""}};
    int n = 0;
    for (auto &c : common)
    {
        bool known = false;
        for (auto &k : fKnownLines)
            if (fabs(k.energy - c.e) < 0.5) known = true;
        if (known) continue;
        AddKnownLine(c.name, c.e, c.de, "background").notes = c.notes;
        n++;
    }
    return n;
}

void CXAnalysisSuite::RemoveKnownLine(int id)
{
    for (auto &o : fObservations)
        if (o.known_line_id == id) o.known_line_id = -1;
    fKnownLines.erase(remove_if(fKnownLines.begin(), fKnownLines.end(), [id](const CXSuiteKnownLine &k) { return k.id == id; }),
                      fKnownLines.end());
}

bool CXAnalysisSuite::GetBeamWindow(double beam_energy, double beam_fwhm, double &lo, double &hi) const
{
    if (beam_energy <= 0.) return false;
    // +- 2 FWHM: weak lines of levels at the edges of the beam profile are still seen
    double w = 2. * (beam_fwhm > 0. ? beam_fwhm : fSettings.beam_fwhm_rel * beam_energy);
    lo       = beam_energy - w;
    hi       = beam_energy + w;
    return true;
}

bool CXAnalysisSuite::GetBeamWindow(int run_id, double &lo, double &hi)
{
    auto *r = GetRun(run_id);
    return r && GetBeamWindow(r->beam_energy, r->beam_fwhm, lo, hi);
}

// ---- beam profiles

double CXBeamProfile::Weight(double e) const
{
    if (!shape || !(peak > 0.)) return 0.;
    const TAxis *ax = shape->GetXaxis();
    if (e < ax->GetXmin() || e > ax->GetXmax()) return 0.;
    // linear between bin centres (the edge bins are flat to the edges)
    const int n = shape->GetNbinsX();
    int b       = ax->FindFixBin(e);
    double v;
    if (n < 2 || (b == 1 && e <= ax->GetBinCenter(1)) || (b == n && e >= ax->GetBinCenter(n)))
        v = shape->GetBinContent(b);
    else
    {
        int b0 = (e < ax->GetBinCenter(b)) ? b - 1 : b;
        double x0 = ax->GetBinCenter(b0), x1 = ax->GetBinCenter(b0 + 1);
        double y0 = shape->GetBinContent(b0), y1 = shape->GetBinContent(b0 + 1);
        v = y0 + (y1 - y0) * (e - x0) / (x1 - x0);
    }
    return std::clamp(v / peak, 0., 1.);
}

namespace
{
    //! peak and top of a profile's shape
    void FinishProfile(CXBeamProfile &p)
    {
        p.peak = 0.;
        p.top  = 0.;
        if (!p.shape) return;
        const int n = p.shape->GetNbinsX();
        for (int b = 1; b <= n; b++) p.peak = std::max(p.peak, p.shape->GetBinContent(b));
        for (int b = n; b >= 1; b--)
            if (p.peak > 0. && p.shape->GetBinContent(b) >= p.threshold * p.peak)
            {
                // where the weight crosses the threshold, between this bin's centre and the next one
                p.top = p.shape->GetXaxis()->GetBinCenter(b);
                for (double step = p.shape->GetXaxis()->GetBinWidth(b) / 20.; p.Weight(p.top + step) >= p.threshold;)
                    p.top += step;
                break;
            }
    }
} // namespace

CXBeamProfile CXAnalysisSuite::MakeBeamProfile(double beam_energy, double beam_fwhm) const
{
    CXBeamProfile p;
    p.threshold = fSettings.excitation_threshold;
    if (!(beam_energy > 0.)) return p;
    const double fwhm = beam_fwhm > 0. ? beam_fwhm : fSettings.beam_fwhm_rel * beam_energy;
    p.shape.reset(CXFlux::GaussianShape(beam_energy, fwhm, "cx_beam_profile"));
    if (!p.shape) return p;
    p.known  = true;
    p.source = Form("Gaussian, FWHM %.0f keV%s", fwhm, beam_fwhm > 0. ? "" : " (suite default)");
    FinishProfile(p);
    return p;
}

string CXAnalysisSuite::BeamProfileKey(const CXSuiteRun &r) const
{
    const CXRunFlux &f = r.flux;
    std::ostringstream s;
    s.precision(12);
    s << r.beam_energy << '|' << r.beam_fwhm << '|' << fSettings.beam_fwhm_rel << '|' << fSettings.excitation_threshold;
    if (f.HasShape())
        s << '|' << f.run_file << '|' << f.shape_file << '|' << f.shape_hist << '|' << f.shape_energy_unit << '|' << f.shape_use
          << '|' << f.shape_lo << '|' << f.shape_hi << '|' << f.fit_lo << '|' << f.fit_hi << '|' << f.shape_fit.ok << '|'
          << f.shape_fit.lo << '|' << f.shape_fit.hi << '|' << f.shape_fit.amplitude << '|' << f.shape_fit.centroid << '|'
          << f.shape_fit.sigma << '|' << f.shape_fit.tail << '|' << f.shape_fit.fitted_at;
    return s.str();
}

const CXBeamProfile &CXAnalysisSuite::GetBeamProfile(int run_id)
{
    static CXBeamProfile unknown;
    auto *r = GetRun(run_id);
    if (r == nullptr) return unknown;
    const string key = BeamProfileKey(*r);
    auto it          = fBeamProfiles.find(run_id);
    if (it != fBeamProfiles.end() && it->second.key == key) return it->second.profile;

    CXBeamProfile p;
    p.threshold = fSettings.excitation_threshold;
    const CXRunFlux &f = r->flux;
    if (r->beam_energy > 0. && f.HasShape())
    {
        // the shape the flux uses: the measured one in its range, or its fit
        unique_ptr<TH1> measured(CXFlux::ReadRunObject(f.run_file, CXFlux::kBeamShape));
        string error;
        if (!measured)
            p.warning = "cannot read " + f.run_file + ":" + CXFlux::kDirectory + "/" + CXFlux::kBeamShape;
        else if (TH1D *u = CXFlux::UsedShape(measured.get(), f, error))
        {
            u->SetName("cx_beam_profile");
            p.shape.reset(u);
            p.known  = true;
            p.source = f.UsesFit() ? "fit of the beam shape" : "measured beam shape";
            FinishProfile(p);
            if (!(p.peak > 0.))
            {
                p.warning = "the beam shape has no positive bin in its range";
                p.shape.reset();
                p.known = false;
            }
        } else
            p.warning = error;
    }
    if (!p.known)
    {
        string warning = p.warning;
        p              = MakeBeamProfile(r->beam_energy, r->beam_fwhm);
        p.warning      = warning;
    }
    auto &cached   = fBeamProfiles[run_id];
    cached.key     = key;
    cached.profile = p;
    return cached.profile;
}

double CXAnalysisSuite::ExcitationWeight(int level_id, const CXBeamProfile &profile)
{
    auto *l = GetLevel(level_id);
    if (l == nullptr || !(l->energy > 0.)) return 0.;
    // photon energy that excites the level at rest: E + E^2 / (2 M c^2) (the recoil takes the rest)
    const double M = NucleusMass(l->nucleus);
    const double e = l->energy + (M > 0. ? l->energy * l->energy / (2. * M) : 0.);
    return profile.Weight(e);
}

set<int> CXAnalysisSuite::PopulatedLevels(const CXBeamProfile &profile, const vector<string> &nuclei, set<int> *direct)
{
    set<int> populated;
    if (direct) direct->clear();
    auto in_nuclei = [&](int lid) {
        auto *l = GetLevel(lid);
        return l && find(nuclei.begin(), nuclei.end(), l->nucleus) != nuclei.end();
    };
    if (!profile.known)
    {
        for (auto &l : fLevels)
            if (in_nuclei(l.id)) populated.insert(l.id);
        return populated;
    }
    // downward links: the transitions, and the feeding level of a fit -> the initial level of its transition
    map<int, vector<int>> down;
    for (auto &t : fTransitions) down[t.from_level].push_back(t.to_level);
    for (auto &o : fObservations)
        if (o.feeding_level_id >= 0)
            if (auto *t = GetTransition(o.transition_id)) down[o.feeding_level_id].push_back(t->from_level);
    vector<int> todo;
    for (auto &l : fLevels)
        if (in_nuclei(l.id) && ExcitationWeight(l.id, profile) >= profile.threshold)
        {
            populated.insert(l.id);
            if (direct) direct->insert(l.id);
            todo.push_back(l.id);
        }
    while (!todo.empty())
    {
        int lid = todo.back();
        todo.pop_back();
        for (int next : down[lid])
            if (populated.insert(next).second) todo.push_back(next);
    }
    return populated;
}

bool CXAnalysisSuite::IsIdentified(int transition_id) const
{
    if (transition_id < 0) return false;
    for (auto &o : fObservations)
        if (o.transition_id == transition_id && o.peak_type == "full-energy") return true;
    return false;
}

vector<int> CXAnalysisSuite::GetObservationsOfKnownLine(int line_id) const
{
    vector<int> v;
    for (auto &o : fObservations)
        if (o.known_line_id == line_id && o.transition_id < 0) v.push_back(o.id);
    return v;
}

const vector<string> &CXAnalysisSuite::PeakTypes()
{
    static const vector<string> types = {"full-energy", "single-escape", "double-escape", "sum", "other"};
    return types;
}

double CXAnalysisSuite::EscapeEnergy(const string &peak_type)
{
    if (peak_type == "single-escape") return CXNRF::kElectronMass_keV;
    if (peak_type == "double-escape") return 2. * CXNRF::kElectronMass_keV;
    return 0.;
}

string CXAnalysisSuite::PeakTypeTag(const string &peak_type)
{
    if (peak_type == "single-escape") return "SE";
    if (peak_type == "double-escape") return "DE";
    if (peak_type == "sum" || peak_type == "other") return peak_type;
    return "";
}

bool CXAnalysisSuite::HasEnergyShift(const string &peak_type)
{
    return peak_type == "full-energy" || peak_type == "single-escape" || peak_type == "double-escape";
}

CXSuiteObservation &CXAnalysisSuite::AddObservation(const CXSuiteObservation &obs)
{
    CXSuiteObservation o = obs;
    o.id                 = fNextObservationId++;
    if (o.date.empty()) o.date = Now();
    fObservations.push_back(o);
    return fObservations.back();
}

void CXAnalysisSuite::RemoveObservation(int id)
{
    for (auto &t : fTransitions)
        if (t.energy_mode == "observation" && t.energy_observation_id == id)
        {
            t.energy_mode           = "average";
            t.energy_observation_id = -1;
        }
    fObservations.erase(remove_if(fObservations.begin(), fObservations.end(), [id](const CXSuiteObservation &o) { return o.id == id; }),
                        fObservations.end());
    DeleteSnapshot(id);
}

void CXAnalysisSuite::RemoveRun(int id)
{
    vector<int> obs;
    for (auto &o : fObservations)
        if (o.run_id == id) obs.push_back(o.id);
    for (int o : obs) RemoveObservation(o);
    fRuns.erase(remove_if(fRuns.begin(), fRuns.end(), [id](const CXSuiteRun &r) { return r.id == id; }), fRuns.end());
}

CXSuiteTarget &CXAnalysisSuite::AddTarget(const CXSuiteTarget &target)
{
    CXSuiteTarget t = target;
    t.id            = fNextTargetId++;
    fTargets.push_back(t);
    return fTargets.back();
}

void CXAnalysisSuite::RemoveTarget(int id)
{
    for (auto &r : fRuns)
        if (r.target_id == id) r.target_id = -1;
    fTargets.erase(remove_if(fTargets.begin(), fTargets.end(), [id](const CXSuiteTarget &t) { return t.id == id; }), fTargets.end());
}

vector<int> CXAnalysisSuite::GetRunsOfTarget(int target_id) const
{
    vector<int> v;
    for (auto &r : fRuns)
        if (r.target_id == target_id) v.push_back(r.id);
    return v;
}

namespace
{
    //! natural isotopes of an element from TkN, cached once found (the database may still be loading at first)
    const vector<CXIsotopeData> *NaturalIsotopes(const string &symbol)
    {
        static map<string, vector<CXIsotopeData>> cache;
        auto it = cache.find(symbol);
        if (it != cache.end()) return &it->second;
        vector<CXIsotopeData> iso;
        string error;
        if (!CXTarget::TkNIsotopes(symbol, iso, error) || iso.empty()) return nullptr;
        return &(cache[symbol] = iso);
    }
} // namespace

double CXAnalysisSuite::TargetIsotopePercent(const CXSuiteTarget &target, const string &nucleus)
{
    string symbol;
    int A = 0;
    if (!CXTarget::ParseIsotope(nucleus, symbol, A)) return 0.;
    for (auto &el : target.elements)
    {
        if (CXTarget::NormalizeSymbol(el.symbol) != symbol) continue;
        if (!el.isotopes.empty())
        {
            for (auto &i : el.isotopes)
                if (i.A == A) return i.percent;
            return 0.;
        }
        // natural composition
        auto *nat = NaturalIsotopes(symbol);
        if (nat == nullptr) return -1.;
        for (auto &i : *nat)
            if (i.A == A) return i.abundance;
        return 0.;
    }
    return 0.;
}

vector<pair<string, double>> CXAnalysisSuite::TargetIsotopes(const CXSuiteTarget &target, double min_percent)
{
    vector<pair<string, double>> v;
    for (auto &el : target.elements)
    {
        string symbol = CXTarget::NormalizeSymbol(el.symbol);
        if (!el.isotopes.empty())
        {
            for (auto &i : el.isotopes)
                if (i.percent >= min_percent) v.emplace_back(to_string(i.A) + symbol, i.percent);
        } else if (auto *nat = NaturalIsotopes(symbol))
            for (auto &i : *nat)
                if (i.abundance >= min_percent) v.emplace_back(to_string(i.A) + symbol, i.abundance);
    }
    return v;
}

bool CXAnalysisSuite::RunHoldsNucleus(int run_id, const string &nucleus)
{
    auto *r = GetRun(run_id);
    if (r == nullptr || nucleus.empty()) return true;
    auto *t = GetTarget(r->target_id);
    if (t == nullptr || t->elements.empty()) return true;
    double p = TargetIsotopePercent(*t, nucleus);
    return p != 0.; // < 0: natural element, abundances unknown: kept
}

vector<string> CXAnalysisSuite::NucleiInRun(int run_id)
{
    vector<string> v;
    for (auto &n : fNuclei)
        if (RunHoldsNucleus(run_id, n.name)) v.push_back(n.name);
    return v;
}

void CXAnalysisSuite::RemoveDetector(const string &name)
{
    string up = ToUpper(name);
    fDetectors.erase(remove_if(fDetectors.begin(), fDetectors.end(), [&up](const CXSuiteDetector &d) { return ToUpper(d.name) == up; }),
                     fDetectors.end());
    for (auto &r : fRuns)
        for (auto it = r.livetime_override.begin(); it != r.livetime_override.end();)
            it = ToUpper(it->first) == up ? r.livetime_override.erase(it) : next(it);
}

// ------------------------------------------------------------------ live time

vector<int> CXAnalysisSuite::GetLivetimeFits(int run_id, const string &detector) const
{
    vector<int> ids;
    const string up = ToUpper(detector);
    for (auto &o : fObservations)
    {
        if (o.run_id != run_id || o.excluded || o.peak_type != "full-energy" || o.detectors.size() != 1 || ToUpper(o.detectors[0]) != up)
            continue;
        auto k = find_if(fKnownLines.begin(), fKnownLines.end(), [&o](const CXSuiteKnownLine &l) { return l.id == o.known_line_id; });
        if (k == fKnownLines.end() || fabs(k->energy - fSettings.livetime_line) > 1.) continue;
        ids.push_back(o.id);
    }
    sort(ids.begin(), ids.end());
    return ids;
}

CXDetectorLivetime CXAnalysisSuite::GetLivetime(int run_id, const string &detector) const
{
    CXDetectorLivetime lt;
    lt.detector  = detector;
    const string up = ToUpper(detector);
    auto run = find_if(fRuns.begin(), fRuns.end(), [run_id](const CXSuiteRun &r) { return r.id == run_id; });
    auto det = find_if(fDetectors.begin(), fDetectors.end(), [&up](const CXSuiteDetector &d) { return ToUpper(d.name) == up; });
    if (run == fRuns.end()) return lt;
    if (det != fDetectors.end()) lt.ref_rate = det->livetime_ref_rate, lt.ref_rate_err = det->livetime_ref_rate_err;
    lt.run_time = run->flux.run_time;

    // ---- from the fit of the reference line: (area / run time) / reference rate
    auto fits    = GetLivetimeFits(run_id, detector);
    lt.n_fits    = fits.size();
    const string line = Form("%.1f keV", fSettings.livetime_line);
    if (fits.empty())
        lt.missing = "no fit of the " + line + " background line in this run and detector";
    else
    {
        auto o = find_if(fObservations.begin(), fObservations.end(), [&fits](const CXSuiteObservation &x) { return x.id == fits.back(); });
        lt.observation_id = o->id;
        lt.area           = o->peak.area;
        lt.area_err       = o->peak.area_err;
        if (fits.size() > 1) lt.warning = Form("%zu fits of the %s line: the latest (#%d) is used", fits.size(), line.c_str(), o->id);
        if (!(lt.area > 0.))
            lt.missing = "the fitted area is not positive";
        else if (!(lt.run_time > 0.))
            lt.missing = "no run time (set it in the run's Beam flux...)";
        else
        {
            lt.rate     = lt.area / lt.run_time;
            lt.rate_err = lt.area_err / lt.run_time;
            if (!(lt.ref_rate > 0.))
                lt.missing = "no reference rate for this detector (Edit detector...)";
            else
            {
                lt.computed  = true;
                lt.value     = lt.rate / lt.ref_rate;
                lt.value_err = lt.value * hypot(lt.area_err / lt.area, lt.ref_rate_err / lt.ref_rate);
                if (lt.value > 1.)
                {
                    if (!lt.warning.empty()) lt.warning += "; ";
                    lt.warning += Form("above 1 by %.1f sigma: check the reference rate", (lt.value - 1.) / max(lt.value_err, 1e-12));
                }
            }
        }
    }
    // ---- entered by hand
    for (auto &[d, v] : run->livetime_override)
        if (ToUpper(d) == up)
        {
            lt.overridden = true;
            lt.used       = v.first;
            lt.used_err   = v.second;
            lt.source     = "manual";
        }
    if (!lt.overridden && lt.computed)
    {
        lt.used     = lt.value;
        lt.used_err = lt.value_err;
        lt.source   = "reference line";
    }
    return lt;
}

vector<CXDetectorLivetime> CXAnalysisSuite::GetLivetimes(int run_id) const
{
    vector<CXDetectorLivetime> all;
    for (auto &d : fDetectors) all.push_back(GetLivetime(run_id, d.name));
    return all;
}

void CXAnalysisSuite::RemoveTransition(int id)
{
    for (auto &o : fObservations)
        if (o.transition_id == id) o.transition_id = -1;
    for (auto &l : fLevels)
        if (l.energy_mode == "transition" && l.energy_transition_id == id)
        {
            l.energy_mode          = "manual";
            l.energy_transition_id = -1;
        }
    fTransitions.erase(remove_if(fTransitions.begin(), fTransitions.end(), [id](const CXSuiteTransition &t) { return t.id == id; }),
                       fTransitions.end());
}

void CXAnalysisSuite::RemoveLevel(int id)
{
    vector<int> trs;
    for (auto &t : fTransitions)
        if (t.from_level == id || t.to_level == id) trs.push_back(t.id);
    for (int t : trs) RemoveTransition(t);
    for (auto &o : fObservations)
        if (o.feeding_level_id == id) o.feeding_level_id = -1;
    fLevels.erase(remove_if(fLevels.begin(), fLevels.end(), [id](const CXSuiteLevel &l) { return l.id == id; }), fLevels.end());
}

vector<int> CXAnalysisSuite::GetObservationsOfTransition(int transition_id) const
{
    vector<int> v;
    if (transition_id < 0) return v;
    for (auto &o : fObservations)
        if (o.transition_id == transition_id) v.push_back(o.id);
    return v;
}

vector<int> CXAnalysisSuite::GetTransitionsFromLevel(int level_id) const
{
    vector<int> v;
    for (auto &t : fTransitions)
        if (t.from_level == level_id) v.push_back(t.id);
    return v;
}

vector<int> CXAnalysisSuite::GetTransitionsToLevel(int level_id) const
{
    vector<int> v;
    for (auto &t : fTransitions)
        if (t.to_level == level_id) v.push_back(t.id);
    return v;
}

vector<int> CXAnalysisSuite::FindDuplicates(int transition_id, int run_id, const vector<string> &dets, const string &peak_type,
                                             int known_line_id) const
{
    vector<int> v;
    if (transition_id < 0 && known_line_id < 0) return v;
    string group = GroupName(dets);
    for (auto &o : fObservations)
    {
        bool same_target = (transition_id >= 0) ? (o.transition_id == transition_id)
                                                : (o.transition_id < 0 && o.known_line_id == known_line_id);
        if (same_target && o.peak_type == peak_type && o.run_id == run_id && GroupName(o.detectors) == group) v.push_back(o.id);
    }
    return v;
}

// ====================================================================== naming rules

vector<string> CXAnalysisSuite::ParseDetectors(const string &hist_name) const
{
    vector<string> dets;
    try
    {
        string field = hist_name;
        regex  rfield(fSettings.detector_field_regex);
        smatch m;
        if (regex_search(hist_name, m, rfield) && m.size() > 1) field = m[1].str();

        regex token(fSettings.detector_token_regex);
        for (sregex_iterator it(field.begin(), field.end(), token), end; it != end; ++it) dets.push_back(ToUpper(it->str()));
    } catch (const regex_error &)
    {
        dets.clear();
    }
    return dets;
}

bool CXAnalysisSuite::ParseBeamEnergy(const string &file_name, double &e_keV) const
{
    try
    {
        string base = gSystem->BaseName(file_name.c_str());
        regex  r(fSettings.beam_energy_regex, regex::icase);
        smatch m;
        if (regex_search(base, m, r) && m.size() > 1)
        {
            e_keV = stod(m[1].str()) * fSettings.beam_energy_unit;
            return true;
        }
    } catch (const exception &)
    {
    }
    return false;
}

string CXAnalysisSuite::GroupName(const vector<string> &dets)
{
    string s;
    for (size_t i = 0; i < dets.size(); i++)
    {
        if (i) s += "+";
        s += ToUpper(dets[i]);
    }
    return s;
}

vector<string> CXAnalysisSuite::SplitGroupName(const string &group)
{
    vector<string> v;
    stringstream ss(group);
    string tok;
    while (getline(ss, tok, '+'))
    {
        tok.erase(remove_if(tok.begin(), tok.end(), [](unsigned char c) { return isspace(c); }), tok.end());
        if (!tok.empty()) v.push_back(ToUpper(tok));
    }
    return v;
}

vector<string> CXAnalysisSuite::GetDetectorGroups() const
{
    set<string> groups;
    for (auto &o : fObservations) groups.insert(GroupName(o.detectors));
    return vector<string>(groups.begin(), groups.end());
}

// ====================================================================== physics

double CXAnalysisSuite::GetCosTheta(const vector<string> &dets, bool *ok)
{
    if (ok) *ok = !dets.empty();
    if (dets.empty()) return 0.;
    double sum = 0.;
    for (auto &n : dets)
    {
        auto *d = GetDetector(n);
        if (d == nullptr)
        {
            if (ok) *ok = false;
            continue;
        }
        sum += cos(d->theta * TMath::DegToRad());
    }
    return sum / dets.size();
}

bool CXAnalysisSuite::GetObservationLevelEnergy(const CXSuiteObservation &obs, double &e, double &err)
{
    auto *tr = GetTransition(obs.transition_id);
    if (tr == nullptr) return false;
    auto *lf = GetLevel(tr->to_level);
    if (lf == nullptr) return false;

    if (!HasEnergyShift(obs.peak_type)) return false; // sum or other peaks do not measure the gamma energy
    double Eg = obs.peak.centroid + EscapeEnergy(obs.peak_type);
    err       = obs.peak.centroid_err;

    const double M = NucleusMass(lf->nucleus);
    if (!fSettings.apply_recoil || M <= 0.)
    {
        e = lf->energy + Eg;
        return true;
    }

    bool   ok   = false;
    double cost = GetCosTheta(obs.detectors, &ok);
    if (!ok) return false;

    double Ex = -1.; // excited by the beam: the decaying level itself
    if (obs.feeding_level_id >= 0 && obs.feeding_level_id != tr->from_level)
        if (auto *lx = GetLevel(obs.feeding_level_id)) Ex = lx->energy;

    e = CXNRF::InitialLevelEnergy(Eg, lf->energy, cost, M, Ex);
    return true;
}

bool CXAnalysisSuite::GetExpectedGammaEnergy(const CXSuiteTransition &tr, const vector<string> &dets, double &eg)
{
    auto *li = GetLevel(tr.from_level);
    auto *lf = GetLevel(tr.to_level);
    if (li == nullptr || lf == nullptr) return false;
    double Ei = tr.has_energy ? tr.level_energy : li->energy;
    eg        = ExpectedGammaEnergy(li->nucleus, Ei, lf->energy, dets);
    return true;
}

double CXAnalysisSuite::ExpectedGammaEnergy(const string &nucleus, double ei, double ef, const vector<string> &dets)
{
    const double M = NucleusMass(nucleus);
    if (!fSettings.apply_recoil || M <= 0.) return ei - ef;
    bool   ok   = false;
    double cost = GetCosTheta(dets, &ok);
    if (!ok) cost = 0.;
    return CXNRF::GammaEnergy(ei, ef, cost, M);
}

double CXAnalysisSuite::NucleusMass(const string &nucleus)
{
    if (auto *n = GetNucleus(nucleus); n && n->mass > 0.) return n->mass;
    auto it = fMassCache.find(nucleus);
    if (it != fMassCache.end()) return it->second;
    bool from_db = false;
    double m     = NuclearMassFromSymbol(nucleus, from_db); // A u when the database has no mass: shift off by ~1e-4
    if (from_db) fMassCache[nucleus] = m;                  // retried later when the database was still loading
    return m;
}

namespace
{
    //! possible spins (x2, integers) and parity (+1, -1, 0: unknown) of a J^pi string: "1-", "(1,2)+", "3/2-", "1(-)"
    void ParseJpi(const string &jpi, vector<int> &twoj, int &parity)
    {
        twoj.clear();
        for (size_t i = 0; i < jpi.size();)
        {
            if (!isdigit((unsigned char)jpi[i]))
            {
                i++;
                continue;
            }
            size_t j = i;
            while (j < jpi.size() && isdigit((unsigned char)jpi[j])) j++;
            int n = stoi(jpi.substr(i, j - i));
            if (j + 1 < jpi.size() && jpi[j] == '/' && jpi[j + 1] == '2')
            {
                twoj.push_back(n);
                j += 2;
            } else
                twoj.push_back(2 * n);
            i = j;
        }
        bool plus = jpi.find('+') != string::npos, minus = jpi.find('-') != string::npos;
        parity    = (plus == minus) ? 0 : (plus ? 1 : -1);
    }
} // namespace

bool CXAnalysisSuite::DecayAllowed(const string &jpi_i, const string &jpi_f)
{
    vector<int> ji, jf;
    int pi = 0, pf = 0;
    ParseJpi(jpi_i, ji, pi);
    ParseJpi(jpi_f, jf, pf);
    if (ji.empty() || jf.empty()) return true;
    bool same_parity_possible = (pi == 0 || pf == 0 || pi == pf);
    for (int a : ji)
        for (int b : jf)
        {
            int dj = abs(a - b); // x2
            if (dj <= 2 && !(a == 0 && b == 0)) return true;   // dipole
            if (dj == 4 && same_parity_possible) return true;  // E2
        }
    return false;
}

bool CXAnalysisSuite::GetExpectedPeakEnergy(const CXSuiteTransition &tr, const vector<string> &dets, const string &peak_type, double &e)
{
    if (!GetExpectedGammaEnergy(tr, dets, e)) return false;
    e -= EscapeEnergy(peak_type);
    return true;
}

void CXAnalysisSuite::Recompute()
{
    // Level energies may depend on each other (a level fed by a cascade, a final level deduced from another transition):
    // iterate until stable. Every step uses the latest values, cycles simply converge or stop after the max iterations.
    for (int iter = 0; iter < 20; iter++)
    {
        double max_change = 0.;

        for (auto &tr : fTransitions)
        {
            tr.has_energy = false;
            tr.n_used     = 0;
            tr.chi2r      = 0.;
            auto *lf      = GetLevel(tr.to_level);
            if (lf == nullptr) continue;

            vector<pair<double, double>> values; // (Ei, err)
            for (auto &o : fObservations)
            {
                if (o.transition_id != tr.id) continue;
                if (tr.energy_mode == "observation")
                {
                    if (o.id != tr.energy_observation_id) continue;
                } else if (o.excluded || o.peak_type != "full-energy") // the mean uses the full-energy peaks only
                    continue;
                double e, err;
                if (GetObservationLevelEnergy(o, e, err)) values.emplace_back(e, err);
            }
            if (values.empty()) continue;

            double sw = 0., swx = 0., sum = 0.;
            bool   all_weighted = true;
            for (auto &v : values)
            {
                if (v.second <= 0.) all_weighted = false;
                sum += v.first;
            }
            double mean, err;
            if (all_weighted)
            {
                for (auto &v : values)
                {
                    double w = 1. / (v.second * v.second);
                    sw += w;
                    swx += w * v.first;
                }
                mean = swx / sw;
                err  = 1. / sqrt(sw);
                if (values.size() > 1)
                {
                    double chi2 = 0.;
                    for (auto &v : values) chi2 += pow((v.first - mean) / v.second, 2);
                    tr.chi2r = chi2 / (values.size() - 1);
                }
            } else
            {
                mean = sum / values.size();
                err  = 0.;
            }

            tr.level_energy     = mean;
            tr.level_energy_err = err;
            tr.energy           = mean - lf->energy;
            tr.energy_err       = err;
            tr.n_used           = values.size();
            tr.has_energy       = true;
        }

        for (auto &l : fLevels)
        {
            if (l.energy_mode != "transition") continue;
            auto *tr = GetTransition(l.energy_transition_id);
            if (tr == nullptr || tr->from_level != l.id || !tr->has_energy) continue;
            auto  *lf  = GetLevel(tr->to_level);
            double err = sqrt(tr->level_energy_err * tr->level_energy_err + (lf ? lf->energy_err * lf->energy_err : 0.));
            max_change = max(max_change, fabs(l.energy - tr->level_energy));
            l.energy     = tr->level_energy;
            l.energy_err = err;
        }

        if (max_change < 1e-7) break;
    }
}

// ====================================================================== format 1 -> 2

bool CXAnalysisSuite::HasTargetLines() const
{
    for (auto &k : fKnownLines)
        if (!k.nucleus.empty()) return true;
    return false;
}

void CXAnalysisSuite::MigrateTargetLines(const function<vector<CXENSDFLevel>(const string &)> &ensdf, vector<string> &report)
{
    struct Moved
    {
        int transition_id;
        double beam_level;
        vector<int> observations;
    };
    vector<Moved> moved;
    set<int> created_levels;

    // the suite level of an ENSDF level (the ground state: the level at 0), created when missing
    auto level_of = [&](const string &nuc, const CXENSDFLevel &e) {
        for (auto &l : fLevels)
        {
            if (ToUpper(l.nucleus) != ToUpper(nuc)) continue;
            if ((e.energy == 0. && l.energy == 0.) || (l.ensdf_energy >= 0. && fabs(l.ensdf_energy - e.energy) < 1e-3))
            {
                if (l.jpi.empty()) l.jpi = e.jpi;
                if (l.ensdf_energy < 0.)
                {
                    l.ensdf_energy     = e.energy;
                    l.ensdf_energy_err = e.energy_err;
                }
                return l.id;
            }
        }
        auto &l            = AddLevel(nuc, e.energy, e.jpi);
        l.energy_err       = e.energy_err;
        l.tentative        = e.uncertain;
        l.ensdf_energy     = e.energy;
        l.ensdf_energy_err = e.energy_err;
        created_levels.insert(l.id);
        return l.id;
    };

    vector<int> line_ids;
    for (auto &k : fKnownLines)
        if (!k.nucleus.empty()) line_ids.push_back(k.id);
    for (int kid : line_ids)
    {
        CXSuiteKnownLine k = *GetKnownLine(kid);
        string nuc         = NormalizeNucleus(k.nucleus);
        if (nuc.empty()) nuc = k.nucleus;
        const double M      = NucleusMass(nuc);
        vector<CXENSDFLevel> levels = ensdf(nuc);
        if (levels.empty())
        {
            // the database may not be loaded yet: keep the line as it is, it is moved at a later opening
            report.push_back(Form("line %s (%.2f keV): no ENSDF level of %s available now: left as it is", k.name.c_str(), k.energy,
                                  nuc.c_str()));
            continue;
        }

        // the pair of levels whose gamma, emitted at rest, is closest to the line
        int bi = -1, bf = -1;
        double best = 1e30;
        for (size_t i = 0; i < levels.size(); i++)
            for (size_t f = 0; f < levels.size(); f++)
            {
                double ei = levels[i].energy, ef = levels[f].energy;
                if (ef >= ei) continue;
                double rest = (M > 0.) ? (ei - ef) * (2. * M + ei + ef) / (2. * (M + ei)) : ei - ef;
                double tol  = max(1., 3. * sqrt(k.energy_err * k.energy_err + levels[i].energy_err * levels[i].energy_err +
                                                levels[f].energy_err * levels[f].energy_err));
                double d = fabs(rest - k.energy);
                if (d <= tol && d < best) best = d, bi = i, bf = f;
            }
        auto *line = GetKnownLine(kid);
        if (bi < 0)
        {
            report.push_back(Form("line %s (%.2f keV, %s): no pair of ENSDF levels of %s matches it: kept as a background line",
                                  k.name.c_str(), k.energy, nuc.c_str(), nuc.c_str()));
            line->nucleus.clear();
            line->beam_level = -1.;
            continue;
        }
        string gs_jpi;
        for (auto &e : levels)
            if (e.energy == 0.) gs_jpi = e.jpi;
        AddNucleus(nuc, M, gs_jpi);
        int from = level_of(nuc, levels[bi]);
        int to   = level_of(nuc, levels[bf]);
        int tid  = -1;
        for (auto &t : fTransitions)
            if (t.from_level == from && t.to_level == to) tid = t.id;
        if (tid < 0) tid = AddTransition(from, to).id;
        if (!k.notes.empty() && GetTransition(tid)->notes.empty()) GetTransition(tid)->notes = k.notes;

        Moved m{tid, k.beam_level, {}};
        for (auto &o : fObservations)
            if (o.transition_id < 0 && o.known_line_id == kid)
            {
                o.transition_id = tid;
                o.known_line_id = -1;
                m.observations.push_back(o.id);
            }
        moved.push_back(m);
        fKnownLines.erase(remove_if(fKnownLines.begin(), fKnownLines.end(), [kid](const CXSuiteKnownLine &x) { return x.id == kid; }),
                          fKnownLines.end());
        report.push_back(Form("line %s (%.2f keV) -> %s transition %s (ENSDF %+.2f keV), %zu fit(s) moved", k.name.c_str(), k.energy,
                              nuc.c_str(), TransitionLabel(tid).c_str(), best, m.observations.size()));
    }

    // a level made here takes its energy from its transition (to the ground state when it has one)
    for (int lid : created_levels)
    {
        auto *l = GetLevel(lid);
        if (l == nullptr || l->energy == 0.) continue;
        int chosen = -1;
        for (int tid : GetTransitionsFromLevel(lid))
            if (chosen < 0 || GetLevel(GetTransition(tid)->to_level)->energy == 0.) chosen = tid;
        if (chosen < 0) continue;
        l->energy_mode          = "transition";
        l->energy_transition_id = chosen;
    }

    // feeding: the fits of a decay from a level outside the beam window were fed by the beam-excited level
    for (auto &m : moved)
    {
        auto *t = GetTransition(m.transition_id);
        if (t == nullptr) continue;
        auto *li   = GetLevel(t->from_level);
        string nuc = li->nucleus;
        for (int oid : m.observations)
        {
            auto *o = GetObservation(oid);
            if (o == nullptr || o->feeding_level_id >= 0) continue;
            int feed = -1;
            if (m.beam_level >= 0.)
            {
                for (int lid : GetLevelsOfNucleus(nuc))
                    if (fabs(GetLevel(lid)->energy - m.beam_level) < 1.) feed = lid;
            } else
            {
                double lo = 0., hi = 0.;
                if (!GetBeamWindow(o->run_id, lo, hi) || (li->energy >= lo && li->energy <= hi)) continue;
                vector<int> excited;
                for (int lid : GetLevelsOfNucleus(nuc))
                    if (GetLevel(lid)->energy >= lo && GetLevel(lid)->energy <= hi) excited.push_back(lid);
                if (excited.size() == 1) feed = excited.front();
            }
            if (feed >= 0 && feed != t->from_level)
            {
                o->feeding_level_id = feed;
                report.push_back(Form("  fit #%d: beam-excited level %s", oid, LevelLabel(feed, true).c_str()));
            }
        }
    }
    Recompute();
}

// ====================================================================== labels

string CXAnalysisSuite::LevelLabel(int level_id, bool with_nucleus)
{
    auto *l = GetLevel(level_id);
    if (l == nullptr) return "?";
    ostringstream s;
    if (with_nucleus && !l->nucleus.empty()) s << l->nucleus << " ";
    s.setf(ios::fixed);
    s.precision(l->energy == 0. ? 0 : 2);
    s << l->energy;
    if (!l->jpi.empty()) s << " (" << l->jpi << ")";
    return s.str();
}

string CXAnalysisSuite::TransitionLabel(int transition_id)
{
    auto *t = GetTransition(transition_id);
    if (t == nullptr) return "?";
    return LevelLabel(t->from_level, true) + " -> " + LevelLabel(t->to_level);
}

string CXAnalysisSuite::KnownLineLabel(int line_id)
{
    auto *k = GetKnownLine(line_id);
    if (k == nullptr) return "?";
    ostringstream s;
    s.setf(ios::fixed);
    s.precision(2);
    s << k->name << " " << k->energy;
    return s.str();
}

string CXAnalysisSuite::ObservationTargetLabel(int obs_id)
{
    auto *o = GetObservation(obs_id);
    if (o == nullptr) return "?";
    string tag = PeakTypeTag(o->peak_type);
    string target;
    if (GetTransition(o->transition_id))
        target = TransitionLabel(o->transition_id);
    else if (GetKnownLine(o->known_line_id))
        target = "line " + KnownLineLabel(o->known_line_id);
    else
        target = "unassigned";
    return tag.empty() ? target : tag + " of " + target;
}

string CXAnalysisSuite::RunLabel(int run_id)
{
    auto *r = GetRun(run_id);
    if (r == nullptr) return "?";
    return r->name;
}

// ====================================================================== beam flux

string CXAnalysisSuite::GetRunFluxFile(const CXSuiteRun &run, const string &preferred) const
{
    if (!preferred.empty())
        for (auto &f : run.files)
            if (f == preferred) return f;
    if (!run.flux.run_file.empty()) return run.flux.run_file;
    return run.files.empty() ? string() : run.files.front();
}

bool CXAnalysisSuite::ComputeRunFlux(int run_id, string &error)
{
    auto *r = GetRun(run_id);
    if (r == nullptr)
    {
        error = "unknown run";
        return false;
    }
    if (r->flux.run_file.empty()) r->flux.run_file = GetRunFluxFile(*r);
    if (!CXFlux::Compute(r->flux, fFluxCalibration, r->beam_energy, r->beam_fwhm, fSettings.flux_fwhm_tolerance, error,
                         fSettings.beam_fwhm_rel * r->beam_energy))
        return false;
    r->flux.computed_at = Now();
    return true;
}

bool CXAnalysisSuite::FillRunTime(int run_id, string *note)
{
    auto *r = GetRun(run_id);
    if (r == nullptr || r->flux.run_time > 0.) return false;
    string file = GetRunFluxFile(*r);
    if (file.empty() || gSystem->AccessPathName(file.c_str())) return false;
    double t = 0.;
    string n, error;
    if (!CXFlux::ReadRunTime(file, t, n, error) || !(t > 0.)) return false;
    r->flux.run_time  = t;
    r->flux.time_mode = "run_info";
    r->flux.time_file = file;
    if (note) *note = n;
    return true;
}

int CXAnalysisSuite::FillRunTimes()
{
    int n = 0;
    for (auto &r : fRuns)
        if (FillRunTime(r.id)) n++;
    return n;
}

// ====================================================================== snapshots

bool CXAnalysisSuite::WriteSnapshot(int obs_id, TH1 *hist, TGraph *total, TGraph *background, TGraph *peak) const
{
    TDirectory *sav = gDirectory;
    TFile f(GetROOTFileName().c_str(), "UPDATE");
    if (f.IsZombie())
    {
        gDirectory = sav;
        return false;
    }
    if (hist) hist->Write(Form("obs%d_hist", obs_id), TObject::kOverwrite);
    if (total) total->Write(Form("obs%d_fit", obs_id), TObject::kOverwrite);
    if (background) background->Write(Form("obs%d_bkg", obs_id), TObject::kOverwrite);
    if (peak) peak->Write(Form("obs%d_peak", obs_id), TObject::kOverwrite);
    f.Close();
    gDirectory = sav;
    return true;
}

bool CXAnalysisSuite::ReadSnapshot(int obs_id, TH1 *&hist, TGraph *&total, TGraph *&background, TGraph *&peak) const
{
    hist       = nullptr;
    total      = nullptr;
    background = nullptr;
    peak       = nullptr;
    if (gSystem->AccessPathName(GetROOTFileName().c_str())) return false;
    TDirectory *sav = gDirectory;
    TFile f(GetROOTFileName().c_str(), "READ");
    if (f.IsZombie())
    {
        gDirectory = sav;
        return false;
    }
    if (auto *h = dynamic_cast<TH1 *>(f.Get(Form("obs%d_hist", obs_id))))
    {
        hist = h;
        hist->SetDirectory(nullptr);
    }
    total      = dynamic_cast<TGraph *>(f.Get(Form("obs%d_fit", obs_id)));
    background = dynamic_cast<TGraph *>(f.Get(Form("obs%d_bkg", obs_id)));
    peak       = dynamic_cast<TGraph *>(f.Get(Form("obs%d_peak", obs_id)));
    f.Close();
    gDirectory = sav;
    return hist != nullptr;
}

void CXAnalysisSuite::DeleteSnapshot(int obs_id) const
{
    if (gSystem->AccessPathName(GetROOTFileName().c_str())) return;
    TDirectory *sav = gDirectory;
    TFile f(GetROOTFileName().c_str(), "UPDATE");
    if (!f.IsZombie())
    {
        for (auto suffix : {"hist", "fit", "bkg", "peak"}) f.Delete(Form("obs%d_%s;*", obs_id, suffix));
        f.Close();
    }
    gDirectory = sav;
}
