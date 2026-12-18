/********************************************************************************
 *   Full-energy add-back efficiency of the detectors of an analysis suite      *
 *                                                                              *
 *   The CSV reading, absolute efficiencies, capsule attenuation, simulation    *
 *   scale and least-squares RadWare fit reproduce the efficiency toolkit       *
 *   (EfficiencyToolkit/src/efficiency_plots.cpp, attenuation.cpp,              *
 *   radware_fit.cpp); the simulation scale only uses the points at or above    *
 *   sim_min_energy.                                                            *
 *                                                                              *
 *   This software is governed by the CeCILL-B license under French law.       *
 ********************************************************************************/

#include "CXSuiteEfficiency.h"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <fstream>
#include <limits>
#include <regex>
#include <sstream>
#include <stdexcept>

#include "TAxis.h"
#include "TCanvas.h"
#include "TColor.h"
#include "TF1.h"
#include "TFitResult.h"
#include "TGraph.h"
#include "TGraphErrors.h"
#include "TH1F.h"
#include "TLegend.h"
#include "TLine.h"
#include "TMatrixDSym.h"
#include "TROOT.h"

#include "CXBayesianFitter.h"

using namespace std;

namespace
{
string Now()
{
    time_t t = time(nullptr);
    char buf[32];
    strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", localtime(&t));
    return buf;
}

// ---- CSV, as the toolkit reads it

string Trim(const string &value)
{
    const auto first = value.find_first_not_of(" \t\r\n");
    if (first == string::npos) return "";
    return value.substr(first, value.find_last_not_of(" \t\r\n") - first + 1);
}

vector<string> ParseRow(const string &line)
{
    vector<string> result;
    string field;
    bool quoted = false;
    for (size_t i = 0; i < line.size(); ++i)
    {
        const char c = line[i];
        if (c == '"')
        {
            if (quoted && i + 1 < line.size() && line[i + 1] == '"')
            {
                field += '"';
                ++i;
            } else
                quoted = !quoted;
        } else if (c == ',' && !quoted)
        {
            result.push_back(Trim(field));
            field.clear();
        } else
            field += c;
    }
    if (quoted) throw runtime_error("unterminated quoted CSV field");
    result.push_back(Trim(field));
    return result;
}

double Number(const string &text, const string &context)
{
    try
    {
        size_t used        = 0;
        const double value = stod(text, &used);
        if (used != text.size() || !isfinite(value)) throw invalid_argument("number");
        return value;
    } catch (const exception &)
    {
        throw runtime_error("invalid number '" + text + "' in " + context);
    }
}

struct Table
{
    vector<string> header;
    map<string, size_t> columns;
    vector<pair<string, vector<string>>> rows; ///< context (file:line), fields
    size_t Column(const string &name) const
    {
        auto it = columns.find(name);
        if (it == columns.end()) throw runtime_error("missing CSV column: " + name);
        return it->second;
    }
};

Table ReadCSV(const string &path, const string &what)
{
    ifstream input(path);
    if (!input) throw runtime_error("cannot open the " + what + ": " + path);
    Table t;
    string line;
    if (!getline(input, line)) throw runtime_error("empty " + what + ": " + path);
    t.header = ParseRow(line);
    for (size_t i = 0; i < t.header.size(); i++)
        if (!t.columns.emplace(t.header[i], i).second) throw runtime_error("duplicate CSV column: " + t.header[i]);
    for (size_t row = 2; getline(input, line); ++row)
    {
        if (Trim(line).empty()) continue;
        const string context = path + ":" + to_string(row);
        auto values          = ParseRow(line);
        if (values.size() != t.header.size()) throw runtime_error("wrong number of fields in " + context);
        t.rows.emplace_back(context, std::move(values));
    }
    return t;
}

void SortCurve(CXEffCurve &curve, const string &context)
{
    sort(curve.begin(), curve.end(), [](const CXEffPoint &a, const CXEffPoint &b) { return a.e < b.e; });
    for (size_t i = 1; i < curve.size(); ++i)
        if (curve[i - 1].e == curve[i].e) throw runtime_error("duplicate energy " + to_string(curve[i].e) + " for " + context);
}

//! inverse-variance weighted log ratios reference / source over the interpolated overlap
bool AccumulateLogRatios(const CXEffCurve &source, const CXEffCurve &reference, double &weighted_log, double &weights)
{
    bool used = false;
    for (const auto &p : source)
    {
        double y = 0, ey = 0;
        if (!CXEfficiency::Interpolate(reference, p.e, y, ey) || y <= 0) continue;
        const double variance = pow(p.dv / p.v, 2) + pow(ey / y, 2);
        if (variance <= 0 || !isfinite(variance)) continue;
        const double w = 1 / variance;
        weighted_log += w * log(y / p.v);
        weights += w;
        used = true;
    }
    return used;
}

//! log-log interpolated mass attenuation coefficient, no extrapolation
double MassCoefficient(const CXEffCurve &curve, double energy, const string &context)
{
    if (curve.empty() || energy < curve.front().e || energy > curve.back().e)
        throw runtime_error("attenuation coefficient energy outside the table for " + context);
    const auto upper = lower_bound(curve.begin(), curve.end(), energy, [](const CXEffPoint &p, double v) { return p.e < v; });
    if (upper != curve.end() && upper->e == energy) return upper->v;
    const auto &a  = *(upper - 1);
    const auto &b  = *upper;
    const double t = log(energy / a.e) / log(b.e / a.e);
    return exp(log(a.v) * (1 - t) + log(b.v) * t);
}

//! first intersection of the central ray with the capsule cylinder (source point at its centre)
double CapsulePath(const CXEfficiencyData::Capsule &c, double theta, double phi)
{
    constexpr double radians = M_PI / 180.;
    const double a = c.axis_theta * radians, b = theta * radians;
    const double dphi   = remainder(phi - c.axis_phi, 360.) * radians;
    const double cosine = clamp(fabs(cos(a) * cos(b) + sin(a) * sin(b) * cos(dphi)), 0., 1.);
    const double sine   = sqrt(max(0., 1. - cosine * cosine));
    const double axial  = cosine > 0 ? c.thickness / (2 * cosine) : numeric_limits<double>::infinity();
    const double radial = sine > 0 ? c.radius / sine : numeric_limits<double>::infinity();
    return min(axial, radial);
}

// ---- RadWare function

const char *kRadwareFormula =
    "exp(pow(pow(([0]+[1]*log(x/100.)+[2]*log(x/100.)*log(x/100.)),-[6])+pow(([3]+[4]*log(x/1000.)+[5]*log(x/1000.)*log(x/1000.)),-[6]),-1./[6]))/[7]";

double Radware(double e, const double *p)
{
    const double x = log(e / 100.), y = log(e / 1000.);
    const double a = p[0] + p[1] * x + p[2] * x * x, b = p[3] + p[4] * y + p[5] * y * y;
    return exp(pow(pow(a, -p[6]) + pow(b, -p[6]), -1. / p[6])) / p[7];
}

constexpr double kPlotLo = 200., kPlotHi = 10000.;
} // namespace

