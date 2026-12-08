/********************************************************************************
 *   Copyright (c) : Université de Lyon 1, CNRS/IN2P3, UMR5822,                 *
 *                   IP2I, F-69622 Villeurbanne Cedex, France                   *
 *   Contibutor(s) :                                                            *
 *      Jérémie Dudouet jeremie.dudouet@cnrs.fr [2023]                          *
 *                                                                              *
 *    This software is governed by the CeCILL-B license under French law and    *
 *    abiding by the  rules of distribution of free  software.  You can use,    *
 *    modify  and/ or  redistribute  the  software under  the  terms of  the    *
 *    CeCILL-B license as circulated by CEA, CNRS and INRIA at the following    *
 *    URL \"http://www.cecill.info\".                                           *
 *                                                                              *
 *    As a counterpart to the access  to the source code and rights to copy,    *
 *    modify  and redistribute granted  by the  license, users  are provided    *
 *    only with a limited warranty  and the software's author, the holder of    *
 *    the economic  rights, and the  successive licensors have  only limited    *
 *    liability.                                                                *
 *                                                                              *
 *    In this respect, the user's attention is drawn to the risks associated    *
 *    with loading,  using, modifying  and/or developing or  reproducing the    *
 *    software by the user in light of its specific status of free software,    *
 *    that  may mean that  it is  complicated to  manipulate, and  that also    *
 *    therefore  means that it  is reserved  for developers  and experienced    *
 *    professionals having in-depth  computer knowledge. Users are therefore    *
 *    encouraged  to load  and test  the software's  suitability  as regards    *
 *    their  requirements  in  conditions  enabling the  security  of  their    *
 *    systems  and/or data to  be ensured  and, more  generally, to  use and    *
 *    operate it in the same conditions as regards security.                    *
 *                                                                              *
 *    The fact that  you are presently reading this means  that you have had    *
 *    knowledge of the CeCILL-B license and that you accept its terms.          *
 ********************************************************************************/

#include "CXBgdFit.h"

#include <iostream>
#include <iomanip>
#include <sstream>

#include <memory>

#include "TF1.h"
#include "TH1.h"
#include "TFitResultPtr.h"
#include "TFitResult.h"
#include "Math/MinimizerOptions.h"
#include "TGraph.h"
#include "TStopwatch.h"

#include "CXHist1DPlayer.h"
#include "CXArrow.h"
#include "CXMainWindow.h"
#include "CXBashColor.h"
#include "CXBayesianFitter.h"
#include "CXWSManager.h"

using namespace std;

CXBgdFit::CXBgdFit(TH1 *hist, TVirtualPad *pad, CXHist1DPlayer *player, CXWorkspace *_workspace) : TObject()
{
    fHistogram = hist;
    fPad = pad;
    fPlayer = player;

    fWorkspace = _workspace;

    fListOfArrows = new TList;
    fListOfArrows->SetOwner();
}

CXBgdFit::~CXBgdFit()
{
    if(fPlayer) fPlayer->CancelFits(this); // a running fit uses this object
    // Drawn objects carry kMustCleanup: deleting them also removes them from any pad
    delete fListOfArrows;

    delete fBackFunction;
    delete fBand;
}

void CXBgdFit::AddArrow(Double_t Energy)
{
    Int_t Bin = fHistogram->FindBin(Energy);
    Double_t Value = fHistogram->GetBinContent(Bin);

    Energy = fHistogram->GetBinCenter(Bin);
    Double_t MaxGlob = fHistogram->GetMaximum();
    auto *arrow = new CXArrow(this,Energy,(Value + MaxGlob/100.) ,(Value +MaxGlob/15.),0.01,0.03,"<|");
    arrow->SetAngle(30);
    arrow->SetLineWidth(2);
    arrow->Draw();

    fListOfArrows->Add(arrow);
    Update();
}

void CXBgdFit::RemoveArrow(CXArrow *arrow)
{
    if(arrow == nullptr) arrow = dynamic_cast<CXArrow*>(fListOfArrows->Last());
    if(arrow == nullptr || !fListOfArrows->Remove(arrow)) return;

    // kMustCleanup removes the arrow, its text and its box from the pad
    delete arrow;

    Update();
}

