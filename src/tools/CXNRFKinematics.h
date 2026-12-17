/********************************************************************************
 *   Recoil and Doppler kinematics for nuclear resonance fluorescence (NRF)     *
 *                                                                              *
 *   All energies are in keV, Mc2 is the rest energy of the target nucleus in   *
 *   its ground state (keV). cosTheta is the cosine of the angle between the    *
 *   emitted gamma ray and the beam direction (+z).                             *
 *                                                                              *
 *   This software is governed by the CeCILL-B license under French law.       *
 ********************************************************************************/

#ifndef CXNRFKinematics_H
#define CXNRFKinematics_H

namespace CXNRF
{
    constexpr double kAtomicMassUnit_keV = 931494.10242;
    constexpr double kElectronMass_keV   = 510.99895;

    /// Photon energy needed to excite a nucleus at rest from its ground state to the level El:
    /// E_in = El + El^2 / (2 Mc2)
    double ExcitationPhotonEnergy(double El, double Mc2);

    /// Exact energy of the gamma ray emitted at cosTheta, for a nucleus excited from the ground state
    /// to El by the beam that decays directly back to the ground state.
    double GammaEnergyGS(double El, double cosTheta, double Mc2);

    /// Exact inverse of GammaEnergyGS: level energy from the measured gamma-ray energy.
    double LevelEnergyGS(double Egamma, double cosTheta, double Mc2);

    /// Energy of the gamma ray emitted at cosTheta by the decay Ei -> Ef.
    /// The nucleus carries the momentum of the beam photon that excited the level Ex
    /// (Ex < 0: the decaying level itself was excited by the beam, Ex = Ei).
    /// For Ef = 0 and Ex = Ei this is identical to GammaEnergyGS.
    double GammaEnergy(double Ei, double Ef, double cosTheta, double Mc2, double Ex = -1.);

    /// Inverse of GammaEnergy: energy of the decaying level Ei from the measured gamma-ray energy,
    /// for a given final level Ef (Ex < 0: the decaying level was excited by the beam).
    double InitialLevelEnergy(double Egamma, double Ef, double cosTheta, double Mc2, double Ex = -1.);

    /// Energy at cosTheta of a gamma line whose energy for a nucleus at rest is Erest (emission recoil included, as
    /// in ENSDF), emitted by a nucleus carrying the momentum of the beam photon that excited the level Ex.
    /// Ex < 0: the line is the ground-state decay of the level the beam excited (exact, = GammaEnergyGS).
    /// For a cascade line (Ex given) the decaying level is taken as Ex in the nucleus energy: the error is ~1e-8.
    double LineEnergy(double Erest, double cosTheta, double Mc2, double Ex = -1.);
} // namespace CXNRF

#endif