// ---- CXEfficiencyPoints

CXEffCurve CXEfficiencyPoints::All() const
{
    CXEffCurve all;
    for (auto &[s, c] : absolute) all.insert(all.end(), c.begin(), c.end());
    sort(all.begin(), all.end(), [](const CXEffPoint &a, const CXEffPoint &b) { return a.e < b.e; });
    return all;
}

// ---- CXDetectorEfficiency

TF1 *CXDetectorEfficiency::MakeTF1(const char *name) const
{
    if (Empty()) return nullptr;
    auto *f = new TF1(name, formula.c_str(), xmin, xmax, TF1::EAddToList::kNo);
    if (f->GetNpar() != (int)params.size())
    {
        delete f;
        return nullptr;
    }
    for (int i = 0; i < f->GetNpar(); i++)
    {
        f->SetParameter(i, params[i]);
        f->SetParError(i, i < (int)param_errors.size() ? param_errors[i] : 0.);
        if (i < (int)par_names.size()) f->SetParName(i, par_names[i].c_str());
    }
    f->SetNpx(1000);
    return f;
}

bool CXDetectorEfficiency::Eval(double e, double &eff, double &err) const
{
    eff = err = 0.;
    if (Empty() || params.size() != 8) return false;
    eff = Radware(e, params.data());
    // the band (credible band of the MCMC, or the covariance band of least squares)
    if (band_e.size() > 1 && e >= band_e.front() && e <= band_e.back())
    {
        size_t i = upper_bound(band_e.begin(), band_e.end(), e) - band_e.begin();
        if (i >= band_e.size()) i = band_e.size() - 1;
        if (i == 0) i = 1;
        const double t  = (e - band_e[i - 1]) / (band_e[i] - band_e[i - 1]);
        const double lo = band_lo[i - 1] + t * (band_lo[i] - band_lo[i - 1]), hi = band_hi[i - 1] + t * (band_hi[i] - band_hi[i - 1]);
        err             = 0.5 * fabs(hi - lo);
        return true;
    }
    unique_ptr<TF1> f(MakeTF1("cx_efficiency_eval"));
    if (!f) return true;
    const int np = f->GetNpar();
    vector<double> grad(np, 0.);
    double x = e;
    f->GradientPar(&x, grad.data());
    double var = 0.;
    if ((int)covariance.size() == np * np)
        for (int i = 0; i < np; i++)
            for (int j = 0; j < np; j++) var += grad[i] * covariance[i * np + j] * grad[j];
    err = sqrt(max(0., var));
    return true;
}

string CXDetectorEfficiency::RangeWarning(double e) const
{
    if (Empty()) return "no efficiency";
    if (HasDataRange() && (e < data_lo || e > data_hi)) return Form("extrapolated: the fitted data cover %.0f-%.0f keV", data_lo, data_hi);
    return "";
}

// ---- reading the CSV files