void CXBgdFit::Update()
{
    // the running fit reads the window energies: apply the change when it ends
    if(fPlayer && fPlayer->IsFitPending(this)) {
        fUpdatePending = true;
        return;
    }
    fBackgd.clear();

    if(fPlayer == nullptr) return;

    fListOfArrows->Sort();
    TList back,Ener;

    if(!fPlayer->DoNewBgdFit && (fListOfArrows->GetEntries()%2)==1) {
        Clear(fPad);
        gbash_color->WarningMessage("Sets of two ranges are needed for a bgd fit --> command ignored");
        return;
    }

    for(int i=0 ; i<fListOfArrows->GetEntries() ; i++) {
        auto *arr = dynamic_cast<CXArrow*>(fListOfArrows->At(i));
        back.Add(arr);
    }

    for(int i=0 ; i<back.GetEntries() ; i++) {
        auto *arr = dynamic_cast<CXArrow*>(back.At(i));
        Double_t E = arr->GetEnergy();
        Double_t MaxGlob = fHistogram->GetMaximum();
        Double_t Value = fHistogram->GetBinContent(fHistogram->FindBin(E));
        arr->Set(E,(Value + MaxGlob/100.), (Value+MaxGlob/15.));
        arr->SetLineColor(kBlue);
        arr->SetFillColor(kBlue);
        fBackgd.push_back(E);
    }

    fPlayer->GetMainWindow()->RefreshPads();
}

void CXBgdFit::Clear(TVirtualPad *pad)
{
    if(fPlayer) fPlayer->CancelFits(this);
    if(pad == nullptr) pad = fPad;

    if(pad) {
        TList *list = pad->GetListOfPrimitives();

        list->Remove(fBackFunction);
        list->Remove(fBand);

        for(int i=0 ; i<fListOfArrows->GetEntries() ; i++) {
            auto *arr = dynamic_cast<CXArrow*>(fListOfArrows->At(i));
            if(arr) arr->ClearPad(pad, false);
        }
    }

    // The player resets the current background fit, unregisters this one and deletes it later
    if(fPlayer) {
        fPlayer->RemoveBgdFit(this);
        fPlayer->GetMainWindow()->RefreshPads();
    }
}

