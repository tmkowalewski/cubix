/********************************************************************************
 *   Detector sums of the runs of an analysis suite                             *
 *                                                                              *
 *   Sums the add-back spectra of chosen detectors into one 1D spectrum, as     *
 *   the CreateCloverSymPairs() macro (CAAnalysisMacros.cpp) does for fixed     *
 *   pairs. A run file of CALibSort holds one directory per DAQ module          *
 *   (clover_cross, clover_back, ...) with the 2D histogram addbackE: energy    *
 *   vs. detector, its y-bins labelled "<index>: <name>" ("0: C1"). A detector  *
 *   is found by that name, in any module; the detectors of one sum may come    *
 *   from different modules when their energy axes are the same.               *
 *                                                                              *
 *   The sum of C1 and C5 is named addbackE_C1+C5 (title "C1+C5 Add-back") and  *
 *   written to the directory det_sums/ of the run file. Nothing else of the    *
 *   file is changed; a sum written again replaces the older one.              *
 *                                                                              *
 *   This software is governed by the CeCILL-B license under French law.       *
 ********************************************************************************/

#ifndef CXSuiteDetSums_H
#define CXSuiteDetSums_H

#include <map>
#include <string>
#include <vector>

class TDirectory;
class TH1D;

namespace CXDetSums
{
constexpr const char *kDirectory = "det_sums";
constexpr const char *kSource    = "addbackE"; ///< 2D histogram of each module that is summed

/// Where a detector's spectrum is: row bin (1-based) of <module>/addbackE
struct Source
{
    std::string module;
    std::string name; ///< detector name as labelled in the file ("C1")
    int bin = -1;
};

/// Detectors of a file, by upper-case name; a name found in two modules has two sources
std::map<std::string, std::vector<Source>> FindDetectors(TDirectory *file);

/// Parses "C1+C5, C3+C7; B2": sums separated by ',' ';' or blanks, detectors of a sum joined by '+'.
/// Fails on an empty sum or a detector repeated in one sum.
bool ParseSums(const std::string &text, std::vector<std::vector<std::string>> &sums, std::string &error);

/// Text of sums as ParseSums reads it ("C1+C5, B2")
std::string FormatSums(const std::vector<std::vector<std::string>> &sums);

/// Name of the summed histogram: addbackE_C1+C5
std::string SumName(const std::vector<std::string> &detectors);

/// Builds one sum from the file (not attached to a directory), nullptr and error if a detector is missing or
/// ambiguous, or the energy axes differ
TH1D *Build(TDirectory *file, const std::vector<std::string> &detectors, std::string &error);

/// Builds the sums and writes them to det_sums/ of the file. All are built before anything is written: one that
/// fails stops the file from being changed. written receives the names written.
bool Create(const std::string &file, const std::vector<std::vector<std::string>> &sums,
            std::vector<std::string> &written, std::string &error);
} // namespace CXDetSums

#endif