bool CXEfficiency::Import(const string &raw, const string &simulation, const string &exposure, const string &capsules,
                          const string &attenuation, CXEfficiencyData &data, string &error)
{
    CXEfficiencyData d = data; // keeps the settings
    try
    {
        if (capsules.empty() != attenuation.empty())
            throw runtime_error("the capsule and attenuation-coefficient files go together: give both or none");
        // ---- raw counts
        {
            const Table t      = ReadCSV(raw, "raw-counts CSV");
            const size_t energy = t.Column("Gamma Energy (keV)"), energy_err = t.Column("Energy Unc. (keV)");
            const size_t intensity = t.Column("Intensity (%)"), intensity_err = t.Column("σ(I) (%)");
            const size_t source = t.Column("Source");
            const regex detector_pattern(R"(^([CB][0-9]+)(\+[CB][0-9]+)*$|^[A-Za-z]{1,2}$)");
            const regex group_pattern(R"(^C[0-9]+(\+C[0-9]+)*$|^B[0-9]+(\+B[0-9]+)*$|^[A-Za-z]{1,2}$)");
            d.detectors.clear();
            d.lines.clear();
            for (size_t i = source + 1; i < t.header.size(); i++)
                if (regex_match(t.header[i], detector_pattern))
                {
                    if (!regex_match(t.header[i], group_pattern)) throw runtime_error("mixed or invalid detector group: " + t.header[i]);
                    t.Column(t.header[i] + " Unc.");
                    d.detectors.push_back(t.header[i]);
                }
            if (d.detectors.empty()) throw runtime_error("no detector columns in " + raw);
            for (const auto &[context, values] : t.rows)
            {
                CXEfficiencyData::Line l;
                l.energy        = Number(values[energy], context);
                l.energy_err    = Number(values[energy_err], context);
                l.intensity     = Number(values[intensity], context);
                l.intensity_err = Number(values[intensity_err], context);
                l.source        = values[source];
                const double p = l.intensity / 100., dp = l.intensity_err / 100.;
                if (l.energy <= 0 || l.energy_err < 0 || p <= 0 || p > 1 || dp < 0 || l.source.empty())
                    throw runtime_error("invalid energy, intensity, uncertainty, or source in " + context);
                for (auto &det : d.detectors)
                {
                    const string &count = values[t.Column(det)], &err = values[t.Column(det + " Unc.")];
                    if (count.empty() && err.empty()) continue;
                    if (count.empty() || err.empty()) throw runtime_error("incomplete detector measurement in " + context);
                    const double n = Number(count, context), dn = Number(err, context);
                    if (n <= 0 || dn <= 0) throw runtime_error("counts and uncertainties must be positive in " + context);
                    l.counts[det] = {n, dn};
                }
                d.lines.push_back(l);
            }
        }
        // ---- simulation
        {
            const Table t      = ReadCSV(simulation, "simulation CSV");
            const size_t energy = t.Column("energy"), detector = t.Column("detector"), type = t.Column("area_type");
            const size_t efficiency = t.Column("efficiency"), uncertainty = t.Column("efficiency_error");
            const regex clover(R"(^[CB][0-9]+$)"), cebr(R"(^[A-Za-z]{1,2}$)");
            d.simulation.clear();
            for (const auto &[context, values] : t.rows)
            {
                const bool is_clover = regex_match(values[detector], clover), is_cebr = regex_match(values[detector], cebr);
                if ((!is_clover || (values[type] != "sum" && values[type] != "addback")) && (!is_cebr || values[type] != "single"))
                    continue;
                CXEffPoint p;
                p.e  = Number(values[energy], context);
                p.v  = Number(values[efficiency], context);
                p.dv = Number(values[uncertainty], context);
                if (p.e <= 0 || p.v < 0 || p.dv < 0) throw runtime_error("invalid simulation value in " + context);
                d.simulation[values[detector]][values[type]].push_back(p);
            }
            if (d.simulation.empty()) throw runtime_error("no detector simulation curves in " + simulation);
            for (auto &[det, types] : d.simulation)
                for (auto &[type, curve] : types) SortCurve(curve, det + " " + type + " simulation");
        }
        // ---- source exposures
        {
            const Table t = ReadCSV(exposure, "source exposure CSV");
            const size_t source = t.Column("source"), activity = t.Column("activity_bq"), activity_err = t.Column("activity_uncertainty_bq");
            const size_t elapsed = t.Column("elapsed_time_s"), live = t.Column("live_fraction"), live_err = t.Column("live_fraction_uncertainty");
            const size_t status = t.Column("status");
            d.sources.clear();
            for (const auto &[context, values] : t.rows)
            {
                CXEfficiencyData::Source s;
                s.name   = values[source];
                s.status = values[status];
                if (s.name.empty() || (s.status != "example" && s.status != "measured" && s.status != "normalize"))
                    throw runtime_error("invalid source exposure in " + context);
                if (s.status != "normalize")
                {
                    s.activity     = Number(values[activity], context);
                    s.activity_err = Number(values[activity_err], context);
                    s.elapsed      = Number(values[elapsed], context);
                    s.live         = Number(values[live], context);
                    s.live_err     = Number(values[live_err], context);
                    if (s.activity <= 0 || s.activity_err < 0 || s.elapsed <= 0 || s.live <= 0 || s.live > 1 || s.live_err < 0)
                        throw runtime_error("invalid source exposure in " + context);
                    const double decays = s.activity * s.elapsed * s.live;
                    if (!isfinite(decays) || decays <= 0) throw runtime_error("invalid effective decay count in " + context);
                }
                for (auto &o : d.sources)
                    if (o.name == s.name) throw runtime_error("duplicate source exposure '" + s.name + "' in " + context);
                d.sources.push_back(s);
            }
            if (d.sources.empty()) throw runtime_error("no source exposures in " + exposure);
        }
        // ---- capsules and attenuation coefficients (the detector directions are the suite's)
        d.capsules.clear();
        d.attenuation.clear();
        if (!capsules.empty())
        {
            const Table c = ReadCSV(capsules, "capsule CSV");
            for (const auto &[context, values] : c.rows)
            {
                CXEfficiencyData::Capsule k;
                k.source     = values[c.Column("source")];
                k.material   = values[c.Column("material")];
                k.density    = Number(values[c.Column("density_g_cm3")], context);
                k.radius     = Number(values[c.Column("radius_cm")], context);
                k.thickness  = Number(values[c.Column("thickness_cm")], context);
                k.axis_theta = Number(values[c.Column("axis_theta_deg")], context);
                k.axis_phi   = Number(values[c.Column("axis_phi_deg")], context);
                if (k.axis_theta < 0 || k.axis_theta > 180) throw runtime_error("theta must be in [0,180] in " + context);
                if (k.source.empty() || k.material.empty() || k.density <= 0 || k.radius <= 0 || k.thickness <= 0)
                    throw runtime_error("invalid capsule in " + context);
                for (auto &o : d.capsules)
                    if (o.source == k.source) throw runtime_error("duplicate capsule source in " + context);
                d.capsules.push_back(k);
            }
            const Table a = ReadCSV(attenuation, "attenuation-coefficient CSV");
            for (const auto &[context, values] : a.rows)
            {
                const string &material = values[a.Column("material")];
                CXEffPoint p;
                p.e = Number(values[a.Column("energy_keV")], context);
                p.v = Number(values[a.Column("mass_attenuation_cm2_g")], context);
                if (material.empty() || p.e <= 0 || p.v <= 0) throw runtime_error("invalid coefficient in " + context);
                d.attenuation[material].push_back(p);
            }
            if (d.capsules.empty() || d.attenuation.empty()) throw runtime_error("attenuation input tables must not be empty");
            for (auto &[m, curve] : d.attenuation) SortCurve(curve, "attenuation material " + m);
        }
    } catch (const exception &e)
    {
        error = e.what();
        return false;
    }
    d.raw_file         = raw;
    d.simulation_file  = simulation;
    d.exposure_file    = exposure;
    d.capsule_file     = capsules;
    d.attenuation_file = attenuation;
    d.imported_at      = Now();
    data               = d;
    return true;
}

