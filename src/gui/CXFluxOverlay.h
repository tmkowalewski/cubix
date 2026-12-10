/********************************************************************************
 *   Beam flux (gammas per keV) of a run drawn over a spectrum, at a fixed     *
 *   scale: its maximum at 1.25x the tallest bin of the spectrum in the beam    *
 *   energy range. Own axis on the right of the frame (ticks in, labels out)    *
 *                                                                              *
 *   This software is governed by the CeCILL-B license under French law.       *
 ********************************************************************************/

#ifndef CXFluxOverlay_H
#define CXFluxOverlay_H

#include "TAttLine.h"
#include "TNamed.h"

#include <vector>

class TH1;
class TVirtualPad;

class CXFluxOverlay : public TNamed, public TAttLine
{
    std::vector<double> fEdges;  ///< bin edges (keV)
    std::vector<double> fValues; ///< gammas per keV
    TString fLabel;              ///< text at the top right of the frame
    Double_t fSavedRightMargin = -1.; ///< right margin of the pad before the overlay (room for the axis labels)
    Double_t fMax      = 0.;          ///< largest flux value
    Double_t fBeamLow  = 0.;          ///< beam energy range: flux >= 1 % of fMax (keV)
    Double_t fBeamHigh = 0.;

    Double_t fSavedMaximum = -1e301;  ///< shown maximum of the histogram before the overlay (-1111: automatic)

    TH1 *SpectrumOfPad() const;          ///< first 1D histogram drawn in gPad
    double OverlayScale(TH1 *h) const;   ///< drawn = scale * flux (0: no usable histogram)

  public:
    static const char *kName; ///< "cx_flux_overlay"

    CXFluxOverlay() = default;
    //! Copies the bins of gamma_per_keV; label: e.g. "Beam flux, run 6.77 MeV (#gamma/keV)"
    CXFluxOverlay(TH1 *gamma_per_keV, const char *label, Color_t color);
    ~CXFluxOverlay() override = default;

    //! Widens the right margin of the pad for the axis labels and raises the histogram's shown maximum
    //! to the overlay's peak if needed (both restored by RestorePad)
    void PreparePad(TVirtualPad *pad);
    void RestorePad(TVirtualPad *pad);

    //! Not pickable: the histogram below stays the selected object
    Int_t DistancetoPrimitive(Int_t, Int_t) override { return 9999; }
    void Paint(Option_t *option = "") override;

    ClassDefOverride(CXFluxOverlay, 2);
};

#endif
