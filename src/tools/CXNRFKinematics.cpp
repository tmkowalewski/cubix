/********************************************************************************
 *   Recoil and Doppler kinematics for nuclear resonance fluorescence (NRF)     *
 *                                                                              *
 *   Derivation (T. Kowalewski, "NRF Recoil Correction"): conservation of the   *
 *   4-momentum for the absorption of a photon E_in by a nucleus at rest and    *
 *   the emission of a photon E_gamma by the moving excited nucleus.            *
 *                                                                              *
 *   General decay Ei -> Ef of a nucleus moving with momentum P (P c = E_in of  *
 *   the photon that excited the level Ex):                                     *
 *     (Mc2+Ei)^2 - (Mc2+Ef)^2 = 2 E_gamma (E_N - P c cos(theta))               *
 *     E_N = sqrt((Mc2+Ei)^2 + (P c)^2)                                         *
 *   For Ex = Ei, E_N = Mc2 + E_in and the boxed expressions of the derivation  *
 *   are recovered. For a cascade the momentum of the nucleus also changes with *
 *   the previous emission, whose direction averages out for an angular         *
 *   distribution symmetric about 90 degrees (only the peak width is affected). *
 *                                                                              *
 *   This software is governed by the CeCILL-B license under French law.       *
 ********************************************************************************/

#include "CXNRFKinematics.h"

#include <cmath>

namespace CXNRF
{

double ExcitationPhotonEnergy(double El, double Mc2)
{ return El + 0.5 * El * El / Mc2; }

double GammaEnergyGS(double El, double cosTheta, double Mc2)
{
    double el = El / Mc2;
    double ein = el + 0.5 * el * el;
    return Mc2 * ein / (1. + ein * (1. - cosTheta));
}

double LevelEnergyGS(double Egamma, double cosTheta, double Mc2)
{
    double eg = Egamma / Mc2;
    return Mc2 * (std::sqrt((1. + eg * (1. + cosTheta)) / (1. - eg * (1. - cosTheta))) - 1.);
}

namespace
{
    // 2 (E_N - P c cos(theta)) for a nucleus in the level Ei carrying the momentum of the photon that excited Ex
    double Denominator(double Ei, double Ex, double cosTheta, double Mc2)
    {
        double Pc = ExcitationPhotonEnergy(Ex, Mc2);
        double EN = std::sqrt((Mc2 + Ei) * (Mc2 + Ei) + Pc * Pc);
        return 2. * (EN - Pc * cosTheta);
    }
} // namespace

double GammaEnergy(double Ei, double Ef, double cosTheta, double Mc2, double Ex)
{
    if (Ex < 0.) Ex = Ei;
    // (Mc2+Ei)^2 - (Mc2+Ef)^2 written without cancellation
    double num = (Ei - Ef) * (2. * Mc2 + Ei + Ef);
    return num / Denominator(Ei, Ex, cosTheta, Mc2);
}

double InitialLevelEnergy(double Egamma, double Ef, double cosTheta, double Mc2, double Ex)
{
    bool direct = (Ex < 0.);
    double Ei = Ef + Egamma; // start without correction: the correction is ~1e-4 relative
    double a  = Mc2 + Ef;
    for (int iter = 0; iter < 50; iter++)
    {
        double R = Egamma * Denominator(Ei, direct ? Ei : Ex, cosTheta, Mc2);
        // D (2 a + D) = R  ->  D = R / (a + sqrt(a^2 + R)), numerically stable form of -a + sqrt(a^2+R)
        double D     = R / (a + std::sqrt(a * a + R));
        double newEi = Ef + D;
        if (std::fabs(newEi - Ei) < 1e-10) return newEi;
        Ei = newEi;
    }
    return Ei;
}

double LineEnergy(double Erest, double cosTheta, double Mc2, double Ex)
{
    // level of a ground-state decay with this energy at rest (photon momentum 0: Ex = 0 in Denominator)
    if (Ex < 0.) Ex = InitialLevelEnergy(Erest, 0., cosTheta, Mc2, 0.);
    // E(theta) (E_N - Pc cos) = E_rest (Mc2 + Ei): the numerator (Mc2+Ei)^2 - (Mc2+Ef)^2 is the same
    return Erest * 2. * (Mc2 + Ex) / Denominator(Ex, Ex, cosTheta, Mc2);
}

} // namespace CXNRF