bool CXEfficiency::Interpolate(const CXEffCurve &curve, double x, double &y, double &ey)
{
    if (curve.empty() || x < curve.front().e || x > curve.back().e) return false;
    const auto it = lower_bound(curve.begin(), curve.end(), x, [](const CXEffPoint &p, double v) { return p.e < v; });
    if (it != curve.end() && it->e == x)
    {
        y  = it->v;
        ey = it->dv;
        return true;
    }
    if (it == curve.begin() || it == curve.end()) return false;
    const auto &a = *(it - 1);
    const auto &b = *it;
    if (a.v > 0 && b.v > 0)
    {
        const double s = log(x / a.e) / log(b.e / a.e);
        y              = exp((1 - s) * log(a.v) + s * log(b.v));
        ey             = y * hypot((1 - s) * a.dv / a.v, s * b.dv / b.v);
        return true;
    }
    const double t = (x - a.e) / (b.e - a.e);
    y              = (1 - t) * a.v + t * b.v;
    ey             = hypot((1 - t) * a.dv, t * b.dv);
    return true;
}

// ---- one detector

bool CXEfficiency::Compute(const CXEfficiencyData &data, const string &detector, double theta, double phi, CXEfficiencyPoints &out,
                           string &error)
{
    out = CXEfficiencyPoints();
    try
    {
        if (data.Empty()) throw runtime_error("no calibration data: import the CSV files first");
        if (find(data.detectors.begin(), data.detectors.end(), detector) == data.detectors.end())
            throw runtime_error("no column " + detector + " in the raw counts");
        if (detector.find('+') != string::npos) throw runtime_error("detector sums are not handled");
        // ---- intensity-corrected counts (counts / emission probability)
        map<string, CXEffCurve> corrected;
        for (auto &l : data.lines)
        {
            auto it = l.counts.find(detector);
            if (it == l.counts.end()) continue;
            const double n = it->second.first, dn = it->second.second, p = l.intensity / 100., dp = l.intensity_err / 100.;
            out.raw[l.source].push_back({l.energy, l.energy_err, n, dn});
            const double y = n / p;
            corrected[l.source].push_back({l.energy, l.energy_err, y, y * hypot(dn / n, dp / p)});
        }
        if (corrected.empty()) throw runtime_error("no measurement for " + detector);
        for (auto &[s, c] : out.raw) SortCurve(c, detector + " " + s);
        for (auto &[s, c] : corrected) SortCurve(c, detector + " " + s);

        // ---- capsule attenuation: centre ray, homogeneous cylinder
        if (data.HasAttenuation())
            for (auto &[source, curve] : corrected)
            {
                const CXEfficiencyData::Capsule *cap = nullptr;
                for (auto &c : data.capsules)
                    if (c.source == source) cap = &c;
                if (!cap) throw runtime_error("missing capsule for source " + source);
                auto coeff = data.attenuation.find(cap->material);
                if (coeff == data.attenuation.end()) throw runtime_error("missing attenuation material " + cap->material);
                const double path   = CapsulePath(*cap, theta, phi);
                out.path_cm[source] = path;
                for (auto &p : curve)
                {
                    const double mu = MassCoefficient(coeff->second, p.e, cap->material);
                    const double tr = exp(-mu * cap->density * path);
                    if (!isfinite(tr) || tr <= 0) throw runtime_error("invalid attenuation transmission for " + detector + " " + source);
                    out.transmission[source].push_back(tr);
                    p.v /= tr;
                    p.dv /= tr;
                }
            }

        // ---- absolute efficiencies: measured exposures, then the "normalize" sources scaled to the measured ones
        auto exposure = [&](const string &s) -> const CXEfficiencyData::Source & {
            for (auto &x : data.sources)
                if (x.name == s) return x;
            throw runtime_error("missing source exposure for " + s);
        };
        for (auto &[source, curve] : corrected)
        {
            const auto &x = exposure(source);
            if (x.status == "normalize") continue;
            const double decays = x.activity * x.elapsed * x.live;
            const double rel    = hypot(x.activity_err / x.activity, x.live_err / x.live);
            for (auto &p : curve)
            {
                const double v = p.v / decays, dv = hypot(p.dv / decays, v * rel);
                if (!isfinite(v) || !isfinite(dv)) throw runtime_error("invalid absolute efficiency for " + source);
                out.absolute[source].push_back({p.e, p.de, v, dv});
            }
        }
        for (auto &[source, curve] : corrected)
        {
            if (exposure(source).status != "normalize") continue;
            double wl = 0., w = 0.;
            string refs;
            for (auto &[ref, rc] : out.absolute)
            {
                if (exposure(ref).status != "measured") continue;
                if (AccumulateLogRatios(curve, rc, wl, w)) refs += (refs.empty() ? "" : "+") + ref;
            }
            if (refs.empty() || !isfinite(w) || w <= 0) throw runtime_error("no usable overlap with measured sources for " + source);
            const double factor = exp(wl / w);
            if (!isfinite(factor) || factor <= 0) throw runtime_error("invalid absolute normalization factor for " + source);
            out.normalization[source] = factor;
            out.references[source]    = refs;
            for (auto &p : curve) out.absolute[source].push_back({p.e, p.de, p.v * factor, p.dv * factor});
        }

        // ---- simulation scaled to the absolute points at or above sim_min_energy
        auto sim = data.simulation.find(detector);
        if (sim == data.simulation.end()) throw runtime_error("missing simulation for " + detector);
        out.simulation     = sim->second;
        out.sim_min_energy = data.sim_min_energy;
        out.sim_curve      = out.simulation.count("addback") ? "addback" : out.simulation.count("single") ? "single" : "";
        if (out.sim_curve.empty()) throw runtime_error("no addback/single simulation to scale for " + detector);
        const auto &curve = out.simulation.at(out.sim_curve);
        double num = 0., den = 0.;
        for (auto &[source, points] : out.absolute)
            for (auto &p : points)
            {
                double y = 0., ey = 0.;
                if (p.e < data.sim_min_energy) continue;
                if (!Interpolate(curve, p.e, y, ey) || p.dv <= 0) continue;
                const double w = 1 / (p.dv * p.dv);
                num += w * y * p.v;
                den += w * y * y;
                out.sim_points++;
            }
        if (!isfinite(num) || !isfinite(den) || den <= 0 || num <= 0)
            throw runtime_error(Form("cannot scale the simulation: no usable point at or above %g keV", data.sim_min_energy));
        out.sim_scale = num / den;
    } catch (const exception &e)
    {
        error = detector + ": " + e.what();
        return false;
    }
    return true;
}

