/********************************************************************************
 *   Beam flux of a run drawn over a spectrum (see CXFluxOverlay.h)             *
 *                                                                              *
 *   This software is governed by the CeCILL-B license under French law.       *
 ********************************************************************************/

#include "CXFluxOverlay.h"

#include <algorithm>
#include <cmath>

#include "TGaxis.h"
#include "TH1.h"
#include "TLatex.h"
#include "TVirtualPad.h"

using namespace std;

const char *CXFluxOverlay::kName = "cx_flux_overlay";

CXFluxOverlay::CXFluxOverlay(TH1 *g, const char *label, Color_t color) : TNamed(kName, label), fLabel(label)
{
    if (g)
        for (int i = 1; i <= g->GetNbinsX(); i++)
        {
            if (fEdges.empty()) fEdges.push_back(g->GetXaxis()->GetBinLowEdge(i));
            fEdges.push_back(g->GetXaxis()->GetBinUpEdge(i));
            fValues.push_back(g->GetBinContent(i));
        }
    SetLineColor(color);
    SetLineWidth(2);
    // beam energy range: where the flux is at least 1 % of its maximum (+-3 sigma for a Gaussian), so a
    // faint tail of a measured profile does not reach the low-energy peaks
    for (double v : fValues) fMax = max(fMax, v);
    bool first = true;
    for (size_t i = 0; i < fValues.size(); i++)
        if (fMax > 0. && fValues[i] >= 0.01 * fMax)
        {
            if (first) fBeamLow = fEdges[i], first = false;
            fBeamHigh = fEdges[i + 1];
        }
}

TH1 *CXFluxOverlay::SpectrumOfPad() const
{
    if (gPad == nullptr || gPad->GetListOfPrimitives() == nullptr) return nullptr;
    for (TObject *o : *gPad->GetListOfPrimitives())
        if (o->InheritsFrom(TH1::Class()) && static_cast<TH1 *>(o)->GetDimension() == 1) return static_cast<TH1 *>(o);
    return nullptr;
}

void CXFluxOverlay::Paint(Option_t *)
{
    if (gPad == nullptr || fValues.empty()) return;
    // current frame, in pad coordinates (log10 on a log axis)
    const bool logx = gPad->GetLogx(), logy = gPad->GetLogy();
    const double px0 = gPad->GetUxmin(), px1 = gPad->GetUxmax();
    const double py0 = gPad->GetUymin(), py1 = gPad->GetUymax();
    const double ux0 = logx ? pow(10., px0) : px0, ux1 = logx ? pow(10., px1) : px1;

    // anything of the flux in the visible energy range?
    double fvis = 0.;
    for (size_t i = 0; i < fValues.size(); i++)
        if (fEdges[i + 1] > ux0 && fEdges[i] < ux1) fvis = max(fvis, fValues[i]);

    TLatex text(1. - gPad->GetRightMargin() - 0.06, 1. - gPad->GetTopMargin() - 0.04,
                fvis > 0. ? fLabel.Data() : Form("%s: outside the shown range", fLabel.Data()));
    text.SetNDC();
    text.SetTextAlign(32);
    text.SetTextSize(0.035);
    text.SetTextFont(42);
    text.SetTextColor(GetLineColor());
    text.Paint();
    if (!(fvis > 0.)) return;

    // fixed scale, in the units of the histogram below: the flux maximum is drawn at 1.25x the tallest bin
    // of the histogram in the beam energy range, so the overlay zooms and changes scale like the data
    double scale = OverlayScale(SpectrumOfPad());
    // no histogram (or empty in the beam range): the visible maximum at 85 % of the frame height
    if (!(scale > 0.))
    {
        const double peak = py0 + 0.85 * (py1 - py0);
        scale = logy ? pow(10., peak) / fvis : (peak - max(py0, 0.)) / fvis;
    }
    double wmin = (logy ? pow(10., py0) : py0) / scale;
    double wmax = (logy ? pow(10., py1) : py1) / scale;

    auto ypad = [&](double v) {
        double y = logy ? (v > 0. ? log10(scale * v) : py0) : scale * max(v, 0.);
        return min(max(y, py0), py1);
    };
    auto xpad = [&](double x) { return logx ? log10(x) : x; };

    // step line, clipped to the frame
    vector<double> xs, ys;
    for (size_t i = 0; i < fValues.size(); i++)
    {
        double lo = max(fEdges[i], ux0), hi = min(fEdges[i + 1], ux1);
        if (!(hi > lo) || (logx && lo <= 0.)) continue;
        double y = ypad(fValues[i]);
        xs.push_back(xpad(lo)), ys.push_back(y);
        xs.push_back(xpad(hi)), ys.push_back(y);
    }
    if (xs.size() >= 2)
    {
        TAttLine::Modify();
        gPad->PaintPolyLine((Int_t)xs.size(), xs.data(), ys.data());
    }

    // axis of the flux on the right edge of the frame: ticks into the plot, labels just outside
    TGaxis axis;
    axis.SetLineColor(GetLineColor());
    axis.SetLabelColor(GetLineColor());
    axis.SetLabelSize(0.03);
    axis.SetLabelOffset(0.012);
    axis.SetLabelFont(42);
    Int_t ndiv = 505;
    axis.PaintAxis(px1, py0, px1, py1, wmin, wmax, ndiv, logy ? "+LG" : "+L");
}

double CXFluxOverlay::OverlayScale(TH1 *h) const
{
    if (h == nullptr || !(fMax > 0.)) return 0.;
    double hmax = 0.;
    for (int b = 1; b <= h->GetNbinsX(); b++)
    {
        double c = h->GetXaxis()->GetBinCenter(b);
        if (c >= fBeamLow && c <= fBeamHigh) hmax = max(hmax, h->GetBinContent(b));
    }
    return hmax > 0. ? 1.25 * hmax / fMax : 0.;
}

void CXFluxOverlay::PreparePad(TVirtualPad *pad)
{
    if (pad == nullptr) return;
    fSavedRightMargin = pad->GetRightMargin();
    if (fSavedRightMargin < 0.075) pad->SetRightMargin(0.075);
    // the flux peak (1.25x the tallest bin in the beam range) can be above the automatic y range:
    // raise the shown maximum of the histogram just enough (restored by RestorePad)
    TVirtualPad *save = gPad;
    pad->cd();
    TH1 *h = SpectrumOfPad();
    if (save) save->cd();
    if (double scale = OverlayScale(h); scale > 0.)
    {
        fSavedMaximum = h->GetMaximumStored();
        double need   = 1.08 * scale * fMax;
        if (need > h->GetMaximum()) h->SetMaximum(need);
    }
}

void CXFluxOverlay::RestorePad(TVirtualPad *pad)
{
    if (pad == nullptr) return;
    if (fSavedRightMargin >= 0.) pad->SetRightMargin(fSavedRightMargin);
    TVirtualPad *save = gPad;
    pad->cd();
    TH1 *h = SpectrumOfPad();
    if (save) save->cd();
    if (h && fSavedMaximum > -1e300) h->SetMaximum(fSavedMaximum);
}

ClassImp(CXFluxOverlay)
