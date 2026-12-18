# cubix Analysis Suite

The Analysis Suite collects the peak fits of an NRF experiment in one place:

- several beam-energy runs
- several detectors or detector pairs
- a level scheme with ground-state and cascade transitions

Each peak fitted with the 1D peak fitter can be saved in the suite and assigned to a transition or to a known background or calibration line. The suite stores everything needed to reproduce the fit. The same γ ray seen in another detector group or run is stored as another fit of the same transition. The suite then calculates level and transition energies from all fits, correcting each one for recoil and Doppler shift.

One suite holds every nucleus of the experiment (⁷⁰Ge, the ¹⁶O of a GeO₂ target, the ¹¹B of the flux target…), each with its own level scheme.

---

## Contents

1. [Concepts](#1-concepts)
2. [Opening the suite tab](#2-opening-the-suite-tab)
3. [Creating and opening a suite](#3-creating-and-opening-a-suite)
4. [Runs and detectors](#4-runs-and-detectors)
5. [Saving fits](#5-saving-fits)
6. [Nuclei and level schemes](#6-nuclei-and-level-schemes)
7. [Peak types and lines](#7-peak-types-and-lines)
8. [Spectrum markers](#8-spectrum-markers)
9. [Browsing, editing and refitting](#9-browsing-editing-and-refitting)
10. [Coverage plot](#10-coverage-plot)
11. [Energies and the recoil + Doppler correction](#11-energies-and-the-recoil--doppler-correction)
12. [Beam flux](#12-beam-flux)
13. [Targets and areal density](#13-targets-and-areal-density)
14. [Suite settings and naming rules](#14-suite-settings-and-naming-rules)
15. [Files on disk](#15-files-on-disk)
16. [Limitations](#16-limitations)
17. [Feature status](#17-feature-status)

---

## 1. Concepts

| Object | What it is |
|---|---|
| **Suite** | One experiment: its nuclei, settings, runs, detectors, targets, background lines and all fits. |
| **Nucleus** | A nucleus whose γ rays are studied (`70Ge`, `16O`, `11B`): its nuclear mass (shown and entered in atomic mass units, u) and its own level scheme. Its levels and transitions are only marked and suggested in the runs whose target holds that isotope ([§6](#6-nuclei-and-level-schemes)). |
| **Run** | One beam-energy setting: a name, the beam energy, an optional beam FWHM, the ROOT files used, the target in the beam, notes, and optionally its beam flux ([§12](#12-beam-flux)). |
| **Target** | A physical target disc: diameter, mass, chemical composition and isotopic composition, each with an uncertainty. It gives the areal density of an isotope of interest ([§13](#13-targets-and-areal-density)). |
| **Detector** | One detector (e.g. `C1`, `B3`) and its position: θ (polar angle to the beam axis), φ (azimuth) and an optional distance. |
| **Detector group** | The detectors summed in one histogram, e.g. `C1+C5` for `c1c5_abE`. A single detector is a group of one. |
| **Level** | A level of one nucleus: energy, uncertainty, J^π, a tentative flag and notes, plus optionally the ENSDF adopted level it corresponds to. Each nucleus's ground state (0 keV) is created with the nucleus. |
| **Transition** | A γ decay from an initial level to a final level of the same nucleus, with an optional multipolarity. Its energy comes from its fits. |
| **Background line** | A γ line emitted at rest that isn't a transition of a suite nucleus: room background (⁴⁰K, ²⁰⁸Tl…), a calibration source. It can appear in every run. It has a name, an energy, a kind (background, calibration, other) and can be hidden from the spectrum markers. A γ ray of a nucleus excited by the beam (¹⁶O in GeO₂, ¹¹B) is a transition of that nucleus instead. |
| **Fit** | One fitted peak: the run, the detector group, the source histogram and file, every peak parameter and the complete fit settings. It has a **peak type** (full-energy, single escape, double escape, sum, other) and belongs to one transition, to one line, or is *unassigned*. |

**Frame:** the HIγS beam travels along **+z** and is linearly polarized. **φ = 0** is the **+x** axis, where detector 1 sits (to the right when looking upstream).

---

## 2. Opening the suite tab

**View → Analysis suite** opens the *Analysis Suite* tab in the tools panel, next to the WS Manager.

cubix reopens the last suite at launch:
- The suite open when cubix last quit is reopened. Its path is kept in `~/.cubix_last_suite`, written when a suite is opened or created.
- **Close** forgets it, so a suite you closed stays closed at the next launch.
- If the remembered suite was moved or deleted, cubix prints a warning and forgets it.

To open a fixed suite instead, add this line to `.cubixrc`; it takes precedence over the remembered one:

```
Default_Suite /path/to/MySuite/suite.json
```

The default is `None`. The path may also be the suite's folder.

To turn off reopening the last suite, add `Reopen_Last_Suite false` to `.cubixrc`.

The file and histograms that were open are restored too, but that is a separate setting, `Restore_Session` (see [Interface.md](Interface.md)).

---

## 3. Creating and opening a suite

The *Analysis suite* box has four buttons:

- **New**: creates a suite. It asks for:
  - **Suite name**: the name of the folder that will be created.
  - **Parent folder**: where that folder is created.
  - **Nuclei**, e.g. `70Ge, 16O`. Add more later with **+ Nucleus** ([§6](#6-nuclei-and-level-schemes)). Each mass comes from the tkn database as `A·u + Δ − Z·mₑ`, i.e. the atomic mass minus the electron masses. For example, 70Ge gives 69.9066940 u (the atomic mass is 69.9242 u). For a nucleus cubix doesn't know, A·u is used: set the right mass with right-click → **Edit nucleus…**.
- **Open**: opens an existing `suite.json`.
- **Close**: closes the suite. The suite is saved after every change, so closing doesn't lose anything.
- **Settings**: opens the suite settings (see [§14](#14-suite-settings-and-naming-rules)).

Only one suite is open at a time. When no suite is open, **Save fit result** in the Peak Fitter behaves as it always has.

---

## 4. Runs and detectors

Runs and detectors are usually created on the fly while you save fits (see [§5](#5-saving-fits)). You can also add them by hand with **+ Run** and **+ Detector**, or from the right-click menu of the *Runs* and *Detectors* folders.

### Run

| Field | Meaning |
|---|---|
| Name | Free text, e.g. `6.77MeV`. |
| Beam energy (keV) | Used to recognize which run a file belongs to. |
| Beam FWHM (keV) | 0 if unknown (then a percentage of the beam energy from the settings is used). Without a beam shape in the run's flux, the beam is a Gaussian of this FWHM when deciding which levels it excites ([§8](#8-spectrum-markers)). |
| Histogram file of the run (ROOT) | The run's main histogram file; **Browse…** picks it. A new run proposes the file open in the file list. |
| Target | The target in the beam during the run, chosen from the suite's targets ([§13](#13-targets-and-areal-density)), or `<none>`. A new run proposes the target when the suite has only one. |
| Notes | Free text. |

The chosen file becomes the run's first file. The list of ROOT files that belong to a run also grows automatically as you save fits from them.

### Detector

| Field | Meaning |
|---|---|
| Name | Upper case, e.g. `C1`. Renaming a detector also updates every fit that uses it, and keeps its efficiency, reference rate and live times. |
| Theta (deg) | Polar angle to the beam axis +z, in [0, 180]. |
| Phi (deg) | Azimuth measured from +x. |
| Distance (cm) | 0 if unknown. Stored for later use. |
| Live time: 1460.82 keV rate in the background runs (counts/s) | Reference rate of the live-time line in this detector, with its error. 0: not set. See [Live time](#live-time). |
| Notes | Free text. |

The θ of each detector drives the Doppler correction: a detector group uses the **mean cos θ** of its detectors.

The φ angles will be used by the polarization asymmetries in Phase 2.

A detector that is still used by a fit cannot be deleted.

### Detector efficiency

Each detector can hold its **full-energy add-back efficiency** ε(E), a RadWare function fitted to its absolute efficiencies. The absolute efficiencies come from the CSV files of the efficiency toolkit (`70Ge/efficiency_calibration/EfficiencyToolkit`), and cubix computes them exactly as the toolkit does. Right-click a detector and choose **Efficiency…**. The window isn't modal, so its plots stay usable while it is open.

**Source data and simulation.** One set of files serves every detector:

| File | Columns |
|---|---|
| Raw counts | `Gamma Energy (keV)`, `Energy Unc. (keV)`, `BR`, `BR Unc.`, `Intensity (%)`, `σ(I) (%)`, `Source`, then a column per detector with its `<detector> Unc.` (blank: no measurement) |
| Simulation | `energy`, `detector`, `area_type` (`addback`, `sum`; `single` for CeBr), `area`, `error`, `efficiency`, `efficiency_error` |
| Source exposures | `source`, `activity_bq`, `activity_uncertainty_bq`, `elapsed_time_s`, `live_fraction`, `live_fraction_uncertainty`, `status` (`measured`, `example`, or `normalize`) |
| Capsules (optional) | `source`, `material`, `density_g_cm3`, `radius_cm`, `thickness_cm`, `axis_theta_deg`, `axis_phi_deg` |
| Attenuation coefficients (optional, with the capsules) | `material`, `energy_keV`, `mass_attenuation_cm2_g` |

**Import** reads them into the suite, with the toolkit's checks; an error names the file and line. The suite keeps the data, so the files aren't needed afterwards. Importing again replaces the data; the fits stay until you refit.

**Absolute efficiencies** of a detector, as in the toolkit:

1. Each line's counts are divided by its emission probability: y = N / p, with σ_y = y √((σ_N/N)² + (σ_p/p)²).
2. With capsules, y is divided by the capsule transmission T = exp(−μ ρ L). μ is interpolated log-log in the coefficient table. L is the path of the central ray from the source point out of the capsule cylinder, toward the detector's θ, φ. Those angles come from the suite's detectors, not from a positions file.
3. Sources with `measured` (or `example`) status are divided by their decays A t f_live, with the activity and live-fraction errors added in quadrature.
4. A `normalize` source (152Eu) is scaled to the measured sources. The scale is the inverse-variance weighted mean of log(ε_measured / y) over its points that fall inside a measured source's energy range, with the measured curve interpolated log-log.

**Simulation.** The add-back simulation (the single one for a CeBr) is scaled to the absolute points by weighted least squares: s = Σ w ε y_sim / Σ w y_sim², with w = 1/σ_ε². Only points **at or above the energy you set** are used: 1000 keV by default, so the high-energy shape follows the data where the simulation matters. 0 uses every point, as the toolkit does. Changing the energy recomputes the scale.

**RadWare fit.** ε(E) = exp{[(A + B x + C x²)^−G + (D + E y + F y²)^−G]^(−1/G)} / scale, with x = ln(E/100 keV) and y = ln(E/1000 keV). C = 0 and G (default 20) are fixed. The scale is fixed too: 10000 / largest efficiency, or a value you give.

- **Least squares** fits as the toolkit does. B starts from 0.5, 1, 2.5 and 5, each both free and staged (B fixed first, then freed), unless you fix B. The fit kept is the lowest-χ² one with a usable covariance and both branches positive up to max(highest point, 8 MeV). If none passes, the lowest χ² of all is kept with a warning.
- **Bayesian (least squares + MCMC)**, the default, then samples the posterior from the least-squares result with the suite's MCMC sampler: flat priors, χ² likelihood on the point errors, seed fixed. When fewer than 15 % of the steps are accepted, the chain is run again (up to twice) with the covariance of the previous chain as the proposal. An acceptance outside 0.1–0.7 adds a warning. ε uses the posterior means.
- **Fit** fits this detector; **Fit all detectors** fits every suite detector that has a raw-counts column, and lists each χ²/ndf, acceptance and warning. **Show MCMC plots** shows the traces and posteriors of this detector's last Bayesian fit. **Remove fit** deletes this detector's fit.
- The 1σ band (credible band of the MCMC, or the covariance band of least squares) is stored from 200 keV to 10 MeV. **Evaluate** gives ε ± σ at the energy you type, σ being half the band's width there. Values outside the fitted data's energy range are flagged as **extrapolated**.

The text box shows the data, this detector's absolute points by source (with the normalization factor, the capsule path and the transmissions), the simulation scale and the fit. **Plot** draws, from 200 keV to 10 MeV, the absolute points by source, the scaled add-back (solid) and sum (dashed) simulations, and the fit with its band and the fitted range marked.

**OK** keeps the data, the settings and the fits changed in the window; **Cancel** forgets them.

Fits imported as a TF1 with an earlier cubix (e.g. from the toolkit's `all_options.root`) are kept as least-squares fits, with their covariance and a note saying where they came from.

A detector with an efficiency shows `(efficiency)` in the tree, and its details show the fit's summary. The efficiency isn't used anywhere else yet: efficiency-corrected yields will use it.

With few points, or points over a short energy range, nothing constrains the RadWare high-energy branch. B1 of the 70Ge array, for example, has only 56Co points from 788 to 3612 keV. The extrapolated efficiency then depends on the fit and its band is unreliable: compare it with the scaled simulation.

### Live time

The live fraction of each detector in a run comes from the room-background line of 40K at 1460.82 keV. That line's rate does not depend on the beam, so its rate in a run, compared with its rate in the background runs, measures the detector's live fraction:

f_L = (A / t) / R_bkg, σ_f = f_L √((σ_A/A)² + (σ_R/R_bkg)²)

- **A** is the area of the 1460 keV peak fitted in the run's spectrum of that detector. Fit the peak and save it as the 40K background line, with peak type *full-energy* and that single detector. Fits of detector sums and excluded fits are ignored. When a run and detector have several such fits, the latest is used, with a warning.
- **t** is the run time, the one the beam flux uses. It is read from the file's `run_info/run_time` when the run has none yet, or entered in **Beam flux…**. It is treated as exact.
- **R_bkg** is the detector's reference rate, entered in **Edit detector…** with its error: the rate of the same line in your background runs.

Right-click a run and choose **Live time…**. The window lists every detector:
- the 1460 keV fit used (area and fit number);
- its rate;
- the reference rate;
- the live fraction from the fit;
- an **Override** with its error, which replaces that live fraction for this run when you fill it in (between 0 and 1.5);
- the value **Used**, marked *fit* or *manual*.

Below the table, the window says why a value is missing (no fit, no run time, no reference rate). It also warns when a value is above 1. The window isn't modal:
- **Refresh** recomputes after you save new fits or change a reference rate;
- **Use the fits** clears the overrides of the detectors that have a value from a fit;
- **Clear overrides** clears them all;
- **OK** saves the overrides.

The run's details pane lists the live fraction used for each detector. The live times are stored and shown only for now: the live-time-corrected yields will use them. The line's energy is a suite setting ([§14](#14-suite-settings-and-naming-rules)); a fit counts when its background line is within 1 keV of it.

### Detector sums

Right-click a run and choose **Detector sums…** to sum the add-back spectra of any detectors of the suite into new spectra in the run's histogram file. It does what the `CreateCloverSymPairs()` macro (`CAAnalysisMacros.cpp`) does, but for the detectors you choose.

| Field | Meaning |
|---|---|
| Sums | The sums to make. `+` joins the detectors of one sum; `,`, `;` or a blank separates sums: `C1+C5, C3+C7, B1+B5, B2, B3`. A sum can have one detector or many (`C1+C3+C5+C7`). The label lists the suite's detectors. The field starts with the sums you made last time. |
| Runs | **this run**, or **every run of the suite**. |

How it works:

- Each detector is found by its y-bin label (`0: C1`) in the 2D histogram `addbackE` of any module directory of the file (`clover_cross`, `clover_back`, …). The detectors of one sum may come from different modules if their energy axes are the same (`C1+B2`).
- Every detector must be a detector of the suite. A detector that isn't, that isn't in the file, or that is in two modules stops the whole file: nothing is written to it.
- The sum of C1 and C5 is named `addbackE_C1+C5`, titled `C1+C5 Add-back`, and written to the folder `det_sums/` of each of the run's files. The default detector rule ([§14](#14-suite-settings-and-naming-rules)) reads `C1+C5` from that name, so fits saved from it get the right detectors.
- The bin contents and errors are the same as the macro's.
- Nothing else in the file is changed. Making a sum again replaces the older copy of that sum only.
- If the file is open in the file list, the list is reloaded so `det_sums/` shows.

---

## 5. Saving fits

1. Draw a histogram from the file list, as usual.
2. Fit one or more peaks with the 1D peak fitter.
3. Click **Save fit result**. While a suite is open, this opens the **Save in analysis suite** dialog instead of writing a text file.

The dialog fills in what it can work out:

- **Run**: the suite first looks for a run that already lists this file. If none does, it reads the beam energy from the file name (e.g. `70Ge_6.77MeV.cal.hists.root` → 6770 keV) and picks a run with that energy within 0.5 keV. Choose **\<new run\>** to create one; its beam energy is pre-filled from the file name.
- **Detectors**: read from the histogram name, e.g. `c1c5_abE` → `C1 C5`, `b3_abE` → `B3` and `addbackE_C1+C5` → `C1 C5`. You can edit the list, separating names with spaces or `+`.
- **One row per fitted peak**, each with:
  - a check box: untick it to skip that peak;
  - a **peak type**: full-energy, single-escape, double-escape, sum or other;
  - a **target list** of transitions and lines. They are sorted by how close the fitted centroid is to the target's *expected* position for these detectors, trying the full-energy peak and, for transitions already **identified** (they have a full-energy fit in any run), also the single-escape (−511 keV) and double-escape (−1022 keV) peaks. Lines are matched at their own energy only. Each entry shows the best match, e.g. `3314.00 (1) -> 0 (SE: −0.04 keV)`. Transitions from a level **above the top of the beam** of the run ([§8](#8-spectrum-markers)) are never listed: the beam cannot excite them. Neither are transitions of a nucleus the run's target does not hold. Transitions from a level the run's beam **populates** (excites or feeds, [§8](#8-spectrum-markers)) come first, with the background lines; the other ones follow, tagged `[level not populated in this run]`, so the pre-selected target (the first one within the tolerance) is a populated one when there is one. The same holds in **Peak type and assignment…**, except that a fit keeps its current target in the list.

    The best match within the tolerance (2 keV by default) is pre-selected, along with its peak type. The other choices are **unassigned**, **\<new transition…\>** and **\<new line…\>**.

Click **OK**. Then:

- Each detector the suite doesn't know yet asks for its position.
- **\<new transition…\>** asks for the initial and final levels (see [§6](#6-nuclei-and-level-schemes)). **\<new line…\>** asks for its name, energy and kind. For an escape peak, both start from the γ energy, i.e. the fitted position plus 511 or 1022 keV.
- **Duplicate guard:** if the same target already has a fit of the same peak type for this run and detector group, a dialog lists those fits and asks what to do:
  - **Yes**: replace the old fit. The replacement keeps the old fit's beam-excited level, excluded flag and notes, and its role as the transition's energy source.
  - **No**: keep both fits.
  - **Cancel**: skip this peak.

For each saved peak, the suite stores:

- the **fit**: centroid, area, efficiency-corrected area (when an efficiency is loaded), FWHM, tails and their errors; χ², ndf, p-value, validity; all fit parameters and errors; and every fitter setting (fixed or bound parameters, minimizer, background model, etc.);
- the **context**: date, workspace, run, detectors, histogram name, absolute file path and object path inside the file;
- a **snapshot** in `fits.root`: the fitted region of the histogram and the fit curves, so the fit can be shown even if the original file moves.

> **Note:** the source file of a histogram is recorded when it is read from the file list. A histogram drawn by an older cubix, or built in a macro, has no source: draw it again from the file list before saving.

---

## 6. Nuclei and level schemes

The tree's **Nuclei** folder lists the nuclei of the suite, e.g. `16O   (M = 15.990526 u, 3 levels, 2 transitions)`. Under each nucleus are its levels, under each level the transitions it decays by, and under each transition its fits.

### Nuclei

- **Add a nucleus:** **+ Nucleus**, or right-click the suite or the *Nuclei* folder → **Add nucleus…**, and give it as `16O`. Its mass comes from the tkn database and its ground state (with the ENSDF J^π) is created.
- **From a target:** when you save a target ([§13](#13-targets-and-areal-density)), the suite offers to add each of its isotopes making up at least 1 % of its element that isn't a nucleus yet, e.g. `16O` for GeO₂. Answer yes or no for each.
- **Right-click a nucleus** for **Add level of …**, **Edit nucleus…** (nuclear mass in u, notes) and **Delete**. Deleting a nucleus deletes its levels and transitions; their fits become unassigned. The last nucleus can't be deleted.

**Which nuclei a run sees.** A nucleus is *in* a run when the run's target holds that **isotope**: its element is in the target's composition and the isotope's abundance (given in the target's isotopic composition, or the natural one from tkn) is above 0. So ⁷⁰Ge and ¹⁶O are in a GeO₂ run, ¹¹B in a boron run, and a boron run shows no ⁷⁰Ge or ¹⁶O. A run without a target (or with an unknown run) sees every nucleus. Markers, branch markers, save-dialog suggestions and the new-transition dialog only use the nuclei in the run. The *Nuclei* folder's details list the targets holding each nucleus.

### ENSDF levels

The suite reads the **ENSDF Adopted Levels** of each nucleus from cubix's built-in tkn database. ENSDF levels appear as `ENSDF 1039.5060(90) keV 2+` in the level dialogs.

A level created from ENSDF gets:
- the ENSDF energy and uncertainty as its starting energy;
- the ENSDF J^π, unless you type one;
- the tentative flag, if ENSDF marks the level as uncertain;
- a link to the ENSDF level.

Once a level's energy comes from your fits, the details pane shows the difference from ENSDF, e.g. `this − ENSDF = +0.12(5) keV`. ENSDF levels already linked to a suite level, and the ground state, are left out of the lists so the same level can't be added twice. Levels with an unknown energy offset (`X+…`) are skipped.

### Levels

Create a level with **+ Level** (or right-click a nucleus → **Add level of …**). With a nucleus, or one of its levels or transitions, selected in the tree, **+ Level** only offers that nucleus; otherwise it offers all of them. Either:
- pick an **ENSDF adopted level** from the list; each entry starts with its nucleus, e.g. `16O: ENSDF 6129.89(4) keV 3-` (J^π is taken from ENSDF if you leave it empty), or
- leave the list on *\<none\>*, choose the nucleus, and type an energy and J^π.

A new transition can also create levels (see below). Right-click a level for:

- **Edit level…**:
  - **Energy from**: either *manual*, using the energy and uncertainty you type in, or *transition to X*, taking the energy from the fits of one of the level's transitions. That transition's corrected initial-level energy is used; its uncertainty is combined with the final level's.
  - **ENSDF reference level**: link the level to an ENSDF level, change the link, or remove it with *none*. Changing the link doesn't change the energy.
  - J^π, tentative flag, notes.
- **Add transition from this level…**
- **Delete level**: its transitions are deleted too, and their fits become unassigned.

### Transitions

A transition goes from an initial level to a final level of the same nucleus. **\<new transition…\>** in the save dialog offers one combined list over the nuclei in the fit's run (all nuclei when the run is unknown). Every entry starts with its nucleus:

- **Initial level**: one of
  - *`16O: <new level from this peak>`*, one per nucleus: its energy is computed from the fitted γ energy with the recoil correction for that nucleus's mass;
  - an existing suite level, e.g. `70Ge: 1039.51 keV 2+ [#1]`;
  - an **ENSDF level**. These are sorted, across all the nuclei, by how well the fitted γ connects them to a level already in the suite. Each label shows the mismatch and the final level, e.g. `16O: ENSDF 6129.89(4) keV 3-  (+0.21 keV to 16O 0 (0+))`. ENSDF levels above the top of the beam of the fit's run ([§8](#8-spectrum-markers)) are not suggested (they stay available as final levels).

  When the best ENSDF match is within the suggestion tolerance (2 keV by default), it is preselected together with its final level. A new or ENSDF initial level takes its energy from this transition's fits.
- **Final level**: an existing suite level or an ENSDF level. An ENSDF final level is added to the suite with its ENSDF energy (manual).

The initial and final levels must belong to the same nucleus. If that transition already exists, the existing one is used. From a level's right-click menu (**Add transition from this level…**) only its own nucleus is offered.

Right-click a transition for:

- **Edit transition…**: energy source, multipolarity, notes.
- **Energy: weighted mean of the fits**: the default.
- **Delete transition**: its fits become unassigned.

The fit currently used as the energy source is marked with `*` in the tree.

### Energy source of a transition

You choose for each transition:

- **Weighted mean of the fits**: every fit that isn't excluded contributes, weighted by 1/σ². The details pane shows the number of fits used and χ²ν.
- **One specific fit**: right-click the fit → **Use this fit for the transition energy**, or pick it in *Edit transition…*.

See [§11](#11-energies-and-the-recoil--doppler-correction) for how the fits are combined.

---

## 7. Peak types and lines

### Peak types

| Type | Tag in the tree | Position | Used for energies |
|---|---|---|---|
| full-energy | | E_γ | yes: the weighted mean |
| single-escape | `[SE]` | E_γ − 511.00 keV | can be chosen as the single energy source of a transition |
| double-escape | `[DE]` | E_γ − 1022.00 keV | can be chosen as the single energy source of a transition |
| sum | `[sum]` | | no |
| other | `[other]` | | no |

Escape and sum peaks are attached to the transition (or line) they come from, so they are never mistaken for a new γ ray. Only **full-energy** fits enter a transition's weighted mean and the coverage plot. An escape fit can still be picked with **Use this fit for the transition energy**; its γ energy is then the fitted position plus 511 or 1022 keV. Escape peaks are only suggested and marked above the pair-production threshold (1022 keV).

To change a fit's type or target later, right-click it → **Peak type and assignment…**. The duplicate guard also applies there: **Yes** deletes the other fits of the same target, type, run and detectors.

### Background lines

The **Background Lines** folder lists the lines emitted **at rest**: room background, calibration sources and any other line that isn't a γ ray of a beam-excited nucleus. They can appear in every run and are marked and suggested at their energy in every detector. A line's energy is the γ energy at rest, as in ENSDF (emission recoil included).

γ rays of a nucleus excited by the beam, like ¹⁶O in a GeO₂ target or ¹¹B in a boron flux target, are **transitions of that nucleus** ([§6](#6-nuclei-and-level-schemes)): they get the recoil and Doppler correction for their nucleus's mass and are only marked in runs whose target holds it.

Each line shows its fits, and its details give each fit's deviation (fitted position + escape energy − line energy) and their weighted mean. That mean is a quick check of the energy calibration.

A new suite starts with the 78 natural room-background lines seen in the background run (kind `background`; the notes give the decay chain):

| Source | Energies (keV) |
|---|---|
| annihilation | 510.999 |
| ²³⁵U | 185.7, 300.3 |
| ²⁰⁸Tl | 277.4, 583.187, 860.6, 2614.511; single escape of 2614.511 at 2103.512 (named `208Tl SE`) |
| ²¹²Pb / ²¹²Bi | 238.6 / 727.3, 1621.2 |
| ²¹⁴Pb | 242.0, 295.3, 352.1, 839.9 |
| ²¹⁴Bi | 609.312, 665.6, 768.4, 786.4, 806.6, 904.4, 934.2, 1120.287, 1155.1, 1208.1, 1238.1, 1281.2, 1377.7, 1385.3, 1401.9, 1408.0, 1509.6, 1539.1, 1544.2, 1583.8, 1594.8, 1600.0, 1661.8, 1684.0, 1693.4, 1729.6, 1764.494, 1839.5, 1847.4, 2118.5, 2204.1, 2293.5, 2447.7 |
| ²²⁸Ac | 209.3, 270.5, 328.5, 338.4, 463.1, 755.3, 782.1, 795.0, 830.4, 835.7, 911.204, 964.9, 969.0, 1496.3, 1588.2, 1630.9, 1638.3, 1936.8 |
| ²³⁴ᵐPa | 1001.1 |
| ⁴⁰K | 1460.820 |
| ²⁰⁷Pb | 2662.5 |
| unknown | 763.8, 772.3, 1486.1, 1501.9, 1513.1, 1580.5, 2707.0, 3054.3, 3197.8 |

The values with three decimals are NNDC energies with their uncertainties. The others are tabulated to 0.1 keV and carry a 0.05 keV rounding uncertainty: edit a line if you use it as a calibration point. The list is meant to be complete: escape peaks of lines are never marked or suggested, so the only background escape that was seen, the 2614.5 single escape, is a line of its own. Neutron-induced lines are not included; add the ones you need with **+ Line**.

- **Add a background line:** use **+ Line**, or right-click the folder → **Add background line…** and give a name, energy, uncertainty, kind (background, calibration or other) and notes.
- **Hide or show a line:** right-click it → **Hide Line** or **Show Line**. A hidden line is tagged `[hidden]` in the tree and gets no spectrum marker. It is still suggested in the save dialog, and its fits are kept.
- **Restore the common lines:** right-click the folder → **Add the common background lines** adds any that are missing. Lines within 0.5 keV of an existing line are skipped.
- **Edit or delete:** right-click a line. Deleting a line makes its fits unassigned.

---

## 8. Spectrum markers

The *Spectrum markers* box draws an arrow at the expected position of each peak on a 1D spectrum. For transitions, the position includes the recoil and Doppler shift for the detectors of the histogram; it uses the level energy measured so far, or the level's starting energy before any fit.

- **Transitions**: of the nuclei in the run, from the levels its beam populates (see *Which levels the beam populates* below), labelled with the nucleus, e.g. `70Ge 1040→0` or `11B 5020→2125`, in blue. The arrow sits where the histogram's detectors see the γ ray (recoil + Doppler for that nucleus); the label keeps the level energies.
- **SE/DE**: also mark the single- and double-escape peaks of the transitions already identified (a full-energy fit saved in any run), with dashed arrows labelled `SE …` and `DE …`. Unfitted transitions and lines get no escape markers.
- **Lines**: the background lines, labelled with the line name and the marker energy (e.g. `40K 1460.8`, `208Tl SE 2103.5`), in gray. Hidden lines are not marked. With all 78 default lines the full spectrum is crowded; zoom in, or hide the lines you do not need.
- **Green** marks a peak that already has a fit of that type for this run and detector group, so you can see at a glance what is left to fit.
- **Auto**: marks every 1D histogram as it is drawn. **Mark** marks the selected pad now; **Clear** removes the markers.

The markers reposition themselves above the data whenever the pad is redrawn, including after zooming or switching to a log scale. Markers drawn before a change of the suite (a fit saved or a transition added from another spectrum, a marker option changed) are redrawn when their canvas tab is brought to the front or their pad is clicked, so every marked spectrum shows the new transitions and the green state of the new fits. Hovering over one shows its target and expected energy in the status bar.

**Click a marker to fit its peak.** This removes the fits already on the pad, then fits the peak:
- If the suite already has a fit of this peak, preferably in the same detectors, its range, peak seeds (a multiplet included) and every fitter setting are reused, shifted to the expected position.
- Otherwise the fit uses the current fitter settings and a range of ±8 keV around the expected position. Change this half-width in the suite settings.

Then click **Save fit result**: the save dialog will have the target and type pre-selected. While you are defining a fit by hand (**New fit**), clicking a marker just places an arrow, as usual.

**Only what the run's target can give:** when the run of the histogram has a target, its spectrum is marked with the background lines and with the transitions and branches of the nuclei in the run ([§6](#6-nuclei-and-level-schemes)): ⁷⁰Ge and ¹⁶O on a GeO₂ run, ¹¹B on a boron run. The save dialog and **Peak type and assignment…** suggest the same set. When the run is unknown or has no target, every nucleus is marked.

**Which levels the beam populates.** When the run of the histogram (or the beam energy in its file name) is known, only the transitions from a **populated** level are marked, escapes included:

- A level is **excited** when the run's beam shape at the photon energy that excites it (the level energy plus the recoil, E + E²/2Mc²) is at least **5 % of the shape's maximum**. Change the threshold in the settings.
- A level is **fed** when a populated level decays to it: through a suite transition, or as the beam-excited (feeding) level of a fit ([§11](#11-energies-and-the-recoil--doppler-correction)). Fed levels are marked like excited ones; hovering over a marker tells which it is.
- A transition with a fit in this run is always marked, populated or not.

The beam shape is the one the run's flux uses ([§12](#12-beam-flux)): the measured shape within its range, or its fit when **Use: its fit** is chosen. Without a measured shape, it is a Gaussian of the run's FWHM (or of the default FWHM in the settings), centred on the beam energy. A histogram whose file only gives a beam energy, with no run, also gets that Gaussian. If the run's shape can't be used (file missing, stale fit), the Gaussian is used and a warning is printed once.

Example, ¹¹B runs at 6.77 and 7.23 MeV with their Horst unfoldings: at 7.23 MeV the 7285 keV level is excited (92 %), the 6741 and 6791 keV levels are not (0.6 % and 2.4 %), and the 5020, 4445 and 2125 keV levels are fed from 7285. So the 7.23 MeV spectra show 7285→0, 7285→4445, 7285→5020, 5020→0, 5020→2125, 4445→0 and 2125→0, but not 6741→0 or 6791→0.

The **top of the beam** is the highest energy where the shape still reaches the threshold. No background line above it is marked; transitions from a level above it are not suggested, and neither are ENSDF levels above it in the new-transition dialog. A level above it chosen in the branch combo gives a warning instead of markers.

When the run is unknown, every level counts as populated.

If the detectors of the histogram aren't defined in the suite, the transition markers are drawn without the Doppler shift (cos θ = 0) and a warning is printed.

### Branch markers (possible intermediate decays)

The second row of the box marks where a level *could* decay to a lower level that it has no transition to yet. Use it to look for weak branches. Turn on **Branches of** and choose which levels decay in the combo:

- **levels excited by the beam** (default): the levels of the run's nuclei that the histogram's run excites (beam shape at least the threshold, see above). Levels that are only fed are not included.
- **a single level**: pick it in the combo (entries start with the nucleus). While the combo is on a single level, clicking a level in the tree also selects it there.

The final levels are the levels of the same nucleus below the decaying one, except those it already has a transition to, and except levels the beam excites themselves: a decay between two beam-excited levels is too weak to see. Two checkboxes narrow or widen this:

- **ENSDF**: also the ENSDF adopted levels that aren't in the suite yet, drawn in magenta and labelled `(ENSDF)`. In a dense level scheme this adds many markers (over 100 for one 6.7 MeV level in ⁷⁰Ge), so use it with a single level and zoom in.
- **Jpi rule** (on by default): keep only decays possible as a dipole (E1/M1, no 0 → 0) or E2 (ΔJ = 2, same parity). A level with no or unparsable J^π is always kept; a list like `(1,2)+` is kept if any value fits.

Candidates are dotted orange arrows labelled `?70Ge 1708→1040`, at the energy with the recoil and Doppler correction for the histogram's detectors. They have no escape markers. Changing any of the options redraws the markers of the selected pad.

**Click a candidate to fit it** (±8 keV range, as for a marker without an earlier fit). In the save dialog, the peak is preset to **\<new transition…\>** when the fit lies within the suggestion tolerance of the candidate, and the new-transition dialog opens with the initial and final levels preselected. An ENSDF final level is added to the suite at that point. Once saved, the candidate becomes a normal transition marker. If the fit slides onto a different peak (e.g. a background line nearby), the usual suggestions take over instead.

---

## 9. Browsing, editing and refitting

Clicking an item shows its details in the pane below the tree. The tree keeps its open and selected items when it is refreshed.

| Item | Details shown |
|---|---|
| Suite | Nuclei with their mass in u (and Mc² in keV) and number of levels, folder, counts, correction on or off, naming rules |
| Nuclei folder | Each nucleus and the targets holding it, with the isotope's abundance |
| Nucleus | Mass, number of suite and ENSDF levels, targets holding it, notes |
| Run | Beam energy and FWHM, files, notes |
| Detector | θ, φ, distance, notes |
| Level | Energy ± error, J^π, energy source, ENSDF level and difference from it, transitions out (decays to) and in (fed by) |
| Transition | E_i − E_f, the initial-level energy from the fits, the energy source, and every fit with its type, measured position and deduced level energy |
| Line | Energy, kind, whether it is hidden, each fit's deviation from the line energy and their weighted mean |
| Fit | Run, detectors, ⟨cos θ⟩, histogram, file and object path, what it is a peak of (and its type), fit range, position, area, efficiency-corrected area, FWHM, χ²/ndf, p-value, the deduced level energy or the deviation from the line, the beam-excited level, workspace, notes |

### Fits

Right-click a fit for:

- **Show and refit** (or double-click the fit): reopens the original histogram (or the snapshot if the file is gone), zooms to the fit range, restores every fitter setting and seed (the fitting method included: a Bayesian fit is redone as a Bayesian fit, see [BayesianFitting.md](BayesianFitting.md)), and redoes the fit. Click **Save fit result** to replace the stored fit.
- **Use this fit for the transition energy**
- **Peak type and assignment…**: change the type, and assign the fit to a transition or line, reassign it, or unassign it (see [§7](#7-peak-types-and-lines)).
- **Beam-excited (feeding) level…**: needed for cascade γ rays (see [§11](#11-energies-and-the-recoil--doppler-correction)).
- **Exclude from the mean / Include in the mean**: excluded fits are kept, marked `[excl]`, and not used for energies.
- **Notes…**
- **Delete fit**

Fits not attached to any transition or line are listed under **Unassigned fits**.

### Runs and detectors

Right-click for **Edit…** and **Delete**; a detector's menu also has **Efficiency…** ([§4](#detector-efficiency)). Deleting a run also deletes its fits; the suite asks for confirmation first. **Double-click a run** to open its histogram file in the file list. The histograms open in the canvas tabs are switched to that run as well: each is replaced by the histogram with the same path in the run's file (for example `det_sums/addbackE_C1`), with the same draw option, zoom, line style and y range. The peak fits drawn on those pads are cleared, since they belonged to the old run, and suite markers are redrawn for the new run. The current tab is redrawn right away; the others are redrawn when you show them. Histograms with no counterpart in the new file, and those made in cubix (projections, sums), stay as they are. The terminal reports how many were replaced and how many were kept. A run's menu also has **Beam flux…**, **Plot flux** and **Overlay beam flux on the selected pad** ([§12](#12-beam-flux)), **Live time…** ([§4](#live-time)) and **Detector sums…** ([§4](#detector-sums)). The run's line in the tree and its details show its target.

---

## 10. Coverage plot

The *Coverage* box draws a table in a new **Coverage** canvas tab. Use it to see which fits are still missing. The first combo picks **All nuclei** or one nucleus; the rows are the transitions, labelled with their nucleus (`11B 5019.90 (3/2-) -> 0 (3/2-)`) and grouped by nucleus.

- **All runs**: transitions × runs. Each cell is the number of distinct detector groups with a fit.
- **One run**: transitions × detector groups for that run. Each cell is the number of fits.

Only full-energy fits that aren't excluded are counted.

---

## 11. Energies and the recoil + Doppler correction

The measured γ energy depends on the detector angle because the nucleus recoils after absorbing the beam photon. The suite therefore converts **each fit into an initial-level energy** using its own detector angle, then averages those level energies. Raw Eγ values from different angles are never averaged.

**Direct decays.** For a level excited by the beam and decaying directly, the exact relation from the derivation in `Resources/NRF/Recoil_Correction` is used, not the approximation:

```
(Mc² + E_i)² − (Mc² + E_f)² = 2 E_γ (E_N − P c cos θ)
P c  = E_x + E_x² / (2 Mc²)              (beam photon energy that excites E_x)
E_N  = sqrt((Mc² + E_i)² + (P c)²)       (total energy of the recoiling nucleus)
```

with:

- E_i, E_f: the initial and final level energies;
- θ: the angle between the γ ray and the beam, taken as the mean cos θ of the detector group;
- M: the ground-state nuclear mass;
- E_x: the level excited by the beam.

For a direct decay, E_x = E_i. The inverse (E_i from E_γ) is solved numerically to better than 10⁻⁸ keV.

**Cascades.** For a transition between excited states, the recoil momentum comes from the level **excited by the beam**, not from the decaying level. Set it per fit with right-click → **Beam-excited (feeding) level…**. If it isn't set, the suite assumes the decaying level itself was excited directly.

The choice matters little at 90°, but can reach a few hundredths of a keV at backward angles. For example, for a 4.5 MeV → 2.16 MeV cascade at 127° it shifts Eγ by about 0.03 keV.

**Combining fits.**

- **Level energy from a transition:** E_level = weighted mean of the per-fit E_i, over the full-energy fits that aren't excluded.
  - σ = 1/√Σw, with w = 1/σ²; the per-fit σ is the statistical centroid error.
  - χ²ν = Σ((E_i − mean)/σ_i)² / (n − 1) is reported, but not used to inflate σ.
- **Transition energy:** E_γ,transition = E_level(initial, from the fits) − E_level(final), i.e. a recoil-free transition energy.
- **Dependencies:** levels can depend on each other, for example a final level whose energy comes from another transition. The suite repeats the calculation until the values stop changing.

**Turning the correction off.** Suite settings → *Recoil + Doppler correction* = **no**. Then E_i = E_f + E_γ.

**Expected γ energy.** The pre-selection in the save dialog uses the same formula in the forward direction, giving the expected E_γ of each transition in the detector group you are saving from.

---

## 12. Beam flux

For each run, the suite can turn the beam-monitor counts into the true number of beam γ rays at the target, per keV and per second. It stores the result in the run's histogram file and can draw it over any open spectrum, so you can see which energies the beam excites.

The calculation:

1. **N_MOLLY = C(E_beam) × M.** M is the beam-monitor (MPAD) count for the run. C(E) is the flux calibration: the counts in the reference detector (MOLLY, background corrected) per monitor count, for a beam with centroid E.
2. **Efficiency of MOLLY.** The true γ rays reaching MOLLY are N_MOLLY / ε(E). ε(E) is interpolated linearly in a table you enter.
3. **Attenuation between the target and MOLLY.** The absorbers between them (e.g. a copper attenuator, air) transmit T(E) = exp(−Σ x/λ(E)), with thickness x and attenuation length λ for each material. MOLLY is downstream of the target, so the γ rays at the target are N_MOLLY / (ε·T).
4. ε and T are evaluated in each bin of the run's **beam shape** (the unfolded energy distribution of the beam). Without a beam shape, a Gaussian centred on the beam energy, with the run's FWHM, is used. The shape s(E) is scaled so that Σ s·ε·T = N_MOLLY: each bin then holds the γ rays at the target.
5. **Live fraction.** The total is divided by the live fraction f_L of the acquisition (default 1): **N_γ = C·M / (⟨ε⟩·⟨T⟩·f_L)**, the γ rays at the target during the run.
6. **Flux Φ = N_γ / t**, with t the run time, in γ/s. Gammas/keV and gammas/(keV·s) are the scaled shape divided by the bin width (keV) and by t.

**Uncertainties (Bayesian).** Every uncertain input is sampled from its posterior, the same way as the target areal density. Each input x ± s is a Gaussian likelihood for its true value, with a flat prior on its physical range:

| Input | Posterior draw |
|---|---|
| MPAD counts M | M ± √M (or the error you typed), M > 0 |
| C(E_beam) | From the calibration fit's posterior. The polynomial coefficients are multivariate Gaussian (mean and covariance of the least-squares or Bayesian fit), so C at the beam energy is Gaussian. C > 0. |
| MOLLY efficiency | Each table point drawn independently, in ]0, 1]. Between two points, ε is the straight line between the two **drawn** values, so its spread comes from both neighbours, weighted by how close they are. Outside the table, the nearest drawn point is used. |
| Thicknesses | x ± s, x > 0 |
| Attenuation lengths | The errors of one absorber's table are systematic: each draw shifts the whole table, λ_j + z·s_j, with one standard-normal z per absorber, truncated so every λ stays positive. This fits a blanket error, e.g. 5 % on every NIST value. Absorbers are independent. |
| Live fraction f_L | In ]0, 1], when it has an error |
| Run time t | Exact |

How the result is computed:

- **One draw of the inputs gives the whole chain:** C·M, then ε and T in every bin of the beam shape, then the γ rays at the target per bin, N_γ, and Φ = N_γ/t.
- **Sampling is exact.** cubix uses 20000 independent draws with a fixed seed, so the same inputs always give the same result. No Markov chain is needed.
- **Every result is a posterior summary.** C(E_beam), the MOLLY counts, ε and T (averaged over the beam), N_γ and Φ are reported as posterior mean ± sd, with the 68.27 % credible interval for T, N_γ and Φ.
- **Each bin of the written spectra holds the posterior mean.** Its error is the posterior sd. The bins are correlated through the shared inputs, so their errors must not be added in quadrature.
- **Large errors make the posterior skewed.** The mean then differs from the value at the central inputs (⟨1/T⟩ > 1/T), and the credible interval is asymmetric. Linear propagation can't show this.

### The *Beam flux* folder

The suite tree has a **Beam flux** folder, below *Runs*, with two items. Click an item to open its window:

| Item | Opens |
|---|---|
| **Calibration C(E) = MOLLY / MPAD counts** (number of points, segments fitted) | **Flux calibration** |
| **Flux corrections** (MOLLY efficiency: number of points or *not given (1)*; the absorbers and their thicknesses) | **Flux corrections** |

The plots are drawn from buttons in those windows. The flux windows (calibration, corrections, and each run's **Beam flux…**) are not modal: they stay open next to their plots, which you can zoom and right-click as usual, and the rest of cubix stays usable. Each window applies its changes to the suite when you press **OK**. Clicking an item whose window is already open brings that window to the front. The calibration window changes only the calibration, and the corrections window only the corrections, so both can be open at once. When the calibration or the corrections change, an open **Beam flux…** window of a run marks its computed flux as out of date. Closing the suite closes these windows without applying them. Selecting the folder shows the calibration and the corrections in the details pane. The right-click menu of the folder and its items has **Flux calibration…** and **Flux corrections (MOLLY efficiency, absorbers)…**.

### Flux calibration

There is one calibration per suite. To open it, click the **Calibration** item of the *Beam flux* folder, or right-click the suite or the folder and choose **Flux calibration…**.

- **Beam monitor:** the monitor's name (default `MPAD`), used in the labels.
- **Reference detector:** the detector whose counts C gives (default `MOLLY`), used in the labels.
- **Points:** one point per line, `E(keV)  C  [dC]`. A point without dC gets **5 % of C**. **Import points…** reads a text or CSV file with columns E, C and optionally dC, in MeV or keV. The file dialog shows `.csv` files first; switch its type to see `.txt`, `.dat` or all files.
- **Segments:** one polynomial per line, `Emin  Emax  degree  [label]`, in keV. Use one segment per FEL mirror configuration: C(E) jumps when the mirrors change, so a single polynomial can't follow it. Segments must not overlap.
- **Fitting Method**, as in the Peak Fitter:
  - **Bayesian (least squares + MCMC)**, the default: a weighted least-squares fit gives the starting point, then the same MCMC sampler as the Peak Fitter samples the posterior of the polynomial coefficients (flat priors). C(E) uses the posterior means, and its error uses the posterior covariance. See [BayesianFitting.md](BayesianFitting.md).
  - **Least squares:** the weighted fit only.
  - **MCMC steps** and **Burn-in** set the chain. **Band level (%)** sets the band: a credible interval for a Bayesian fit, a confidence interval for least squares.
- **Fit and plot** fits every segment and draws the points, the curves, their bands (a light tint of the curve's colour), the segment boundaries and a star at each run's beam energy. The plot and the Fit box show χ²/ν for each segment.
- **Draw current fit** plots the last fit without fitting again: the one made in the window, else the one stored in the suite.
- **Show MCMC plots**, after a Bayesian fit, opens one window with a row per segment: the traces of the segment's coefficients on one graph (each in its own band, with its own axis) and their posteriors to the right, as in the Peak Fitter's MCMC plots.
- **OK** keeps the last fit if nothing has changed since; otherwise it fits again.

The polynomials use x = E/MeV. The fit settings and each segment's band are stored in `suite.json`.

A beam energy outside every segment is extrapolated from the nearest segment, with a warning.

### Flux corrections

Click the **Flux corrections** item, or choose **Flux corrections…** from the folder's menu. All values may have an optional error.

- **MOLLY full-energy efficiency:** one point per line, `E(keV)  efficiency  [error]`. **Import efficiency…** reads a text or CSV file with these columns, in keV or MeV. The efficiency is interpolated linearly; outside the table, the nearest point is used, with a warning. The plot shows the posterior mean and its 68 % credible band. The band narrows between points because the points are drawn independently. With no table, ε = 1 is assumed, with a warning.
- **Absorbers target → MOLLY:** one per line, `name  thickness(cm)  [error]`. Names have no spaces. These are the materials the beam crosses after the target and before MOLLY: attenuators in front of MOLLY, air, windows, the target itself (half its thickness for the flux averaged over the target), and so on. Leave out any loss already included in C(E).
- **Attenuation lengths:** `name  E(keV)  λ(cm)  [error]`, one line per absorber and energy. λ = 1/(μ/ρ · ρ), e.g. from the NIST XCOM tables. One energy: λ is constant. Several: λ is interpolated in log-log, and the nearest value is used outside the table, with a warning.
- **Import absorbers…** reads a text or CSV file with columns `name, thickness [, error]`, in cm, mm or m. An absorber already in the table gets the new thickness and keeps its attenuation lengths.
- **Import lengths…** reads a text or CSV file with columns `name, E, λ [, error]`, or `E, λ [, error]` for one absorber whose name you give, e.g. a table exported for one material. E is in keV or MeV, λ in cm, mm or m. The lengths of each absorber in the file replace its old ones. An absorber that isn't in the table yet is added with a thickness of 0, with a warning to set it.
- In all imports, `,`, `;` and tabs separate columns, quotes are ignored, and lines that do not start with the expected columns (headers) are skipped.
- **Plot efficiency** and **Plot transmission** draw the tables with the run energies marked. The transmission plot shows the posterior mean of the total and its 68 % credible band, sampled as described above. The box at the bottom shows ε and T at each run's beam energy, with T as posterior mean ± sd and its credible interval.

**OK** stores the corrections and recomputes the flux of every run that was already computed.

### Run flux

Right-click a run and choose **Beam flux…**.

| Field | Source |
|---|---|
| Histogram file of the run | One of the run's files; the file open in the file list is proposed. The flux objects are written into it. |
| Monitor counts and error | Typed in, or **From histogram…**. For a 1D histogram, every bin is summed. For a 2D histogram (Y = channel, X = ADC or energy), the chosen channel's Y bin is summed over all of X. |
| Run time t (s) | Read automatically from `run_info/run_time` of the run file: written by CALib, it is the summed wall-clock time without pauses, not live time. **From run_info** reads it again, and you can type it in when the file has none. cubix says so when only some sub-runs had times. Without a run time, only N_γ is computed, not the flux. |
| Live fraction f_L and error | Typed in; default 1, must be in ]0, 1]. |
| Beam shape | **Choose…**: a 1D histogram from any ROOT file, with its energy unit (keV or MeV) and where its bin errors come from: its own errors, or the contents of another histogram of the same file with the same bins (for a Horst top-down unfolding, e.g. `topdown_total_uncertainty` for `topdown_spectrum_reconstructed`). It is copied into the run file as `flux/beam_shape`, with the x axis in keV. **None (Gaussian)**: no measured shape, so a Gaussian with the run's FWHM, centred on the beam energy, is used. If the run has no FWHM, the default FWHM from the settings is used, with a warning. |
| Fit range (keV), Method | The bins fitted (empty: the shape's range) and the fitting method, as for the flux calibration: least squares, or Bayesian (least squares, then MCMC; MCMC steps, burn-in, band level). |
| Use, Range (keV) | What of the measured shape is used. **the histogram in the range**: only its bins whose centres lie in the range. **its fit**: the fit described below, evaluated over its range. Leave both ends of the range empty to use the whole histogram. Ignored with the Gaussian. |

### Range and fit of the beam shape

An unfolded beam shape can have a flat pedestal or noisy tails far from the beam. A **Range** keeps only the part you trust. Everything is then built from the shape that is used:

- N_γ;
- `flux/gamma_per_keV` and the overlay, which cover only the range;
- the centroid and the FWHM check.

N_γ is fixed by the MOLLY counts, so the range changes how those γ rays are spread over energy, not their number. The efficiency and transmission averages can still shift slightly.

**Fit** fits the shape over the **fit range** (by default the shape's range) with a Gaussian that has an exponential tail on its low-energy side (the unfolding tail):

- f(E) = A·exp(−t²/2) for t = (E − μ)/σ ≥ −k;
- f(E) = A·exp(k²/2 + k·t) for t < −k.

The two pieces join smoothly at t = −k. A smaller k starts the tail closer to the centroid and makes it longer. The fit is least squares on the bin errors, with equal weights if the histogram has none. With the **Bayesian** method (the default), an MCMC of the posterior follows (flat priors within the parameter limits, χ² likelihood on the bin errors), started at the least-squares result with its covariance as the proposal. The values are then posterior means ± standard deviations, and **Show MCMC plots** shows the chains and posteriors of μ, σ, the FWHM, A and k. The plot shows the shape, its range, the fit range, the fit and its band (credible band for Bayesian, confidence band for least squares). It zooms to the ranges, and the legend goes on the side of the peak with more room. The fit is kept in the suite (μ, σ, k and their errors, χ²/ndf, method, band). **Draw shape** draws the same plot without fitting.

**Look at χ²/ndf.** An unfolded shape is not exactly this model; its bins are also correlated, and their errors may not be the real ones. When χ²/ndf is far above 1, the parameter errors are too small, and the fit misplaces part of the beam. Then use the histogram in the range instead, or choose a narrower fit range.

With **Use: its fit**, the shape becomes the fit, evaluated over the shape's **range** (not just the fit range) and integrated over fine bins (at most σ/10), so N_γ, the γ/keV spectrum and the overlay follow the smooth fit. The FWHM check then uses the fit's FWHM. **Compute** refuses to run if the shape has no fit, or if the fit range changed since the fit: press **Fit** again. Choosing another shape discards the fit. When the fit is used, the overlay's label says "fitted shape".

**Compute** calculates the flux and writes `flux/gamma_per_keV` (γ at the target per keV, over the whole run) and, when the run time is known, `flux/gamma_per_keV_s` (per keV and second). **Plot flux** draws the per-second spectrum (or the per-run one without a run time), with Φ. **OK** stores the inputs and results in the suite.

**Run times are filled in automatically.** When a suite is opened, every run without a run time gets it from `run_info` of its histogram file (its flux file, else its first file). The same happens when you add a run or save a fit from a new file. Runs whose file has no `run_info` keep 0 until you type the time in **Beam flux…**.

**Your run files are never changed, apart from the `flux/` folder.** cubix adds that folder and replaces only `flux/beam_shape`, `flux/beam_shape_used`, `flux/beam_shape_fit`, `flux/gamma_per_keV` and `flux/gamma_per_keV_s` inside it. `beam_shape_used` is the shape the γ/keV follow (the range cut, or the binned fit). `beam_shape_fit` is the fit as a TF1 (parameters A, mu, sigma, k), written when the fit is used. Nothing else in the file is modified.

**FWHM check.** Unless the fit is used, cubix measures the FWHM of the shape used directly from the histogram, without fitting a function:

- the peak height comes from a parabola through the 5 bins around the maximum;
- the two half-maximum crossings are interpolated linearly;
- the centroid is the mean of the shape.

With the Gaussian, there is nothing to check: the results say the shape was assumed.

The run's FWHM is **not** replaced. If the two differ by more than the tolerance in the settings (default 5 %), the results show a warning. They also warn if the centroid is far from the run's beam energy.

The run's details pane shows the flux summary: inputs, C(E_beam), the MOLLY counts, the efficiency and transmission averaged over the beam, N_γ at the target, the flux Φ in γ/s, the live fraction, the measured centroid and FWHM, and any warnings.

A flux computed with an older cubix (before the efficiency, attenuation and live-fraction corrections) is shown as not computed: compute it again.

### Overlay on a spectrum

To draw the run's gammas/keV over the histogram, use either of these:

- right-click a 1D histogram and choose **Overlay beam flux**;
- right-click the run in the tree and choose **Overlay beam flux on the selected pad**.

The overlay has a fixed scale, in the units of the histogram: its maximum is drawn at 1.25 times the tallest bin of the histogram in the beam energy range (where the flux is at least 1 % of its maximum, ±3σ for a Gaussian beam). It is not rescaled when you zoom, so it moves with the data, in linear and log y scale. When the overlay is added, the histogram's y range is raised if needed so the flux peak is visible; removing the overlay restores it. The overlay is green. Its axis, on the right edge of the frame, gives the values in γ/keV: ticks point into the plot and the labels sit just outside it. The pad's right margin is widened for the labels while the overlay is shown, and restored when it is removed. The overlay shows γ/(keV·s) when the run time is known, else γ/keV over the run. Choose the entry again to remove the overlay.

The run is chosen in this order:

1. the run you right-clicked;
2. the run whose file the histogram came from;
3. the run whose file is open in the file list (projections of 2D histograms don't remember their file);
4. the run selected in the tree.

---

## 13. Targets and areal density

A target is the physical disc in the beam. The **Targets** folder of the tree lists the suite's targets, each with its formula, the areal density of its isotope of interest and the suite nuclei it holds (`nuclei 70Ge, 16O`). A target decides which nuclei a run sees ([§6](#6-nuclei-and-level-schemes)). Saving a target offers to add its isotopes (≥ 1 %) that aren't nuclei yet. Add one with **+ Target**, or from the right-click menu of the suite or of the *Targets* folder. Each run then names its target (**Edit run…**, field *Target*).

### Target dialog

| Field | Meaning |
|---|---|
| Name | Unique within the suite; the run dialog lists targets by name. |
| Diameter (mm) ± error | Diameter of the disc. |
| Total mass (g) ± error | Mass of the whole target (the compound, e.g. all of the GeO₂). |
| Isotope of interest | e.g. `70Ge` (also `Ge70`, `Ge-70`). A new target proposes the suite's first nucleus. |
| Composition | One element per line: `element  number  [error]`, the atoms per formula unit. GeO₂ is `Ge 1` and `O 2`. A formula on one line (`GeO2`) is also read. |
| Isotopic composition | One isotope per line: `isotope  atom %  [error]`, e.g. `70Ge  97.5  0.5`. |
| Notes | Free text. |

An empty or zero error means the value is exact.

**Isotopic composition rules:**

- An element with no line is **natural**: its isotopes and abundances, with their errors, come from the TkN database.
- **Fill with natural abundances** writes the natural composition of every element, as a starting point to edit.
- If an element lists only some of its isotopes (e.g. only `70Ge 97.5 0.5`), the natural isotopes not listed make up the rest (100 % minus the listed ones). Their masses are mixed in natural proportions; this matters only for the molar mass.
- If the listed fractions of an element have no errors and don't sum to 100 %, they are renormalized, with a note in the result.

**Compute** shows the result. **Plot posterior** draws the histogram of the posterior draws, with the mean (solid line) and the credible interval (dashed). **OK** computes again if the inputs changed, then stores the target with its result.

### The calculation

The areal density of isotope X of element E, in atoms per mm², is

```
n = N_A · m / M · ν_E · f_X / (π d² / 4)
M = Σ_E ν_E · Σ_i f_Ei · M_Ei      molar mass of one formula unit (g/mol)
```

with:

- m: the target mass (g), d: its diameter (mm);
- N_A: Avogadro's number (exact);
- ν_E: atoms of E per formula unit;
- f: the atom fraction of an isotope in its element;
- M_Ei: the atomic mass of isotope i of E, from the TkN mass excesses (u = g/mol). Its uncertainty is negligible and ignored.

The result also gives n in atoms/cm² and atoms/b, the isotope fraction, the molar mass, and the number of atoms of the isotope in the target.

### Uncertainties: Bayesian inference

Each measured input x ± σ is a Gaussian **likelihood** for its true value. The **priors** are flat over the physically allowed values:

- the mass, the diameter and the element counts are positive;
- the isotopic fractions of an element are non-negative and sum to 100 %.

The posterior of the inputs is then known in closed form, and cubix samples it directly, without a Markov chain:

- mass, diameter and counts: Gaussians truncated at 0;
- the fractions of an element: the Gaussian of the measured fractions conditioned on their sum being 100 %, truncated at 0. The sum constraint correlates the fractions. For example, listing all five Ge isotopes with fractions summing to 99.8 % moves them up to 100 %, mostly through the fractions with the largest errors.

The areal density is computed for each draw, which gives its posterior. cubix reports:

- the posterior **mean and standard deviation** (the value shown in the tree), written `value(error)` as elsewhere in the suite, with two digits on the error and the exponent last: `3.665(42)e+19` means (3.665 ± 0.042) × 10¹⁹;
- the **median** and the **68.27 % central credible interval**.

200 000 draws take well under a second. The random seed is fixed, so the same inputs always give the same result.

### Storage

Targets are stored in `suite.json` under `targets`, with their inputs and an `areal_density` section holding the last result. Each run has a `target` id (−1: none). Deleting a target leaves its runs without a target, after a confirmation.

---

## 14. Suite settings and naming rules

The **Settings** button opens these fields:

| Setting | Default | Meaning |
|---|---|---|
| Detector part of the histogram name | `([A-Za-z]+[0-9]+(?:\+?[A-Za-z]+[0-9]+)*)` | Regular expression; group 1 is the part of the name that holds the detectors: the first run of detector names, optionally joined by `+` (`c1c5` in `c1c5_abE`, `C1+C5` in `addbackE_C1+C5`). Suites that still had the old default, `^([^_]+)`, get this one when opened: it reads the same names, and the summed ones too. |
| Detector names in that part | `[A-Za-z]+[0-9]+` | Every match is one detector (`c1`, `c5`), converted to upper case. |
| Beam energy in the file name | `([0-9]+(\.[0-9]+)?) *MeV` | Group 1 is the beam energy. |
| keV per unit of the captured beam energy | 1000 | `6.77` MeV → 6770 keV. |
| Transition suggestion tolerance (keV) | 2 | Window for pre-selecting a transition or line in the save dialog, and an ENSDF level in a new transition. |
| Half-width of a fit started from a marker (keV) | 8 | Fit range around a marker's expected position, used when the suite has no earlier fit of that peak. |
| Beam FWHM when a run has neither a FWHM nor a beam shape (% of the beam energy) | 3 | Gaussian beam used to decide which levels a run excites ([§8](#8-spectrum-markers)). |
| A level is excited when the beam shape at its energy reaches (% of its maximum) | 5 | Excited levels, and the top of the beam, for markers, branch markers and suggestions ([§8](#8-spectrum-markers)). |
| Warn when the beam-shape FWHM differs from the run's by more than (%) | 5 | Tolerance of the FWHM check in [§12](#12-beam-flux). |
| Live time: background line whose rate gives the live fraction (keV) | 1460.82 | The line of the live time ([§4](#live-time)). |
| Recoil + Doppler correction | yes | See [§11](#11-energies-and-the-recoil--doppler-correction). |
| Notes | | Free text. |

The nuclei and their masses are edited from the tree (right-click a nucleus → **Edit nucleus…**, [§6](#6-nuclei-and-level-schemes)).

If your histograms are named differently, change the two detector regular expressions. For example, `ge01_ge05_sum` would need a detector field of `^(.*)_sum` and a token of `ge[0-9]+`.

---

## 15. Files on disk

A suite is one folder:

```
MySuite/
├── suite.json     everything: settings, runs, detectors, levels, transitions, fits
└── fits.root      snapshot of each fit: obs<ID>_hist, obs<ID>_fit, obs<ID>_bkg, obs<ID>_peak
```

The beam flux adds a `flux/` folder to each run's histogram file, containing `beam_shape`, `beam_shape_used`, `gamma_per_keV`, `gamma_per_keV_s` and, when the fit is used, `beam_shape_fit` (see [§12](#12-beam-flux)). **Detector sums…** adds a `det_sums/` folder with the summed add-back spectra, such as `addbackE_C1+C5` (see [§4](#detector-sums)).

- `suite.json` is human-readable and written atomically: a temporary file is renamed over the old one, so a crash cannot leave a half-written file.
- `format_version` is 2. `nuclei` lists the nuclei with their `name`, `notes` and mass, stored both in keV (`mass_keV`, the value used) and in u (`mass_u`, for reading). Each level has a `nucleus`.
- Each level linked to ENSDF has `ensdf_energy_keV` and `ensdf_energy_err_keV`.
- `known_lines` lists the background lines with their `shown` flag. Each fit has a `peak_type` and a `known_line` id (−1 for none).
- A detector with an efficiency has an `efficiency` object: the RadWare `formula`, `par_names`, `params`, `param_errors`, `covariance` (n×n, row major), `range_keV`, `data_range_keV`, `method` (`least_squares` or `bayesian`), `chi2`, `ndf`, `points`, `acceptance`, `cl`, `checks_passed`, the band (`band_keV`, `band_lo`, `band_hi`), `fitted_at` and `notes`.
- `efficiency_calibration` holds the imported source data: the raw-counts `detectors` and `lines` (energy, intensity, source, counts per detector), the `simulation` curves by detector and area type, the `sources` exposures, the `capsules` and the `attenuation` coefficients, the `files` they came from, and the window's `settings` (simulation threshold, RadWare G, B, scale, method, MCMC steps, burn-in, band level).
- `flux_calibration` holds the calibration points and segments, with the fitted parameters and covariances, the `reference` detector name, the `reference_efficiency` table and the `absorbers` (each with `thickness_cm` and its `attenuation_lengths`). Each run has a `flux` object with its inputs (including `run_time_s`, `live_fraction`, `shape_use`, `shape_lo_keV`/`shape_hi_keV`, `fit_lo_keV`/`fit_hi_keV`, `shape_err_hist`, `shape_fit_method` and the `shape_fit` results with their band) and results (including `n_gamma_at_target` and `rate_per_s`).
- `settings.det_sums` holds the detector sums made last (`C1+C5, C3+C7, B2`); `settings.livetime_line_keV` the live-time line.
- A detector with a live-time reference has `livetime_reference_rate_per_s` and `livetime_reference_rate_err_per_s`. Each run has `livetime_override`: the live fractions entered by hand, by detector, as `[value, error]`.
- `targets` lists the targets with their inputs and last areal-density result ([§13](#13-targets-and-areal-density)). Each run has a `target` id (−1 for none).
- It also contains a `computed` section with the current level and transition energies, convenient for reading from a script. cubix recalculates these and doesn't read them back.
- You can copy objects between suites by editing the JSON. Keep ids unique within each list.

### Suites from an older cubix (format 1)

A format-1 suite had a single nucleus (`nucleus`, `mass_keV`) and *target lines*: lines with a nucleus (`11B 5018.98`) that were Doppler shifted. When cubix opens one:

1. It copies `suite.json` to **`suite.json.format1-backup`** (once; the copy is never overwritten), then converts the suite: the old nucleus becomes the first entry of `nuclei` and owns every existing level.
2. Each target line is moved into the level scheme of its nucleus from ENSDF: the nucleus is added, the pair of ENSDF levels whose γ energy at rest best matches the line (within max(1 keV, 3σ)) becomes a transition, and the line's fits are moved to it. The new levels take their energy from the transition. A cascade line's *level excited by the beam* becomes the beam-excited level of its fits; when it wasn't given and the initial level is outside the run's beam window, the nucleus's single level inside the window is used. The terminal prints one line per moved line.
3. A target line with no matching ENSDF levels stays a background line, with a note in its details. If ENSDF has no levels for that nucleus, the line is left as it is until a later opening.

The converted suite is saved as format 2 at once.

---

## 16. Limitations

- Uncertainties are **statistical only**. Energy-calibration uncertainty isn't added yet.
- χ²ν > 1 is shown but doesn't inflate the uncertainty of the weighted mean.
- The beam-excited level of a cascade fit must be set by hand.
- A transition is always treated as emitted by a beam-excited nucleus. A γ ray of a suite nucleus from another process (e.g. activation, a nucleus at rest) gets a Doppler shift it doesn't have: enter it as a background line instead.
- Run guessing by beam energy can't tell targets apart: e.g. `Empty_6.77MeV` matches the 70Ge 6.77 MeV run. Check the run in the save dialog; the dialog shows the file name.
- The flux posterior includes the errors of C(E), the monitor counts, the efficiency, the transmission and the live fraction. The beam shape (measured or fitted) and the run time are treated as exact: the fit's parameter errors are shown but not propagated.

---

## 17. Feature status

| Feature | Status |
|---|---|
| Suite manager tab, New / Open / Close / Settings, `Default_Suite` | ✅ Phase 1 |
| Structured fit records, source tracking, `fits.root` snapshots | ✅ Phase 1 |
| Runs and detectors with positions; detectors and beam energy read from names | ✅ Phase 1 |
| Save to suite, transition suggestions | ✅ Phase 1 |
| Level scheme; transition energy from the weighted mean or one fit; recoil + Doppler correction including cascades | ✅ Phase 1 |
| Tree browser, details pane, context menus, show and refit, coverage plot | ✅ Phase 1 |
| ENSDF adopted levels in the level dialogs (add, edit, new transition with matching), nuclear mass in u | ✅ |
| Export of tables (CSV / LaTeX) | Phase 2 (planned) |
| Efficiency- and live-time-corrected yields | Phase 2 (planned) |
| Polarization asymmetry plots (horizontal vs. vertical, user-selectable ratio) | Phase 2 (planned) |
| C1: spectrum markers (transitions, escapes, lines; fitted status; click to fit) | ✅ Phase 2 |
| Branch markers: possible decays of a level (levels excited by the beam or chosen level, suite/ENSDF final levels, J^π rule) | ✅ |
| Markers and suggestions only from the levels a run's beam excites (beam shape ≥ 5 % of its maximum) or feeds | ✅ |
| C3: peak types (SE, DE, sum) attached to their transition, background lines (show/hide), calibration check | ✅ Phase 2 |
| Several nuclei per suite, each with its ENSDF level scheme; markers, suggestions and new transitions limited to the nuclei of the run's target; format-1 target lines moved to their nucleus | ✅ |
| C5: duplicate guard per target, peak type, run and detectors, on saving and on reassigning | ✅ Phase 2 |
| Beam flux: piecewise flux calibration C(E), monitor counts and run time per run, beam shape, gammas/keV stored in the run file, FWHM check, overlay | ✅ |
| Targets: diameter, mass, composition, isotopic composition (TkN natural abundances), areal density of an isotope with Bayesian uncertainties; target per run | ✅ |
| Beam flux corrections: *Beam flux* tree folder, MOLLY efficiency, absorbers target → MOLLY (with CSV import), live fraction, run time from run_info filled in automatically, flux in γ/s | ✅ |
| Detector sums: add-back spectra of any detectors summed into `det_sums/` of a run's files (one run or all) | ✅ |
| Detector efficiency: full-energy add-back ε(E) per detector from the efficiency toolkit's CSV files (absolute efficiencies as the toolkit, capsule attenuation, simulation scaled above a threshold), RadWare fit by least squares or Bayesian MCMC (one detector or all), plot and values | ✅ |
| Live time per detector and run: 40K (1460 keV) rate in the run relative to a reference rate from the background runs, or entered by hand | ✅ |
| Efficiency fitted from spectra fitted in cubix | Planned |
| Branching ratios, cross sections and widths, feeding bookkeeping, cross-run view, batch fitting, drawn level scheme, change history | Phase 3 (planned) |

*This document is updated as features are added.*