// ---- RadWare fit

bool CXEfficiency::Fit(const CXEffCurve &input, const CXEfficiencyData &settings, CXDetectorEfficiency &eff, string &messages,
                       string &error, shared_ptr<CXBayesianFitter> *sampler_out)
{
    if (sampler_out) sampler_out->reset();
    CXEffCurve points = input;
    const size_t free_parameters = 4 + (settings.fix_b ? 0 : 1);
    if (points.size() <= free_parameters)
    {
        error = Form("the RadWare fit needs at least %zu points", free_parameters + 1);
        return false;
    }
    sort(points.begin(), points.end(), [](const CXEffPoint &a, const CXEffPoint &b) { return a.e < b.e; });
    const double low = points.front().e, high = points.back().e;
    if (low <= 0 || high <= low)
    {
        error = "the RadWare fit needs a positive energy range";
        return false;
    }
    double max_value = 0.;
    for (auto &p : points)
    {
        if (!isfinite(p.v) || !isfinite(p.dv) || p.v <= 0 || p.dv <= 0)
        {
            error = "the RadWare fit needs positive finite values and uncertainties";
            return false;
        }
        max_value = max(max_value, p.v);
    }
    const double scale = settings.radware_scale > 0 ? settings.radware_scale : 10000.0 / max_value;
    TGraphErrors graph((int)points.size());
    for (size_t i = 0; i < points.size(); ++i)
    {
        graph.SetPoint(i, points[i].e, points[i].v);
        graph.SetPointError(i, 0, points[i].dv);
    }
    // ---- least squares, as the toolkit: several starts of B, the lowest chi2 with a usable covariance and positive
    // branches up to the end of the plotted range (max(high, 8 MeV)), else the lowest chi2 of all with a warning
    const double display_high = max(high, 8000.);
    const double xl = log(low / 100.), xh = log(display_high / 100.), yl = log(low / 1000.), yh = log(display_high / 1000.);
    struct Candidate
    {
        unique_ptr<TF1> f;
        TFitResultPtr r;
    };
    Candidate best, fallback;
    const vector<double> slopes = settings.fix_b ? vector<double>{settings.radware_b} : vector<double>{0.5, 1., 2.5, 5.};
    for (double slope : slopes)
        for (bool staged : settings.fix_b ? vector<bool>{true} : vector<bool>{false, true})
        {
            auto f = make_unique<TF1>("cx_radware", kRadwareFormula, low, high, TF1::EAddToList::kNo);
            f->SetParNames("A", "B", "C", "D", "E", "F", "G", "scale");
            f->SetParameters(log(points.front().v * scale) - slope * xl + 1, slope, 0., log(max_value * scale), -0.8, -0.05,
                             settings.radware_g, scale);
            if (staged) f->FixParameter(1, slope);
            f->FixParameter(2, 0.);
            f->FixParameter(6, settings.radware_g);
            f->FixParameter(7, scale);
            TFitResultPtr r = graph.Fit(f.get(), "QSN");
            if (staged && !settings.fix_b)
            {
                f->ReleaseParameter(1);
                r = graph.Fit(f.get(), "QSN");
            }
            if (!r.Get() || !isfinite(r->Chi2())) continue;
            const bool reliable = int(r) == 0 && r->IsValid() && r->CovMatrixStatus() >= 2;
            const double *p     = f->GetParameters();
            auto high_branch    = [p](double v) { return p[3] + p[4] * v + p[5] * v * v; };
            double high_min     = min(high_branch(yl), high_branch(yh));
            if (p[5] > 0)
            {
                const double vertex = -p[4] / (2 * p[5]);
                if (vertex > yl && vertex < yh) high_min = min(high_min, high_branch(vertex));
            }
            const bool positive = isfinite(high_min) && high_min > 0 && min(p[0] + p[1] * xl, p[0] + p[1] * xh) > 0;
            Candidate &slot     = reliable && positive ? best : fallback;
            if (!slot.f || r->Chi2() < slot.r->Chi2())
            {
                slot.f = std::move(f);
                slot.r = r;
            }
        }
    CXDetectorEfficiency e;
    if (!best.f)
    {
        if (!fallback.f)
        {
            error = "no RadWare fit produced a result; try fixing B, changing G, or providing more data";
            return false;
        }
        best            = std::move(fallback);
        e.checks_passed = false;
        messages += Form("no least-squares start had a reliable covariance and positive branches up to %g keV: the lowest-chi2 "
                         "fit is kept without these checks; inspect it before use\n",
                         display_high);
    }
    TF1 &f              = *best.f;
    const TFitResult &r = *best.r;
    f.SetRange(low, display_high);
    if (r.CovMatrixStatus() == 2) messages += "the least-squares covariance was forced positive definite\n";
    if (r.Ndf() > 0 && r.Chi2() / r.Ndf() > 5) messages += Form("least squares: chi2/ndf = %.3g\n", r.Chi2() / r.Ndf());

    const int np = f.GetNpar();
    e.formula    = kRadwareFormula;
    for (int i = 0; i < np; i++)
    {
        e.par_names.push_back(f.GetParName(i));
        e.params.push_back(f.GetParameter(i));
        e.param_errors.push_back(f.GetParError(i));
    }
    TMatrixDSym cov = r.GetCovarianceMatrix();
    for (int i = 0; i < np; i++)
        for (int j = 0; j < np; j++) e.covariance.push_back(cov.GetNrows() == np ? cov(i, j) : 0.);
    e.xmin = low, e.xmax = display_high, e.data_lo = low, e.data_hi = high;
    e.method = "least_squares";
    e.chi2 = r.Chi2(), e.ndf = r.Ndf(), e.points = points.size(), e.cl = settings.cl;

    // ---- Bayesian: MCMC of the posterior (flat priors, chi2 likelihood on the point errors) started at least squares
    if (settings.method == "bayesian" && CXBayesianFitter::IsAvailable())
    {
        auto sampler = make_shared<CXBayesianFitter>();
        auto &st     = sampler->GetSettings();
        st.steps     = max(100, settings.steps);
        st.burn_in   = min(max(0, settings.burn_in), st.steps / 2);
        st.cl        = settings.cl;
        st.seed      = 4357;
        bool run     = sampler->SetupGraphFit(&graph, &f, &r) && sampler->Run();
        // a poorly constrained fit (data over a short range) has a least-squares covariance that is a bad proposal:
        // the chain then hardly moves; it is run again with the covariance of the previous chain
        for (int tune = 0; run && tune < 2 && sampler->GetAcceptanceRate() < 0.15; tune++)
        {
            auto c = sampler->GetCovariance();
            if ((int)c.size() != np * np) break;
            TMatrixDSym m(np);
            for (int i = 0; i < np; i++)
                for (int j = 0; j < np; j++) m(i, j) = c[i * np + j];
            sampler->SetProposalCovariance(m);
            run = sampler->Run();
        }
        if (run && (sampler->GetAcceptanceRate() < 0.1 || sampler->GetAcceptanceRate() > 0.7))
            messages += Form("MCMC acceptance %.2f: check the chains (Show MCMC plots)\n", sampler->GetAcceptanceRate());
        if (!run)
            messages += "MCMC failed (" + sampler->GetError() + "): least-squares result kept\n";
        else
        {
            auto m = sampler->GetMeans(), sd = sampler->GetStdDevs();
            auto c = sampler->GetCovariance();
            for (int i = 0; i < np; i++) e.params[i] = m[i], e.param_errors[i] = sd[i];
            if ((int)c.size() == np * np) e.covariance = c;
            double chi2 = 0.;
            for (auto &p : points) chi2 += pow((p.v - Radware(p.e, e.params.data())) / p.dv, 2);
            e.chi2       = chi2;
            e.method     = "bayesian";
            e.acceptance = sampler->GetAcceptanceRate();
            CXBand band  = sampler->GetBand([](double x, const double *p) { return Radware(x, p); }, kPlotLo, kPlotHi, 200);
            e.band_e = band.x, e.band_lo = band.lo, e.band_hi = band.hi;
            if (sampler_out) *sampler_out = sampler;
        }
    }
    if (e.band_e.empty())
    {
        f.SetRange(kPlotLo, kPlotHi);
        CXBand band = CXBayesianFitter::GetBand(r, &f, kPlotLo, kPlotHi, 200, settings.cl);
        f.SetRange(low, display_high);
        e.band_e = band.x, e.band_lo = band.lo, e.band_hi = band.hi;
    }
    // band points that are not finite (non-positive branch far from the data) are dropped
    for (size_t i = e.band_e.size(); i-- > 0;)
        if (!isfinite(e.band_lo[i]) || !isfinite(e.band_hi[i]))
        {
            e.band_e.erase(e.band_e.begin() + i);
            e.band_lo.erase(e.band_lo.begin() + i);
            e.band_hi.erase(e.band_hi.begin() + i);
        }
    e.fitted_at = Now();
    e.notes     = messages;
    eff         = e;
    return true;
}