void CXBgdFit::Fit(Bool_t async)
{
    if(fPlayer && fPlayer->IsFitPending(this)) {
        if(async) {
            gbash_color->WarningMessage("This fit is already running: wait for it or press Stop");
            return;
        }
        fPlayer->CancelFits(this);
        if(fPlayer->IsFitRunning(this)) {
            gbash_color->WarningMessage("The previous fit is still stopping: try again in a moment");
            return;
        }
    }
    if(fListOfArrows->GetEntries()<4 || (fListOfArrows->GetEntries()%2) !=0) {
        gbash_color->WarningMessage("At least two pairs of arrows are needed to define the background to fit (two before and two after the peak)");
        return;
    }

    if(fPad==nullptr) {
        gbash_color->WarningMessage("No selected pad, ignored");
        return;
    }
    fPad->cd();

    if(fPlayer == nullptr) {
        gbash_color->WarningMessage("1DPlayer not defined, ignored");
        return;
    }

    if(fHistogram==nullptr || fHistogram->InheritsFrom("TH2")) {
        gbash_color->WarningMessage("No 1D histogram found, ignored");
        return;
    }

    ROOT::Math::MinimizerOptions::SetDefaultMinimizer(fPlayer->GetMinimizer(),fPlayer->GetAlgorithm());
    ROOT::Math::MinimizerOptions::SetDefaultTolerance(fPlayer->GetTolerance());
    ROOT::Math::MinimizerOptions::SetDefaultPrintLevel(fPlayer->GetPrintLevel());

    Int_t NPars = 3;

    delete fBackFunction;
    fBackFunction = new TF1("MyFit", [this](double* x, double* p) -> double { return this->FuncBackground(x, p); }, fBackgd.front(), fBackgd.back(), NPars);

    fBackFunction->SetParName(0, "BkgConst");
    fBackFunction->SetParName(1, "BkgSlope");
    fBackFunction->SetParName(2, "BkgExp");

    fBackFunction->SetNpx(1000);
    fBackFunction->SetLineColor(kRed);

    // Copy only the ranges contains within the arrows
    // owns the clone on every return path
    std::unique_ptr<TH1> HistoToFitOwner(dynamic_cast<TH1*>(fHistogram->Clone()));
    TH1 *HistoToFit = HistoToFitOwner.get();
    if(HistoToFit == nullptr) return;
    HistoToFit->Reset();

    for(size_t i=0; i<fBackgd.size() ; i+=2) {
        Int_t binmin = fHistogram->GetXaxis()->FindBin(fBackgd.at(i));
        Int_t binmax = fHistogram->GetXaxis()->FindBin(fBackgd.at(i+1));

        for(int ibin=binmin ; ibin<=binmax ; ibin++) {
            HistoToFit->SetBinContent(ibin,fHistogram->GetBinContent(ibin));
            HistoToFit->SetBinError(ibin,fHistogram->GetBinError(ibin));
        }
    }

    HistoToFit->GetXaxis()->SetRangeUser(fBackgd.front(), fBackgd.back());

    //Calc Bckd
    fBackFunction->SetParameter(0, HistoToFit->GetBinContent(HistoToFit->FindBin(fBackgd.front())));
    fBackFunction->SetParLimits(0, 0.,HistoToFit->GetMaximum());

    fBackFunction->SetParameter(1, 0);
    fBackFunction->SetParLimits(1, -50., 0.);
    fBackFunction->SetParameter(2, 0.);
//    fBackFunction->SetParLimits(2, -1., 0.);

    if(!fPlayer->fUseBgdPol1)
        fBackFunction->FixParameter(1,0);
    if(!fPlayer->fUseBgdExp)
        fBackFunction->FixParameter(2,0);

    TString FitOpt = "R0S";
    if(fPlayer->GetPrintLevel()>0) FitOpt +="V";
    // ---- snapshot of what the worker and the end of the fit read: the GUI may change meanwhile
    struct Job
    {
        std::unique_ptr<TH1>              hist; ///< windows only, private copy
        TFitResultPtr                     r;
        std::shared_ptr<CXBayesianFitter> bayes = std::make_shared<CXBayesianFitter>();
        bool                              bayes_ok = false, bayes_warn = false;
        std::string                       bayes_msg;
        bool   bayesian = false, show_band = false;
        int    steps = 0, burn_in = 0, print_level = 0;
        double cl = 0.6827;
    };
    auto job = std::make_shared<Job>();
    job->hist = std::move(HistoToFitOwner);
    job->hist->SetDirectory(nullptr);
    job->bayesian    = fPlayer->IsBayesian();
    job->show_band   = fPlayer->ShowBand();
    job->steps       = fPlayer->GetMCMCSteps();
    job->burn_in     = fPlayer->GetMCMCBurnIn();
    job->print_level = fPlayer->GetPrintLevel();
    job->cl          = fPlayer->GetBandCL();

    // ---- worker thread: minimizer fit, then MCMC
    auto work = [this, job, FitOpt](const std::atomic<bool> &stop) {
        fStopFlag = &stop;
        TH1 *HistoToFit = job->hist.get();
        TFitResultPtr r = HistoToFit->Fit(fBackFunction,FitOpt.Data(),FitOpt.Data());

        job->r = r;
        if(r.Get() == nullptr || stop) return;

        // Bayesian method: posterior of the background parameters from the counts of the background windows
        // (binned Poisson likelihood), started from the minimizer result
        CXBayesianFitter &bayes = *job->bayes; // kept by the player for the MCMC plots
        if(job->bayesian) {
            auto &st = bayes.GetSettings();
            st.steps = job->steps;
            st.burn_in = job->burn_in;
            st.cl = job->cl;
            st.print_level = job->print_level;
            st.stop = &stop;
            std::vector<std::pair<double,double>> windows;
            for(size_t i=0; i+1<fBackgd.size() ; i+=2) windows.emplace_back(fBackgd.at(i), fBackgd.at(i+1));
            TStopwatch watch;
            if(bayes.SetupHistogramFit(HistoToFit, fBackFunction, windows, true, false, r.Get()) && bayes.Run()) {
                bayes.UpdateTF1(fBackFunction);
                job->bayes_ok = true;
                job->bayes_msg = Form("Bayesian background fit: %d MCMC steps (%d burn-in), acceptance %.0f%%, %.1f s",
                                      st.steps, st.burn_in, 100.*bayes.GetAcceptanceRate(), watch.RealTime());
            }
            else {
                job->bayes_msg = Form("Bayesian fit failed (%s): minimizer result kept", bayes.GetError().c_str());
                job->bayes_warn = true;
            }
        }

    };

    // ---- GUI thread: results and drawing
    auto finish = [this, job](bool stopped) {
        fStopFlag = nullptr;
        auto apply_pending_update = [this]() {
            if(fUpdatePending) {
                fUpdatePending = false;
                Update();
            }
        };
        if(stopped) {
            gbash_color->WarningMessage("Fit stopped: no result");
            apply_pending_update();
            return;
        }
        if(!job->bayes_msg.empty()) {
            if(job->bayes_warn) gbash_color->WarningMessage(job->bayes_msg.c_str());
            else gbash_color->InfoMessage(job->bayes_msg.c_str());
        }
        TFitResultPtr r = job->r;
        if(r.Get() == nullptr) {
            gbash_color->WarningMessage("Oups... Error in fitting histogram");
            apply_pending_update();
            return;
        }
        if(fPad) fPad->cd();
        auto bayes_ptr = job->bayes;
        CXBayesianFitter &bayes = *bayes_ptr;
        bool bayes_ok = job->bayes_ok;
        ostringstream text;
        text << "Fit results :";
        cout<<text.str()<<endl;text.str("");
        text << "Status: ";
        if(r->IsValid())
            text << " Successeful" << endl;
        else
            text << " Failed" << endl;
        cout<<text.str();
        text.str("");

        size_t bgdLowIdx = (fBackgd.size() > 1) ? (fBackgd.size() / 2 - 1) : 0;
        size_t bgdHighIdx = fBackgd.size() / 2;
        double bgdLow = fBackgd[bgdLowIdx];
        double bgdHigh = fBackgd[bgdHighIdx];
        double Area = fHistogram->Integral(fHistogram->GetXaxis()->FindBin(bgdLow),fHistogram->GetXaxis()->FindBin(bgdHigh));
        double BgdArea = fBackFunction->Integral(bgdLow,bgdHigh,1e-6)/fHistogram->GetBinWidth(1);
        double CorrArea = Area-BgdArea;
        double CorrAreaErr  = sqrt(4*Area + 4*BgdArea);

        // Bayesian: posterior of the background area under the peak, the peak area error adds the counting error
        CXPosteriorSummary bgd_post;
        if(bayes_ok) {
            TF1 *f = fBackFunction;
            double width = fHistogram->GetBinWidth(1);
            bgd_post = bayes.AddDerivedQuantity("Bgd area", [f, bgdLow, bgdHigh, width](const double *p) {
                f->SetParameters(p);
                return f->Integral(bgdLow, bgdHigh, 1e-6) / width;
            });
            bayes.UpdateTF1(fBackFunction); // the integrals changed the parameters
            bayes.SetDiagnosticsGroups({{"Background", {"Bgd area"}}}); // MCMC plots: the area only
            if(bgd_post.valid) {
                BgdArea = bgd_post.mean;
                CorrArea = Area - BgdArea;
                CorrAreaErr = sqrt(Area + bgd_post.sd*bgd_post.sd);
            }
        }

        double Mean = fHistogram->GetXaxis()->GetBinCenter(fHistogram->GetMaximumBin());

        Double_t Area_eff = 0.;
        Double_t Area_eff_err = 0.;
        if(fWorkspace && fWorkspace->fEfficiencyFunction) {
            double eff = fWorkspace->fEfficiencyFunction->Eval(Mean);
            Area_eff = CorrArea * eff;
            double error = 0.;
            if(fWorkspace->fEfficiencyErrors) error = fWorkspace->fEfficiencyErrors->GetBinError(fWorkspace->fEfficiencyErrors->FindBin(Mean));
            Area_eff_err = Area_eff * sqrt(CorrAreaErr*CorrAreaErr/(CorrArea*CorrArea) + error*error/(eff*eff));
        }

        text<<left<<setw(11)<<"Integral"<<": "<<setprecision(7)<<setw(10)<<Area<<" ("<<setprecision(7)<<setw(10)<<sqrt(Area)<<")";
        cout<<text.str()<<endl;
        text.str("");

        if(bgd_post.valid) {
            text<<left<<setw(11)<<"Bgd Area"<<": "<<setprecision(7)<<setw(10)<<BgdArea<<" ("<<setprecision(7)<<setw(10)<<bgd_post.sd<<")"
                <<" ["<<bgd_post.lo<<", "<<bgd_post.hi<<"]";
        }
        else
            text<<left<<setw(11)<<"Bgd Area"<<": "<<setprecision(7)<<setw(10)<<BgdArea<<" ("<<setprecision(7)<<setw(10)<<sqrt(BgdArea)<<")";
        cout<<text.str()<<endl;
        text.str("");

        text<<left<<setw(11)<<"Peak Area"<<": "<<setprecision(7)<<setw(10)<<CorrArea<<" ("<<setprecision(7)<<setw(10)<<(bgd_post.valid ? CorrAreaErr : sqrt(CorrArea))<<")";
        cout<<text.str()<<endl;
        text.str("");

        text<<left<<setw(11)<<"L_C(95%)"<<": "<<setprecision(7)<<setw(10)<<1.645*sqrt(2*BgdArea);
        cout<<text.str()<<endl;
        text.str("");

        text<<left<<setw(11)<<"L_D(95%)"<<": "<<setprecision(7)<<setw(10)<<std::pow(1.64,2)+2*1.645*sqrt(2*BgdArea);
        cout<<text.str()<<endl;
        text.str("");

        if(Area_eff>0.) {
            text<<left<<setw(11)<<"Mean"<<": "<<setprecision(7)<<setw(10)<<Mean;
            cout<<text.str()<<endl;
            text.str("");
            text<<left<<setw(11)<<Form("%s area",fWorkspace->GetName())<<": "<<setprecision(7)<<setw(10)<<Area_eff<<" ("<<setprecision(7)<<setw(10)<<Area_eff_err<<")";
            cout<<text.str()<<endl;
            text.str("");
        }

        // band of the background: posterior curves (Bayesian), or covariance propagation (minimizer)
        delete fBand;
        fBand = nullptr;
        if(job->show_band) {
            CXBand band = bayes_ok ? bayes.GetBand(fBackFunction, fBackgd.front(), fBackgd.back(), 300, 500)
                                   : CXBayesianFitter::GetBand(*r, fBackFunction, fBackgd.front(), fBackgd.back(), 300, job->cl);
            fBand = CXBayesianFitter::MakeBandGraph(band, "BgdBand");
            if(fBand) {
                fBand->SetFillColor(kRed);
                fBand->SetFillStyle(3001); // stipple: works without transparency (X11) and keeps the data visible
                fBand->SetLineColor(kRed);
                fBand->SetBit(kCannotPick);
                fBand->Draw("F");
            }
        }

        fPlayer->SetLastBayesianFit(bayes_ok ? bayes_ptr : nullptr,
                                    Form("%s, background fit [%g, %g]", fHistogram->GetName(), fBackgd.front(), fBackgd.back()));

        fBackFunction->Draw("same");

        fPlayer->GetMainWindow()->RefreshPads();
        apply_pending_update();
    };

    if(async) {
        gbash_color->InfoMessage("Fitting in the background: Stop to abort");
        fPlayer->QueueFitJob(this, work, finish);
    }
    else {
        std::atomic<bool> no_stop{false};
        work(no_stop);
        finish(false);
    }

}

Double_t CXBgdFit::FuncBackground(Double_t*xx,Double_t*pp)
{
    // Stop pressed: a flat model ends the minimization at once
    if(fStopFlag && fStopFlag->load(std::memory_order_relaxed)) return 0.;
    Double_t x   = xx[0];


    Double_t Back_const = pp[0];
    Double_t Back_slope = pp[1];
    Double_t Back_Exp = pp[2];

    Double_t f_tot = (Back_const + (x-fBackgd.front())*Back_slope)*exp((x-fBackgd.front())*Back_Exp);

    return f_tot;
}