// ---- display

string CXEfficiency::DataSummary(const CXEfficiencyData &d)
{
    if (d.Empty()) return "No calibration data: choose the CSV files and press Import.\n";
    ostringstream s;
    map<string, int> per_source;
    for (auto &l : d.lines) per_source[l.source]++;
    s << "Calibration data (imported " << d.imported_at << ", for every detector)\n"
      << "  raw counts:  " << d.raw_file << " (" << d.lines.size() << " lines:";
    for (auto &[src, n] : per_source) s << " " << src << " " << n;
    s << "; detectors";
    for (auto &det : d.detectors) s << " " << det;
    s << ")\n  simulation:  " << d.simulation_file << " (" << d.simulation.size() << " detectors)\n"
      << "  exposures:   " << d.exposure_file << " (";
    for (size_t i = 0; i < d.sources.size(); i++) s << (i ? ", " : "") << d.sources[i].name << " " << d.sources[i].status;
    s << ")\n";
    if (d.HasAttenuation())
        s << "  capsules:    " << d.capsule_file << "\n  attenuation: " << d.attenuation_file << " (capsule attenuation applied)\n";
    else
        s << "  no capsule attenuation\n";
    return s.str();
}

string CXEfficiency::PointsSummary(const CXEfficiencyPoints &p, const CXEfficiencyData &d)
{
    ostringstream s;
    s << "Absolute full-energy efficiency (add-back):\n";
    for (auto &[source, curve] : p.absolute)
    {
        s << "  " << source;
        if (p.normalization.count(source))
            s << " (normalized to " << p.references.at(source) << Form(", factor %.6g)", p.normalization.at(source));
        else
            for (auto &x : d.sources)
                if (x.name == source) s << " (" << x.status << ")";
        if (p.path_cm.count(source)) s << Form(", capsule path %.4g cm", p.path_cm.at(source));
        s << "\n";
        const auto &tr = p.transmission.count(source) ? p.transmission.at(source) : vector<double>();
        for (size_t i = 0; i < curve.size(); i++)
        {
            s << Form("    %9.3f keV  %.6g +- %.3g (%.2f %%)", curve[i].e, curve[i].v, curve[i].dv, 100. * curve[i].dv / curve[i].v);
            if (i < tr.size()) s << Form("  T = %.5f", tr[i]);
            s << "\n";
        }
    }
    s << "Simulation (" << p.sim_curve << Form(") scaled by %.6g to the %d points at or above %g keV\n", p.sim_scale, p.sim_points, p.sim_min_energy);
    return s.str();
}

string CXEfficiency::Summary(const CXDetectorEfficiency &e)
{
    if (e.Empty()) return "No efficiency fit.\n";
    ostringstream s;
    s << "RadWare fit (" << (e.method == "bayesian" ? "Bayesian, MCMC" : "least squares") << ", " << e.fitted_at << ")";
    if (e.points > 0) s << " of " << e.points << " points";
    if (e.HasDataRange()) s << Form(", data %.1f-%.1f keV", e.data_lo, e.data_hi);
    s << "\n";
    if (e.ndf > 0)
    {
        s << Form("  chi2/ndf = %.4g / %d", e.chi2, e.ndf);
        if (e.method == "bayesian") s << Form(" (at the posterior mean), acceptance %.2f", e.acceptance);
        s << "\n";
    }
    for (size_t i = 0; i < e.params.size(); i++)
    {
        string n = i < e.par_names.size() ? e.par_names[i] : "p" + to_string(i);
        s << Form("  %-6s = %.6g +- %.3g\n", n.c_str(), e.params[i], i < e.param_errors.size() ? e.param_errors[i] : 0.);
    }
    if (!e.notes.empty()) s << "Warnings:\n" << e.notes;
    s << "Values:\n";
    for (double x : {500., 1000., 1332.5, 2000., 3000., 5000., 7000., 9000.})
    {
        double v, err;
        if (!e.Eval(x, v, err)) continue;
        s << Form("  e(%6.1f keV) = %.5g +- %.2g (%.1f %%)", x, v, err, v > 0. ? 100. * err / v : 0.)
          << (e.RangeWarning(x).empty() ? "" : "  extrapolated") << "\n";
    }
    return s.str();
}

TCanvas *CXEfficiency::Draw(const CXEfficiencyPoints &p, const CXDetectorEfficiency &e, const string &title, const char *name)
{
    if (auto *old = gROOT->GetListOfCanvases()->FindObject(name)) delete old;
    auto *c = new TCanvas(name, title.c_str(), 950, 600);
    c->SetLeftMargin(0.12);
    c->SetRightMargin(0.04);
    c->SetTickx();
    c->SetTicky();
    double ymax = 0.;
    for (auto &[s, curve] : p.absolute)
        for (auto &q : curve) ymax = max(ymax, q.v + q.dv);
    if (!e.Empty())
        for (double x = kPlotLo; x <= kPlotHi; x += 50.)
        {
            double v = Radware(x, e.params.data());
            if (isfinite(v)) ymax = max(ymax, v);
        }
    ymax *= 1.2;
    if (!(ymax > 0.)) ymax = 1.;
    auto *frame = c->DrawFrame(kPlotLo, 0., kPlotHi, ymax);
    frame->SetTitle(Form("%s;Energy (keV);Full-energy add-back efficiency", title.c_str()));
    auto *leg = new TLegend(0.5, 0.55, 0.95, 0.9);
    leg->SetBorderSize(0);
    leg->SetFillStyle(0);

    // fit band
    if (!e.Empty() && e.band_e.size() > 1)
    {
        const int n = e.band_e.size();
        auto *band  = new TGraph(2 * n);
        for (int i = 0; i < n; i++)
        {
            band->SetPoint(i, e.band_e[i], e.band_hi[i]);
            band->SetPoint(2 * n - 1 - i, e.band_e[i], e.band_lo[i]);
        }
        band->SetFillColor(TColor::GetColor(0.75f, 0.85f, 1.f));
        band->SetLineColor(TColor::GetColor(0.75f, 0.85f, 1.f));
        band->Draw("F");
        leg->AddEntry(band, e.method == "bayesian" ? "fit 1#sigma (credible)" : "fit 1#sigma (covariance)", "f");
    }
    // scaled simulation: addback solid, sum dashed, with their bands
    for (auto &[type, curve] : p.simulation)
    {
        if (curve.empty()) continue;
        const int n = curve.size();
        auto *g     = new TGraph(n);
        auto *gb    = new TGraph(2 * n);
        for (int i = 0; i < n; i++)
        {
            g->SetPoint(i, curve[i].e, curve[i].v * p.sim_scale);
            gb->SetPoint(i, curve[i].e, (curve[i].v + curve[i].dv) * p.sim_scale);
            gb->SetPoint(2 * n - 1 - i, curve[i].e, (curve[i].v - curve[i].dv) * p.sim_scale);
        }
        const Color_t col = type == "sum" ? kOrange + 7 : kBlack;
        gb->SetFillColor(col);
        gb->SetFillStyle(type == "sum" ? 3005 : 3004);
        gb->SetLineColor(col);
        gb->Draw("F");
        g->SetLineColor(col);
        g->SetLineStyle(type == "sum" ? 2 : 1);
        g->SetLineWidth(2);
        g->Draw("L");
        TString lab = Form("simulation %s #times %.4g", type.c_str(), p.sim_scale);
        if (type == p.sim_curve) lab += Form(" (fit to E #geq %g keV)", p.sim_min_energy);
        leg->AddEntry(g, lab, "l");
    }
    if (!e.Empty())
    {
        auto *line = new TGraph();
        for (double x = kPlotLo; x <= kPlotHi; x += 20.)
        {
            double v = Radware(x, e.params.data());
            if (isfinite(v)) line->AddPoint(x, v);
        }
        line->SetLineColor(kAzure + 2);
        line->SetLineWidth(2);
        line->Draw("L");
        leg->AddEntry(line, "RadWare fit", "l");
        for (double x : {e.data_lo, e.data_hi})
        {
            auto *l = new TLine(x, 0., x, ymax);
            l->SetLineStyle(2);
            l->SetLineColor(kGray + 2);
            l->Draw();
            if (x == e.data_lo) leg->AddEntry(l, Form("fitted data %.0f-%.0f keV", e.data_lo, e.data_hi), "l");
        }
    }
    // points by source
    const int colors[]  = {kBlue + 1, kRed + 1, kGreen + 2, kMagenta + 1, kOrange + 7, kCyan + 2};
    const int markers[] = {20, 21, 22, 23, 33, 34};
    int k               = 0;
    for (auto &[source, curve] : p.absolute)
    {
        auto *g = new TGraphErrors(curve.size());
        for (size_t i = 0; i < curve.size(); i++)
        {
            g->SetPoint(i, curve[i].e, curve[i].v);
            g->SetPointError(i, curve[i].de, curve[i].dv);
        }
        g->SetMarkerColor(colors[k % 6]);
        g->SetLineColor(colors[k % 6]);
        g->SetMarkerStyle(markers[k % 6]);
        g->SetMarkerSize(0.9);
        g->Draw("P");
        leg->AddEntry(g, source.c_str(), "pe");
        k++;
    }
    leg->Draw();
    c->RedrawAxis();
    c->Modified();
    c->Update();
    return c;
}
